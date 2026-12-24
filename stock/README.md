# Штатные (стоковые) компоненты MCLH-01 / Eleps

Источник: полный дамп eMMC `backup/mmcblk0.img.gz` (проверен по md5).

## Загрузчики
- `partitions/06_lk.img` — Little Kernel (штатный загрузчик, раздел `lk`, p6).
- `bootloaders/mmcblk0boot0.img`, `mmcblk0boot1.img` — служебные области eMMC.
- `partitions/01_proinfo.img` — заводская информация/конфигурация.
- `partitions/05_seccfg` отсутствует в срезе; при необходимости берётся из полного дампа.
- `partitions/09_secro.img`, `13_tee1.img`, `14_tee2.img` — защищённые разделы.

## Ядро и драйверы
- `partitions/07_boot.img` — штатный boot-образ (ядро + Android ramdisk), раздел `boot`, p7.
- `kernel/zImage` — штатное ядро Linux 3.10.48 (ARM 32-bit, MT6732/MT6752).
  Все драйверы (lyt_spi, lyt_gpioctl, WMT/Wi-Fi, DSI/ILI9488, камера, thermal/HPS)
  встроены в это ядро; загружаемых модулей `*.ko` в устройстве нет.
- `kernel/stock-ramdisk.cpio.gz` — штатная Android ramdisk (можно вернуть для отката).
- `firmware/` — штатные прошивки Wi-Fi/BT/GPS (WMT), конфиги Wi-Fi и thermal.

## Целостность
`SHA256SUMS` — контрольные суммы всех файлов раздела `stock/`.
