# Минимальная Linux-система для MCLH-01 (Eleps, MT6732, Android 4.4.4)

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
BusyBox init, статическая таблица /dev + mdev, rootfs = initramfs (`cpio.gz`).

Исходники конфигурации: `buildroot/mt6732_hub_defconfig`, `buildroot/busybox.fragment`,
`buildroot/overlay/`.

Команды:
```
tar -xf buildroot-2026.11.tar.xz -C /tmp/br
cp buildroot/mt6732_hub_defconfig /tmp/br/buildroot-2026.11/configs/
cd /tmp/br/buildroot-2026.11
env -u LD_LIBRARY_PATH make O=/tmp/br/out mt6732_hub_defconfig
env -u LD_LIBRARY_PATH make O=/tmp/br/out -j$(nproc)
```
Результат: `/tmp/br/out/images/rootfs.cpio.gz`.

Обёртка ramdisk в MTK-заголовок `ROOTFS` (512 байт, как в стоке) и сборка boot-образа
со штатным ядром:
```
python3 build/mkboot.py stock/partitions/07_boot.img out/ramdisk-mt6732-linux.img out/boot-mt6732-linux.img
```
Проверено: при подстановке штатной ramdisk скрипт даёт файл, побайтно равный
штатному `07_boot.img`; ядро в `out/boot-mt6732-linux.img` побайтно совпадает со стоковым.
Размер boot-раздела 16 МБ, поэтому прошивки Wi-Fi (13 МБ в gzip) в ramdisk не
включены — их можно положить позже на отдельный раздел/смонтировать stock system.

## Что делает система при загрузке
- `/init`: монтирует proc/sys/tmp/run/devpts, создаёт базовые /dev, запускает mdev,
  передаёт управление BusyBox init.
- `/etc/init.d/S00hub`: hostname `smart-hub`, поднимает `eth0` (192.168.10.80/24,
  шлюз 192.168.10.1), запускает `telnetd -l /bin/sh -p 2323` (root-шелл из LAN),
  запускает `/usr/bin/cpu_thermal.sh`.
- `/usr/bin/cpu_thermal.sh`: выключает kernel HPS (`/proc/hps/enabled=0`), держит
  ядра 0-3 онлайн, каждые 10 с пишет температуры/частоты в `/var/log/hub-monitor.log`;
  при максимальной температуре >=75°C ставит max 936 МГц, >=85°C — 702 МГц.
- `/usr/bin/cpu_test.sh`: тест нагрузки 4 ядра, 60 с, замер температур каждые 5 с.

## Проверка
- Собранный ARM-бинарь BusyBox проверен в chroot на самом хабе: `BUSYBOX_RUNS`.
- Синтаксис `/init`, `S00hub`, `cpu_thermal.sh`, `cpu_test.sh` проверен busybox `sh -n`.
- На штатном ядре проведён тест 4 ядер под полной нагрузкой: нагрев 44→47.6°C за 50 с,
  перегрева нет; подробности в `build/thermal-test.log`.
- Реальная загрузка `out/boot-mt6732-linux.img` НЕ проверялась: образ не прошивался
  (риск: при ошибке загрузки нет ADB, для восстановления нужны USB-перемычки и
  SP Flash Tool). Штатный `boot.img` сохранён для отката.

## Прошивка (только после решения пользователя)
```
adb -s 192.168.10.80:5555 shell 'cat /dev/block/mmcblk0p7' > /tmp/boot_before_flash.img
adb -s 192.168.10.80:5555 push out/boot-mt6732-linux.img /data/local/tmp/boot-new.img
adb -s 192.168.10.80:5555 shell 'dd if=/data/local/tmp/boot-new.img of=/dev/block/mmcblk0p7 bs=4096; sync; reboot'
```
Откат: прошить обратно `stock/partitions/07_boot.img` тем же способом (если доступен ADB)
или через SP Flash Tool / recovery.
