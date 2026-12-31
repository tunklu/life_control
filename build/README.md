# Минимальная Linux-система для MCLH-01 (Eleps, MT6732, Android 4.4.4)

## Текущее состояние

Последний **проверенный на хабе** образ — **№8**: стоковое ядро Linux 3.10.48 +
воспроизводимая сборка Buildroot 2026.11. В образе есть `S20platform`
(ro `/system` с p16, `/dev/__properties__`, узлы WMT), `S45wifi` (запуск
`wmt_loader`/`6620_launcher`, `wlan0`, `wpa_supplicant`, `udhcpc`), `wifictl`,
`S50zigbee` и нативный Zigbee SPI↔TCP-мост `zbridge` (порт 9999, Qwarts-кадры
`[FE][L][cmd0][cmd1][payload][checksum]`). Образ прошит через SP Flash Tool и
проверен на живом хабе, включая автоматический запуск WMT/Wi-Fi и Zigbee-моста
и перезагрузку. Образ №6 также прошивался, но выявил проблему: `/mnt/cache` имеет
права `0770`, а `wpa_supplicant` работает под UID 1010; в №7 `S45wifi`
добавляет `chmod o+x /mnt/cache`.

Контрольные суммы текущих артефактов (`out/SHA256SUMS`, образ №8):

- `out/rootfs.cpio.gz` — `728eaff450a473f9b36d68633d01a81e50f268c1558e47d693870042d99c474e`
- `out/ramdisk-mt6732-linux.img` — `e8503f3ddea8410d0fa169521fe17e9dc9cf5fe2c960fcb892a3af4f9052ad44`
- `out/boot-mt6732-linux.img` — `5e84c97c0ec533451a6f67fcd35d8000355f5ff01b893d3d806c8148930f16be`
- `out/spflash/boot.img` — совпадает с `out/boot-mt6732-linux.img`

Штатный `boot.img` сохранён для отката: `stock/partitions/07_boot.img` и
`backup/boot-before-flash.img` совпадают по SHA256
`0ef6cc6edd50a79cc6a8ecf180902d967692102e190de3f04d46f2a9473846fb`.

## Что сохранено из стока

См. `../stock/README.md` и `../stock/SHA256SUMS`:

- загрузчик `lk` (p6), `mmcblk0boot0/1`, `proinfo`, `seco`, `tee1/2`;
- штатный `boot.img` (p7) и извлечённое ядро `zImage` (Linux 3.10.48 ARM 32-bit);
- штатная Android ramdisk `stock-ramdisk.cpio.gz`;
- прошивки Wi-Fi/BT/GPS (`stock/firmware`).

Все драйверы (Zigbee/lyt_spi, GPIO, Wi-Fi WMT, DSI/ILI9488, камера, thermal, HPS)
встроены в штатное ядро; загружаемых модулей `*.ko` нет.

## Сборка

Buildroot 2026.11, внешний тулчейн Bootlin `armv7-eabihf--musl--stable-2026.08-1`,
BusyBox init, статическая таблица `/dev` + mdev, rootfs = initramfs (`cpio.gz`).

Исходники конфигурации: `buildroot/mt6732_hub_defconfig`, `buildroot/busybox.fragment`,
`buildroot/overlay/`, `tools/wifictl.c`, `tools/zbridge.c`.

Сборка одной командой из корня репозитория (загрузки и промежуточные файлы
остаются в `work/`, `/tmp` не используется):

```sh
CLEAN=1 ./build/build_image.sh
```

Скрипт скачивает/проверяет по SHA256 Buildroot и кэширует исходники в
`work/br/dl`, собирает тулчейн, компилирует `wifictl` и `zbridge`, собирает rootfs, упаковывает
его в MTK-заголовок `ROOTFS`, собирает `boot`-образ со стоковым ядром через
`build/mkboot.py` и записывает `out/SHA256SUMS` и `out/spflash/boot.img`.
Подробности и закреплённые SHA256 — в `buildroot/README`.

### Воспроизводимость

- `SOURCE_DATE_EPOCH=1575415304` (2019-12-04 00:41:44 UTC), `LC_ALL=C`, `TZ=UTC`.
- `BR2_REPRODUCIBLE=y` в defconfig; `BR2_LOCALVERSION=` передаётся в каждый
  вызов `make`, поэтому `/usr/lib/os-release` содержит `VERSION=2026.11` без
  git-суффикса.
- Проверено двумя последовательными сборками с `CLEAN=1`: SHA256 всех
  артефактов в `out/SHA256SUMS` совпали побайтно.

### Упаковка ramdisk и boot-образа

1. `out/rootfs.cpio.gz` оборачивается в MTK-заголовок `ROOTFS` (512 байт:
   сигнатура `88 16 88 58`, LE-размер payload, строка `ROOTFS` со смещения 8) →
   `out/ramdisk-mt6732-linux.img`.
2. `python3 build/mkboot.py stock/partitions/07_boot.img \
   out/ramdisk-mt6732-linux.img out/boot-mt6732-linux.img` сохраняет ядро и
   заголовок стокового `boot.img`, подменяет ramdisk и дополняет образ до
   размера раздела 16 МБ (проверено: при подстановке штатной ramdisk результат
   побайтно равен `stock/partitions/07_boot.img`).

Размер boot-раздела 16 МБ, поэтому прошивки Wi-Fi (13 МБ в gzip) в ramdisk не
включены: бинарники и firmware WMT используются со стокового раздела `system`
(p16), смонтированного только для чтения.

## Что делает система при загрузке

- `/init`: монтирует proc/sys/tmp/run/devpts, создаёт базовые `/dev`, запускает
  mdev, передаёт управление BusyBox init.
- `/etc/init.d/S00hub`: hostname `smart-hub`, настраивает LAN GPIO 31/32/34 через
  `/sys/devices/virtual/misc/mtgpio/pin`, монтирует p17 в `/mnt/cache`, пишет
  диагностику в `/mnt/cache/hub-net.log`, ждёт появления `/sys/class/net/eth0`
  (до 25 с) после переключения MUSB в host mode, поднимает `eth0`
  `192.168.10.80/24` со шлюзом `192.168.10.1`, запускает
  `telnetd -l /bin/sh -p 2323` и `/usr/bin/cpu_thermal.sh`.
- `/etc/init.d/S20platform`: монтирует p16 (`/dev/mmcblk0p16`) только для чтения
  в `/system`, создаёт симлинки `/etc/firmware` и `/etc/fmr` на `/system/etc/...`
  (стоковый `6620_launcher` работает с относительными путями от `/`), создаёт
  `/dev/__properties__` (128 КиБ с сигнатурой `PROP`) и узлы
  `/dev/wmtdetect`, `/dev/stpwmt`, `/dev/stpgps`, `/dev/stpbt`, `/dev/wmtWifi`,
  выставляет права на `/dev/random`, `/dev/urandom`, `/dev/null`, `/dev/tty`,
  `/dev/ptmx` для `wpa_supplicant` (сбрасывает UID до 1010). Лог —
  `/mnt/cache/hub-platform.log`.
- `/etc/init.d/S45wifi`: создаёт `/mnt/cache/wifi/wpa_supplicant.conf` при
  отсутствии или пустом файле, даёт UID 1010 право прохода через `/mnt/cache`
  (`chmod o+x`), один раз за загрузку (и только если нет `wlan0`) запускает
  `wmt_loader`, резидентный `6620_launcher -p /system/etc/firmware/` и
  `echo 1 > /dev/wmtWifi`; затем поднимает `wlan0`, запускает стоковый
  `wpa_supplicant -iwlan0 -Dnl80211` с control-сокетом
  `/run/wpa_supplicant/wlan0` и `udhcpc -i wlan0 -b -A 10`. Повторный запуск
  WMT при существующем `wlan0` не выполняется; `stop`/`restart` управляют только
  `wpa_supplicant` и `udhcpc`. Лог — `/mnt/cache/wifi.log`.
- `/etc/init.d/S50zigbee`: запускает `/usr/bin/zbridge -p 9999 -y` (лог
  `/mnt/cache/zigbee.log`, pid `/run/zbridge.pid`). `zbridge` сначала безопасно
  опрашивает CC2538 через `/dev/spidev0.1` (mode 3, 500 кГц),
  `/dev/lyt_spi_status` (GPIO73 SRDY), `/dev/lytradiopower` (handshake
  GPIO35/144, reset GPIO36/37) и `/dev/lyt_gpioctl` (GPIO146 backdoor); при
  нездоровом чипе (нет ответа `65 05` или SRDY=1) выполняет проверенную
  reset-последовательность GPIO146/36/37. Он не отправляет несовместимую
  Qwarts TC-команду `01 2f 09 00`, держит интервал ~500 мс между запросами и
  отдаёт TCP-кадры на порт 9999. На холодной загрузке и после перезагрузки
  мост автоматически поднимается, при необходимости сбрасывает чип и отвечает
  `fe 01 65 05 00 61` на кадр `fe 04 25 05 00 00 00 00 24`.
- `/usr/bin/wifictl`: статическая ARM-утилита для управления `wpa_supplicant`
  через UNIX `SOCK_DGRAM` (штатный `wpa_cli` к сокету не подключается):
  `wifictl STATUS`, `wifictl SCAN`, `wifictl SCAN_RESULTS`,
  `wifictl ADD_NETWORK` / `SET_NETWORK` / `ENABLE_NETWORK`.
- `/usr/bin/cpu_thermal.sh`: выключает kernel HPS (`/proc/hps/enabled=0`), держит
  ядра 0–3 онлайн, каждые 10 с пишет температуры/частоты в
  `/var/log/hub-monitor.log`; при максимальной температуре >=75°C ставит max
  936 МГц, >=85°C — 702 МГц.
- `/usr/bin/cpu_test.sh`: тест нагрузки 4 ядра, 60 с, замер температур каждые 5 с.

## Проверка

- Собранный ARM-бинарь BusyBox проверен в chroot на самом хабе: `BUSYBOX_RUNS`.
- Синтаксис `/init`, `S00hub`, `S20platform`, `S45wifi`, `S50zigbee`,
  `cpu_thermal.sh`, `cpu_test.sh` проверен busybox `sh -n`.
- На штатном ядре проведён тест 4 ядер под полной нагрузкой: нагрев 44→47.6°C за
  50 с, перегрева нет; подробности в `build/thermal-test.log`.
- Образ №5 прошит и проверен на живом хабе:
  - ядро `3.10.48 #1 SMP PREEMPT Wed Dec 4 02:21:32 MSK 2019`;
  - `eth0` (ASIX USB Ethernet) получает `192.168.10.80/24`, MAC
    `1c:a0:d3:c0:2e:2f`, хост `192.168.10.1/24` на `enp5s0`;
  - root-шелл доступен по telnet `192.168.10.80:2323`;
  - `/mnt/cache/hub-net.log` пишется на p17.
- Гонка между перечислением ASIX и настройкой сети устранена ожиданием
  `/sys/class/net/eth0` в `S00hub` (без фиксированной задержки).
- WMT/Wi-Fi на живом Linux проверены **вручную** на образе №5: при
  смонтированном ro `/system`, `/dev/__properties__` и симлинках `/etc/firmware`,
  `/etc/fmr` запускались `wmt_loader` и `6620_launcher`, появление `wlan0` (MAC
  `00:08:22:ec:31:38`), создание control-сокета `wpa_supplicant` и сканирование
  сетей через `wifictl`/`wpactl` (`PING`→`PONG`, `STATUS`, `SCAN`→`OK`,
  `SCAN_RESULTS`). Повторная инициализация WMT при уже существующем `wlan0`
  привела к сбросу платы, поэтому в `S45wifi` она запрещена.
- Образ №7 прошит через SP Flash Tool v5.1744 (только `boot`) и проверен на
  живом хабе:
  - холодная загрузка: `/usr/lib/os-release` содержит `VERSION=2026.11`,
    `eth0` получает `192.168.10.80/24`, telnet-шелл работает на `:2323`;
  - `S20platform` автоматически монтирует p16 ro в `/system`, создаёт
    `/dev/__properties__` (128 КиБ) и WMT-узлы;
  - `S45wifi` автоматически запускает `wmt_loader` (`rc=0`), `6620_launcher`,
    `echo 1 > /dev/wmtWifi`, создаёт `wlan0`, запускает `wpa_supplicant`
    (UID 1010, control-сокет `/run/wpa_supplicant/wlan0`) и `udhcpc`;
  - `wifictl STATUS`, `SCAN` и `SCAN_RESULTS` работают (получен список WPA2-сетей);
  - после перезагрузки (проверено с правами `/mnt/cache` `0770` до запуска
    `S45wifi`) система снова автоматически поднимает WMT/Wi-Fi, `eth0` работает.
- Образ №8 прошит через SP Flash Tool v5.1744 (только `boot`) и проверен на
  живом хабе:
  - холодная загрузка и перезагрузка: `eth0` `192.168.10.80/24`, telnet `:2323`,
    `S20platform`, `S45wifi` (`wlan0`, `wpa_supplicant`, `udhcpc`) работают;
  - `S50zigbee` автоматически запускает `/usr/bin/zbridge -p 9999 -y`; при
    необходимости мост сам выполняет reset CC2538 и пишет
    `chip ready (attempt 1)` в `/mnt/cache/zigbee.log`;
  - живой TCP-запрос на `:9999` (`fe 04 25 05 00 00 00 00 24`) получает
    `fe 01 65 05 00 61` (ZDO_ACTIVE_EP_RSP) как после холодной загрузки, так и
    после перезагрузки.
- Ещё **не проверялось** на живом Linux: полное подключение WPA2 и получение IP
  по DHCP (нет тестовых учётных данных), подключение ZNP-стека и сопряжение
  Zigbee-датчика, Z-Wave/CC1110, LVGL/framebuffer, камера, полный ребут-тест
  всех подсистем.

## Прошивка и откат

Текущий способ прошивки — SP Flash Tool, образ `out/spflash/boot.img` (только
раздел `boot`, остальные разделы не трогать). Перед прошивкой убедиться, что
сохранена резервная копия штатного `boot` (она уже есть в
`backup/boot-before-flash.img` и `stock/partitions/07_boot.img`).

Альтернатива при работающем ADB (Android или уже загруженный Linux с ADB):

```sh
adb -s 192.168.10.80:5555 shell 'cat /dev/block/mmcblk0p7' > backup/boot-before-flash.img
adb -s 192.168.10.80:5555 push out/boot-mt6732-linux.img /data/local/tmp/boot-new.img
adb -s 192.168.10.80:5555 shell \
  'dd if=/data/local/tmp/boot-new.img of=/dev/block/mmcblk0p7 bs=4096; sync; reboot'
```

Откат: прошить `stock/partitions/07_boot.img` через SP Flash Tool (только `boot`)
или тем же способом через ADB/dd. При ошибке загрузки восстановление — через
SP Flash Tool / BROM (кнопки/перемычки), поэтому проверять новый образ на
работоспособность лучше после сохранения резервной копии.
