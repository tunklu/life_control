/*
 * zbridge - native Linux CC2538 SPI<->TCP ZNP bridge for MCLH-01.
 *
 * Based on the decoded Qwarts zbridge_tcp2 path and live probes on the
 * stock kernel:
 *   /dev/spidev0.1 mode 3, 8 bit, 500 kHz
 *   /dev/lyt_spi_status (GPIO73) SRDY: 0/ready, nonzero/high
 *   /dev/lytradiopower 0x56/0x50 assert handshake (GPIO35=0, GPIO144=0),
 *                      0x51/0x57 release (GPIO144=1, GPIO35=1)
 *   /dev/lyt_gpioctl GPIO146 backdoor, 0x60/0x30/0x31/0x61 GPIO37/36 reset
 *
 * TCP frame: [FE][L][cmd0][cmd1][payload L][checksum]
 *   checksum = XOR of [L][cmd0][cmd1][payload...]
 * SPI record: [L][cmd0][cmd1][payload L] (L+3 bytes total).
 * cmd0/cmd1 are big-endian ZNP command bytes (e.g. 0x25 0x05 = 0x2505).
 *
 * The bridge is single-client (sequential connections) and keeps the SPI
 * transaction under one process, so no external Android binaries/libraries
 * are needed.  It starts with a non-destructive probe; reset is only
 * performed when -y is given and the initial probe fails/is unhealthy.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define SPI_DEV "/dev/spidev0.1"
#define SRDY_DEV "/dev/lyt_spi_status"
#define RADIO_DEV "/dev/lytradiopower"
#define GPIOCTL_DEV "/dev/lyt_gpioctl"

#define SPI_MODE 3
#define SPI_BITS 8
#define SPI_HZ 500000

#define GPIOCTL_SET_DIR 0x40046701
#define GPIOCTL_SET_OUT 0x40046702
#define GPIOCTL_SET_MODE 0xc0046706

#define CMD_MIN_GAP_MS 500
#define STARTUP_WAIT_MS 3000
#define PROBE_WAIT_MS 5000

static int g_debug;
static volatile sig_atomic_t g_stop;

struct gpioctl_arg {
	int pin;
	int val;
};

struct qw_frame {
	unsigned char data[256];
	size_t len;
	size_t off;
};

struct qw_result {
	unsigned char data[512];
	size_t len;
	int response_class;
	int frames_seen;
};

static void on_signal(int sig)
{
	(void)sig;
	g_stop = 1;
}

static int xopen(const char *path, int flags)
{
	int fd = open(path, flags);

	if (fd < 0)
		fprintf(stderr, "zbridge: open %s: %s\n", path, strerror(errno));
	return fd;
}

static int radio_cmd(int fd, unsigned int cmd)
{
	int r = ioctl(fd, cmd, 0);

	if (r < 0)
		fprintf(stderr, "zbridge: lytradiopower 0x%x: %s\n",
			cmd, strerror(errno));
	return r;
}

static int gpioctl_write(int fd, unsigned long req, int pin, int val)
{
	struct gpioctl_arg arg = { pin, val };
	int r = ioctl(fd, req, &arg);

	if (r < 0)
		fprintf(stderr, "zbridge: lyt_gpioctl 0x%lx pin %d val %d: %s\n",
			req, pin, val, strerror(errno));
	return r;
}

static int srdy_read(int fd, unsigned char out[4])
{
	unsigned char buf[4] = { 0, 0, 0, 0 };
	int n;

	n = read(fd, buf, sizeof(buf));
	lseek(fd, 0, SEEK_SET);
	if (out)
		memcpy(out, buf, sizeof(buf));
	if (n < 0)
		return -errno;
	if (n == 0)
		return 0;
	return buf[0] | (buf[1] << 8) | (buf[2] << 16) |
	       ((uint32_t)buf[3] << 24);
}

static long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void debug_dump(const char *tag, const unsigned char *buf, size_t len)
{
	size_t i;

	if (!g_debug)
		return;
	fprintf(stderr, "zbridge: %s (%zu):", tag, len);
	for (i = 0; i < len; i++)
		fprintf(stderr, " %02x", buf[i]);
	fprintf(stderr, "\n");
}

static int configure_spi(int sfd)
{
	uint8_t mode = SPI_MODE, bits = SPI_BITS;
	uint32_t speed = SPI_HZ;

	if (ioctl(sfd, SPI_IOC_WR_MODE, &mode) < 0 ||
	    ioctl(sfd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
	    ioctl(sfd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
		fprintf(stderr, "zbridge: SPI setup: %s\n", strerror(errno));
		return -1;
	}
	return 0;
}

static int spi_transfer_delay(int sfd, int pfd, unsigned char *buf,
			      size_t len, unsigned int delay_us)
{
	struct spi_ioc_transfer tr;
	int r;

	if (radio_cmd(pfd, 0x56) < 0)
		return -1;
	if (radio_cmd(pfd, 0x50) < 0)
		return -1;
	if (delay_us)
		usleep(delay_us);

	memset(&tr, 0, sizeof(tr));
	tr.tx_buf = (uint64_t)(uintptr_t)buf;
	tr.rx_buf = (uint64_t)(uintptr_t)buf;
	tr.len = (uint32_t)len;
	r = ioctl(sfd, SPI_IOC_MESSAGE(1), &tr);

	if (radio_cmd(pfd, 0x51) < 0)
		return -1;
	if (radio_cmd(pfd, 0x57) < 0)
		return -1;
	if (r < 0) {
		fprintf(stderr, "zbridge: SPI transfer: %s\n", strerror(errno));
		return -1;
	}
	return r;
}

/*
 * Port of Qwarts extract_frames() (0x4544): scan offsets 0..249 for
 * [L][cmd0][cmd1][payload L] records, reject length-edge cases, repeated
 * fill bytes and garbage heuristics.  At most 10 frames per buffer.
 */
static int qw_accept_record(const unsigned char *buf, size_t off)
{
	unsigned int L = buf[off];
	int c0s = (int)(signed char)buf[off + 1];
	int c1s = (int)(signed char)buf[off + 2];
	unsigned int c0u = buf[off + 1];
	unsigned int c1u = buf[off + 2];
	unsigned int r5, q, i;
	int all_same = 1;

	if (((L + 5) & 0xff) < 6)
		return 0;
	if (off + L > 250)
		return 0;
	for (i = 0; i < L; i++) {
		if (buf[off + 2 + i] != c0u) {
			all_same = 0;
			break;
		}
	}
	if (all_same)
		return 0;

	if (L == c0u) {
		if (L == c1u)
			return 0;
		if (L == 0x44) {
			if (!(c1s <= -125))
				return 0;
		} else if (L == 0x45) {
			if (!(c1s <= -53))
				return 0;
		} else if (L == 0x41) {
			if (!(c1s <= -126))
				return 0;
		} else {
			return 0;
		}
		r5 = L & 31;
	} else {
		q = c0u & 31;
		if (q >= 1 && q <= 9)
			r5 = q;
		else if (q == 15 || q == 21)
			r5 = q;
		else
			return 0;
	}

	if (c0u >= 0x41 && c0u <= 0x46) {
		unsigned int bit = (0x39u >> (c0u - 0x41)) & 1;
		if (bit) {
			if (c1s >= 0)
				return 0;
		} else {
			if (c0s < 97 && c0u != 0x2f)
				return 0;
			if (c1s < 0)
				return 0;
		}
	} else {
		if (c0s < 97 && c0u != 0x2f)
			return 0;
		if (c1s < 0)
			return 0;
	}

	if (r5 == 1) {
		if (!((unsigned int)c1s < 55 || c1s <= -126))
			return 0;
	}
	return 1;
}

static int qw_extract_frames(const unsigned char *buf,
			     struct qw_frame *frames, int max_frames)
{
	int count = 0;
	size_t off;

	for (off = 0; off <= 249 && count < 10 && count < max_frames; off++) {
		if (qw_accept_record(buf, off)) {
			unsigned int L = buf[off];
			size_t flen = (size_t)L + 3;

			if (flen > sizeof(frames[count].data))
				flen = sizeof(frames[count].data);
			memcpy(frames[count].data, buf + off, flen);
			frames[count].len = flen;
			frames[count].off = off;
			count++;
		}
	}
	return count;
}

static void qw_accumulate(struct qw_result *res, const struct qw_frame *fr,
			  int n, int check_class, int *class_flag)
{
	int i;

	for (i = 0; i < n; i++) {
		size_t flen = fr[i].len;

		if (res->len + flen > sizeof(res->data))
			break;
		memcpy(res->data + res->len, fr[i].data, flen);
		res->len += flen;
		res->frames_seen++;
		if (check_class && flen >= 2 &&
		    (fr[i].data[1] & 0xe0) == 0x60) {
			res->response_class = 1;
			if (class_flag)
				*class_flag = 1;
		}
	}
}

/*
 * Port of Qwarts chip_cmd() (0x3628) with safety caps on response transfer
 * loops (phase 1: 32 transfers, phase 2: 8 transfers) to avoid hammering SPI
 * when SRDY stays stuck high.
 */
static int qw_chip_cmd(int sfd, int pfd, int srdy_fd,
		       const unsigned char *req, size_t reqlen,
		       struct qw_result *res, const char *tag,
		       int phase1_wait_ms)
{
	unsigned char tmp[253], resp[253], req_miso[253];
	unsigned char combined[512], txbuf[512], sbuf[4];
	int v, drains = 0, r7 = 0, p1_xfers = 0, p2_xfers = 0;
	long long t_start;
	int first_data_ms = -1;

	memset(res, 0, sizeof(*res));
	if (reqlen > 250)
		return -1;

	/* Phase A: drain pending frames while SRDY is nonzero. */
	while (drains < 30) {
		v = srdy_read(srdy_fd, sbuf);
		if (v < 1)
			break;
		if (g_debug)
			fprintf(stderr, "zbridge: %s drain[%d] SRDY=%d\n",
				tag, drains, v);
		memset(tmp, 0, sizeof(tmp));
		if (spi_transfer_delay(sfd, pfd, tmp, sizeof(tmp), 0) < 0)
			return -1;
		{
			struct qw_frame fr[10];
			int n = qw_extract_frames(tmp, fr, 10);

			if (n > 0 && g_debug)
				fprintf(stderr, "zbridge: %s drain frames=%d\n",
					tag, n);
		}
		drains++;
	}

	/* Phase B: wait for SRDY low/idle (2 ms steps, ~300 ms). */
	for (;;) {
		v = srdy_read(srdy_fd, sbuf);
		if (v < 1)
			break;
		if ((r7 >> 2) > 74)
			break;
		usleep(2000);
		r7 += 2;
	}

	/* Phase C: outbound request with 1 ms post-handshake delay. */
	memset(txbuf, 0, sizeof(txbuf));
	memcpy(txbuf, req, reqlen);
	if (spi_transfer_delay(sfd, pfd, txbuf, reqlen, 1000) < 0)
		return -1;
	memcpy(req_miso, txbuf, reqlen);
	debug_dump("request MISO", req_miso, reqlen);
	{
		struct qw_frame fr[10];
		int n = qw_extract_frames(req_miso, fr, 10);

		if (n > 0 && g_debug)
			fprintf(stderr, "zbridge: %s req-MISO frames=%d\n", tag, n);
	}

	/* Phase D: first response collection loop (2 ms polling). */
	t_start = now_ms();
	r7 = 0;
	for (;;) {
		int sl = 0;
		int limit = phase1_wait_ms == 5000 ? 4997 :
			    (phase1_wait_ms / 2) * 2 - 3;

		v = srdy_read(srdy_fd, sbuf);
		if (v < 1)
			goto p1_sleep;
		if (p1_xfers >= 32) {
			if (g_debug)
				fprintf(stderr,
					"zbridge: %s phase1 transfer cap reached\n",
					tag);
			goto p1_done;
		}
		p1_xfers++;

		memset(resp, 0, sizeof(resp));
		if (spi_transfer_delay(sfd, pfd, resp, sizeof(resp), 0) < 0)
			return -1;
		if (g_debug)
			fprintf(stderr, "zbridge: %s p1 xfer #%d SRDY=%d\n",
				tag, p1_xfers, v);
		debug_dump("p1 resp", resp, sizeof(resp));

		memset(combined, 0, sizeof(combined));
		memcpy(combined, req_miso, reqlen);
		memcpy(combined + reqlen, resp, sizeof(resp));
		{
			struct qw_frame fr[10];
			int n = qw_extract_frames(combined, fr, 10);

			if (n > 0)
				qw_accumulate(res, fr, n, 1, &sl);
		}
		if (first_data_ms < 0)
			first_data_ms = (int)(now_ms() - t_start);

		/* Post-transfer SRDY wait (Qwarts ~500 ms). */
		{
			int r4 = -1;

			for (;;) {
				v = srdy_read(srdy_fd, sbuf);
				if (v >= 1)
					break;
				usleep(2000);
				r4 += 2;
				if ((r4 >> 1) >= 249)
					break;
			}
		}
		v = srdy_read(srdy_fd, sbuf);
		{
			int r0 = (v >= 1) ? 1 : 0;

			if (r0 != 1 && sl != 0)
				goto p1_done;
		}
p1_sleep:
		usleep(2000);
		if (r7 > limit)
			goto p1_done;
		r7 += 2;
		if (sl == 0)
			continue;
		goto p1_done;
	}
p1_done:
	if (g_debug)
		fprintf(stderr, "zbridge: %s phase1 len=%zu first=%dms class=%d\n",
			tag, res->len, first_data_ms, res->response_class);

	/* Phase E: if nothing accumulated, 10 ms-step collection (~1 s). */
	if (res->len == 0) {
		int r9 = 0;

		for (;;) {
			v = srdy_read(srdy_fd, sbuf);
			if (v >= 1 && p2_xfers < 8) {
				p2_xfers++;
				memset(resp, 0, sizeof(resp));
				if (spi_transfer_delay(sfd, pfd, resp,
						       sizeof(resp), 0) < 0)
					return -1;
				if (g_debug)
					fprintf(stderr,
						"zbridge: %s p2 xfer #%d SRDY=%d\n",
						tag, p2_xfers, v);
				memset(combined, 0, sizeof(combined));
				memcpy(combined, req_miso, reqlen);
				memcpy(combined + reqlen, resp, sizeof(resp));
				{
					struct qw_frame fr[10];
					int n = qw_extract_frames(combined, fr, 10);

					if (n > 0)
						qw_accumulate(res, fr, n, 0, NULL);
				}
			}
			usleep(10000);
			if (r9 > 989)
				break;
			r9 += 10;
			if (res->len == 0)
				continue;
			break;
		}
	}

	/* Phase F: up to 4 extra 100 ms windows for further frames. */
	{
		int extra_iter = 0;

		while (extra_iter < 4) {
			v = srdy_read(srdy_fd, sbuf);
			if (v < 1)
				break;
			memset(resp, 0, sizeof(resp));
			if (spi_transfer_delay(sfd, pfd, resp,
					       sizeof(resp), 0) < 0)
				return -1;
			{
				struct qw_frame fr[10];
				int n = qw_extract_frames(resp, fr, 10);

				if (n > 0)
					qw_accumulate(res, fr, n, 0, NULL);
				else
					break;
			}
			{
				int k;

				for (k = 0; k < 5; k++)
					usleep(20000);
			}
			extra_iter++;
		}
	}
	return 0;
}

static int result_has_cmd(const struct qw_result *res,
			  unsigned char cmd0, unsigned char cmd1)
{
	size_t i;

	if (res->len < 3)
		return 0;
	for (i = 0; i + 3 <= res->len; i++) {
		if (res->data[i + 1] == cmd0 && res->data[i + 2] == cmd1)
			return 1;
	}
	return 0;
}

/*
 * Qwarts GPIO reset sequence (0x220c..0x24e0), then wait wait_ms:
 * GPIO146 mode0/dir1/val1, lytradiopower ioctl(2) no-op, 0x60/0x30/0x31/0x61,
 * GPIO146 mode1.  No BSL/erase/flash is performed.
 */
static int run_reset_sequence(int wait_ms)
{
	int srdy_fd, gfd, fails = 0, i;
	static const unsigned int steps[] = { 0x60, 0x30, 0x31, 0x61 };

	srdy_fd = xopen(SRDY_DEV, O_RDONLY);
	gfd = xopen(GPIOCTL_DEV, O_RDWR);
	if (srdy_fd < 0 || gfd < 0) {
		if (srdy_fd >= 0)
			close(srdy_fd);
		if (gfd >= 0)
			close(gfd);
		return -1;
	}
	if (gpioctl_write(gfd, GPIOCTL_SET_MODE, 146, 0) < 0)
		fails++;
	if (gpioctl_write(gfd, GPIOCTL_SET_DIR, 146, 1) < 0)
		fails++;
	if (gpioctl_write(gfd, GPIOCTL_SET_OUT, 146, 1) < 0)
		fails++;
	usleep(50000);
	{
		int fd = xopen(RADIO_DEV, O_RDWR);

		if (fd >= 0) {
			int zero = 0;

			if (ioctl(fd, 2, &zero) < 0)
				fails++;
			close(fd);
		} else {
			fails++;
		}
	}
	usleep(400000);
	for (i = 0; i < 4; i++) {
		int fd = xopen(RADIO_DEV, O_RDWR);

		if (fd >= 0) {
			if (ioctl(fd, steps[i], 0) < 0)
				fails++;
			close(fd);
		} else {
			fails++;
		}
	}
	usleep(600000);
	if (gpioctl_write(gfd, GPIOCTL_SET_MODE, 146, 1) < 0)
		fails++;
	{
		long long t0 = now_ms();

		while (now_ms() - t0 < wait_ms)
			usleep(20000);
	}
	close(gfd);
	close(srdy_fd);
	return fails;
}

static int probe_healthy(int sfd, int pfd, int srdy_fd,
			 struct qw_result *res, const char *tag)
{
	static const unsigned char default_req[] = {
		0x04, 0x25, 0x05, 0x00, 0x00, 0x00, 0x00
	};
	unsigned char sbuf[4];

	if (qw_chip_cmd(sfd, pfd, srdy_fd, default_req,
			sizeof(default_req), res, tag, PROBE_WAIT_MS) < 0)
		return -1;
	return result_has_cmd(res, 0x65, 0x05) &&
	       srdy_read(srdy_fd, sbuf) == 0;
}

static int init_chip(int sfd, int pfd, int srdy_fd, int allow_reset)
{
	struct qw_result res;
	int i;

	if (probe_healthy(sfd, pfd, srdy_fd, &res, "init") > 0) {
		fprintf(stderr, "zbridge: chip already running (65 05)\n");
		return 0;
	}
	if (!allow_reset) {
		fprintf(stderr,
			"zbridge: chip not healthy; reset requires explicit -y\n");
		return -1;
	}
	fprintf(stderr, "zbridge: resetting chip (GPIO sequence)\n");
	if (run_reset_sequence(STARTUP_WAIT_MS) < 0) {
		fprintf(stderr, "zbridge: reset sequence failed\n");
		return -1;
	}
	for (i = 1; i <= 6; i++) {
		int r = probe_healthy(sfd, pfd, srdy_fd, &res, "probe");

		if (r > 0) {
			fprintf(stderr, "zbridge: chip ready (attempt %d)\n", i);
			return 0;
		}
		if (r < 0)
			return -1;
		usleep(500000);
	}
	fprintf(stderr, "zbridge: chip not ready after 6 attempts\n");
	return -1;
}

static int bridge_write_all(int fd, const unsigned char *buf, size_t len)
{
	size_t off = 0;

	while (off < len) {
		ssize_t n = send(fd, buf + off, len - off, MSG_NOSIGNAL);

		if (n <= 0)
			return -1;
		off += (size_t)n;
	}
	return 0;
}

static int bridge_send_frames(int cfd, const struct qw_result *res)
{
	size_t off = 0;
	int sent = 0;

	while (off < res->len) {
		unsigned int L = res->data[off];
		size_t flen = (size_t)L + 3;
		unsigned char tcp[260];
		unsigned char cs = 0;
		size_t k;

		if (flen < 3 || off + flen > res->len)
			break;
		tcp[0] = 0xfe;
		memcpy(tcp + 1, res->data + off, flen);
		for (k = 0; k < flen; k++)
			cs ^= res->data[off + k];
		tcp[1 + flen] = cs;
		if (bridge_write_all(cfd, tcp, flen + 2) < 0)
			return -1;
		off += flen;
		sent++;
	}
	return sent;
}

static int serve_client(int cfd, int sfd, int pfd, int srdy_fd,
			long long *last_cmd_ms)
{
	unsigned char buf[4096];
	size_t blen = 0;
	struct qw_result res;

	while (!g_stop) {
		struct pollfd p = { cfd, POLLIN, 0 };
		int pr = poll(&p, 1, 200);
		ssize_t n;

		if (pr < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (pr == 0)
			continue;
		n = recv(cfd, buf + blen, sizeof(buf) - blen, 0);
		if (n <= 0)
			break;
		blen += (size_t)n;
		for (;;) {
			size_t pos = 0;
			unsigned int L, flen;
			unsigned char raw[260];
			long long gap;

			while (pos < blen && buf[pos] != 0xfe)
				pos++;
			if (pos > 0) {
				memmove(buf, buf + pos, blen - pos);
				blen -= pos;
			}
			if (blen < 2)
				break;
			L = buf[1];
			flen = (size_t)L + 5;
			if (blen < flen) {
				if (flen > sizeof(buf))
					blen = 0;
				break;
			}
			raw[0] = (unsigned char)L;
			raw[1] = buf[2];
			raw[2] = buf[3];
			if (L)
				memcpy(raw + 3, buf + 4, L);

			gap = now_ms() - *last_cmd_ms;
			if (gap < CMD_MIN_GAP_MS)
				usleep((useconds_t)(CMD_MIN_GAP_MS - gap) * 1000);
			if (g_stop)
				return 0;
			if (g_debug)
				fprintf(stderr, "zbridge: req L=%u cmd=%02x%02x\n",
					L, raw[1], raw[2]);
			if (qw_chip_cmd(sfd, pfd, srdy_fd, raw,
					(size_t)L + 3, &res, "req",
					PROBE_WAIT_MS) < 0)
				return -1;
			*last_cmd_ms = now_ms();
			if (res.len > 0) {
				int sent = bridge_send_frames(cfd, &res);

				if (sent < 0)
					return -1;
				if (g_debug)
					fprintf(stderr,
						"zbridge: resp frames=%d len=%zu\n",
						sent, res.len);
			} else if (g_debug) {
				fprintf(stderr, "zbridge: no response frames\n");
			}
			if (flen < blen)
				memmove(buf, buf + flen, blen - flen);
			blen -= flen;
		}
	}
	return 0;
}

int main(int argc, char **argv)
{
	int port = 9999, allow_reset = 0, i;
	int sfd, pfd, srdy_fd, lfd, one = 1;
	long long last_cmd_ms;
	struct sockaddr_in addr;
	struct sigaction sa;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-p") && i + 1 < argc) {
			port = atoi(argv[++i]);
		} else if (!strcmp(argv[i], "-y")) {
			allow_reset = 1;
		} else if (!strcmp(argv[i], "-d")) {
			g_debug = 1;
		} else {
			fprintf(stderr,
				"Usage: %s [-p PORT] [-y] [-d]\n", argv[0]);
			return 2;
		}
	}
	if (port < 1 || port > 65535)
		port = 9999;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);

	sfd = xopen(SPI_DEV, O_RDWR);
	srdy_fd = xopen(SRDY_DEV, O_RDONLY);
	pfd = xopen(RADIO_DEV, O_RDWR);
	if (sfd < 0 || srdy_fd < 0 || pfd < 0)
		return 1;
	if (configure_spi(sfd) < 0)
		return 1;
	if (init_chip(sfd, pfd, srdy_fd, allow_reset) < 0)
		return 1;
	last_cmd_ms = now_ms();

	lfd = socket(AF_INET, SOCK_STREAM, 0);
	if (lfd < 0) {
		fprintf(stderr, "zbridge: socket: %s\n", strerror(errno));
		return 1;
	}
	setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port = htons((uint16_t)port);
	if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
	    listen(lfd, 8) < 0) {
		fprintf(stderr, "zbridge: bind/listen :%d: %s\n",
			port, strerror(errno));
		close(lfd);
		return 1;
	}
	fprintf(stderr, "zbridge: listening :%d\n", port);

	while (!g_stop) {
		struct sockaddr_in peer;
		socklen_t plen = sizeof(peer);
		int cfd = accept(lfd, (struct sockaddr *)&peer, &plen);

		if (cfd < 0) {
			if (errno == EINTR)
				continue;
			fprintf(stderr, "zbridge: accept: %s\n",
				strerror(errno));
			break;
		}
		fprintf(stderr, "zbridge: client connected\n");
		serve_client(cfd, sfd, pfd, srdy_fd, &last_cmd_ms);
		close(cfd);
		fprintf(stderr, "zbridge: client disconnected\n");
	}
	close(lfd);
	close(pfd);
	close(srdy_fd);
	close(sfd);
	return 0;
}
