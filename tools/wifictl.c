/*
 * wifictl - minimal wpa_supplicant control interface client for MCLH-01.
 *
 * Usage: wifictl [-s control_socket] COMMAND [ARG...]
 *
 * The stock Android wpa_cli on this device cannot connect to the
 * wpa_supplicant control socket, so this small helper speaks the standard
 * wpa_ctrl SOCK_DGRAM protocol directly.  Default socket:
 * /run/wpa_supplicant/wlan0 (override with -s or WIFI_CTRL_SOCKET).
 *
 * Examples:
 *   wifictl STATUS
 *   wifictl SCAN
 *   wifictl SCAN_RESULTS
 *   wifictl ADD_NETWORK
 *   wifictl SET_NETWORK 0 ssid '"MySSID"'
 *   wifictl SET_NETWORK 0 psk '"MyPassword"'
 *   wifictl ENABLE_NETWORK 0
 *   wifictl SAVE_CONFIG
 */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#define DEFAULT_SOCKET "/run/wpa_supplicant/wlan0"
#define MAX_CMD 2048
#define MAX_REPLY 16384

static void usage(void)
{
	fprintf(stderr, "Usage: %s [-s control_socket] COMMAND [ARG...]\n", "wifictl");
}

int main(int argc, char **argv)
{
	const char *remote = getenv("WIFI_CTRL_SOCKET");
	int opt;
	while ((opt = getopt(argc, argv, "s:h")) != -1) {
		switch (opt) {
		case 's':
			remote = optarg;
			break;
		case 'h':
			usage();
			return 0;
		default:
			usage();
			return 2;
		}
	}
	if (!remote || !*remote)
		remote = DEFAULT_SOCKET;
	if (optind >= argc) {
		usage();
		return 2;
	}

	char cmd[MAX_CMD];
	size_t len = 0;
	for (int i = optind; i < argc; i++) {
		size_t n = strlen(argv[i]);
		if (len + n + (i > optind ? 1 : 0) >= sizeof(cmd)) {
			fprintf(stderr, "wifictl: command too long\n");
			return 2;
		}
		if (i > optind)
			cmd[len++] = ' ';
		memcpy(cmd + len, argv[i], n);
		len += n;
	}
	cmd[len] = '\0';

	int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
	if (fd < 0) {
		perror("socket");
		return 1;
	}

	struct sockaddr_un local, dst;
	memset(&local, 0, sizeof(local));
	memset(&dst, 0, sizeof(dst));
	local.sun_family = AF_UNIX;
	snprintf(local.sun_path, sizeof(local.sun_path), "/run/wifictl.%ld",
		 (long)getpid());
	unlink(local.sun_path);
	if (bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0) {
		perror("bind");
		close(fd);
		return 1;
	}
	chmod(local.sun_path, 0777);

	dst.sun_family = AF_UNIX;
	if (strlen(remote) >= sizeof(dst.sun_path)) {
		fprintf(stderr, "wifictl: socket path too long\n");
		unlink(local.sun_path);
		close(fd);
		return 2;
	}
	strcpy(dst.sun_path, remote);
	if (connect(fd, (struct sockaddr *)&dst, sizeof(dst)) < 0) {
		fprintf(stderr, "wifictl: connect %s: %s\n", remote, strerror(errno));
		unlink(local.sun_path);
		close(fd);
		return 1;
	}

	if (send(fd, cmd, len, 0) < 0) {
		perror("send");
		unlink(local.sun_path);
		close(fd);
		return 1;
	}

	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	char reply[MAX_REPLY];
	ssize_t r = -1;
	for (int tries = 0; tries < 30; tries++) {
		int pr = poll(&pfd, 1, 200);
		if (pr < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (pr == 0)
			continue;
		r = recv(fd, reply, sizeof(reply) - 1, 0);
		break;
	}

	unlink(local.sun_path);
	close(fd);
	if (r < 0) {
		fprintf(stderr, "wifictl: no reply from %s\n", remote);
		return 1;
	}
	reply[r] = '\0';
	fwrite(reply, 1, (size_t)r, stdout);
	if (r == 0 || reply[r - 1] != '\n')
		putchar('\n');
	return strncmp(reply, "FAIL", 4) == 0 ? 1 : 0;
}
