# Минимальная Linux-система для MCLH-01 (Eleps, MT6732, Android 4.4.4)

## Текущее состояние

Рабочий образ — **№5**: стоковое ядро Linux 3.10.48 + новый initramfs, прошит в
раздел `boot` (p7) и **проверен на живом хабе**. Он загружается, поднимает `eth0`
(`192.168.10.80/24`) и даёт root-шелл по telnet на порту `2323`.

Контрольные суммы текущих артефактов (`out/SHA256SUMS`):

- `out/rootfs.cpio.gz` — `616d43f9…ab239`
- `out/ramdisk-mt6732-linux.img` — `096944c9…aa029`
- `out/boot-mt6732-linux.img` — `5750afaf…848e4a`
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
`buildroot/overlay/`.

Сборка выполняется вне `/tmp` (локальный каталог `work/` не коммитится). Пример:

```sh
mkdir -p work/br
tar -xf /path/to/buildroot-2026.11.tar.xz -C work/br
cp buildroot/mt6732_hub_defconfig work/br/buildroot-2026.11/configs/
cd work/br/buildroot-2026.11
env -u LD_LIBRARY_PATH make O="$PWD/../out" mt6732_hub_defconfig
env -u LD_LIBRARY_PATH make O="$PWD/../out" -j"$(nproc)"
```

Результат сборки: `work/br/out/images/rootfs.cpio.gz`; в рабочем дереве он
скопирован как `out/rootfs.cpio.gz`.

Важно: в `buildroot/mt6732_hub_defconfig` путь
`BR2_ROOTFS_OVERLAY="/home/vinogr/dev/other/smart_zeegbee/buildroot/overlay"`
пока абсолютный. При переносе репозитория в другой каталог его нужно поправить
(или перейти на относительный путь/переменную). Автоматический
`build/build_image.sh`, который делает весь цикл одной командой, ещё не добавлен
(см. задачу T0.1 в `tasks.md`).

### Упаковка ramdisk и boot-образа

Текущий ручной порядок:

1. Обернуть `out/rootfs.cpio.gz` в MTK-заголовок `ROOTFS` (сигнатура
   `88 16 88 58`, LE-размер payload, строка `ROOTFS` со смещения 8, нулевое
   заполнение заголовка; как в стоковой `stock-ramdisk.cpio.gz`) →
   `out/ramdisk-mt6732-linux.img`.
2. Собрать boot-образ со стоковым ядром:

```sh
python3 build/mkboot.py stock/partitions/07_boot.img \
  out/ramdisk-mt6732-linux.img out/boot-mt6732-linux.img
```

`build/mkboot.py` сохраняет ядро и заголовок стокового `boot.img`, подменяет
ramdisk и дополняет образ до размера раздела 16 МБ.

Проверено: при подстановке штатной ramdisk скрипт даёт файл, побайтно равный
штатному `stock/partitions/07_boot.img`; ядро в `out/boot-mt6732-linux.img`
побайтно совпадает со стоковым. Размер boot-раздела 16 МБ, поэтому прошивки
Wi-Fi (13 МБ в gzip) в ramdisk не включены — их можно положить позже на отдельный
раздел/смонтировать stock system.

## Что делает система при загрузке

- `/init`: монтирует proc/sys/tmp/run/devpts, создаёт базовые `/dev`, запускает
  mdev, передаёт управление BusyBox init.
- `/etc/init.d/S00hub`: hostname `smart-hub`, настраивает LAN GPIO 31/32/34 через
  `/sys/devices/virtual/misc/mtgpio/pin`, монтирует p17 в `/mnt/cache`, пишет
  диагностику в `/mnt/cache/hub-net.log`, ждёт появления `/sys/class/net/eth0`
  (до 25 с) после переключения MUSB в host mode, поднимает `eth0`
  `192.168.10.80/24` со шлюзом `192.168.10.1`, запускает
  `telnetd -l /bin/sh -p 2323` и `/usr/bin/cpu_thermal.sh`.
- `/usr/bin/cpu_thermal.sh`: выключает kernel HPS (`/proc/hps/enabled=0`), держит
  ядра 0–3 онлайн, каждые 10 с пишет температуры/частоты в
  `/var/log/hub-monitor.log`; при максимальной температуре >=75°C ставит max
  936 МГц, >=85°C — 702 МГц.
- `/usr/bin/cpu_test.sh`: тест нагрузки 4 ядра, 60 с, замер температур каждые 5 с.

## Проверка

- Собранный ARM-бинарь BusyBox проверен в chroot на самом хабе: `BUSYBOX_RUNS`.
- Синтаксис `/init`, `S00hub`, `cpu_thermal.sh`, `cpu_test.sh` проверен busybox `sh -n`.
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
- Ещё **не проверялось** на живом Linux: WMT/Wi-Fi (`wmt_loader`,
  `6620_launcher`, `wlan0`), Zigbee/Z-Wave, LVGL/framebuffer, камера,
  полный ребут-тест всех подсистем.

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
