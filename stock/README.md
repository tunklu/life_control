# Штатные (стоковые) компоненты MCLH-01 / Eleps

## Происхождение и достоверность

Источник — полный дамп eMMC `backup/mmcblk0.img.gz` (582 693 742 байта;
`backup/backup.log` = `BACKUP_OK 582693742`). Дамп снят до экспериментов с
загрузкой; для отката сохранён штатный `boot`.

Подробный разбор состава системы, init-сервисов, прав и пользовательских
доработок 2026 года — в `../docs/stock-system.md`; карта периферии — в
`../docs/hardware-map.md`.

Важно разделять датировку файлов:

- **2019 и ранее** — вендорская прошивка Life Control/Eleps (`v0.78`, сборка
  04.12.2019, Android 4.4.4). Основная масса файлов `system` имеет mtime
  2019-12-04, часть библиотек — 2015-08-27.
- **2026** — поздние пользовательские доработки (`zbridge`, `lan_mode.sh`,
  `install-recovery.sh`, adb/telnet, отключение watchdog, заменённые APK и т.п.).
  Они не являются частью заводской прошивки.

## Загрузчики

- `partitions/06_lk.img` — Little Kernel (штатный загрузчик, раздел `lk`, p6).
- `bootloaders/mmcblk0boot0.img`, `mmcblk0boot1.img` — служебные области eMMC.
- `partitions/01_proinfo.img` — заводская информация/конфигурация.
- `partitions/02_nvram.img` — NVRAM.
- `partitions/05_seccfg` отсутствует в срезе; при необходимости берётся из полного дампа.
- `partitions/09_secro.img`, `13_tee1.img`, `14_tee2.img` — защищённые разделы.
- `partitions/10_para.img`, `11_logo.img` — служебные разделы.

## Ядро и драйверы

- `partitions/07_boot.img` — штатный boot-образ (ядро + Android ramdisk), раздел
  `boot`, p7; SHA256 `0ef6cc6e…3846fb`. Совпадает с `backup/boot-before-flash.img`.
- `kernel/zImage` — штатное ядро Linux 3.10.48 (ARM 32-bit, MT6732/MT6752),
  `#1 SMP PREEMPT Wed Dec 4 02:21:32 MSK 2019`.
  Все драйверы (lyt_spi, lyt_gpioctl, WMT/Wi-Fi, DSI/ILI9488, камера, thermal/HPS)
  встроены в это ядро; загружаемых модулей `*.ko` в устройстве нет.
- `kernel/stock-ramdisk.cpio.gz` — штатная Android ramdisk (512-байтный MTK-заголовок
  `ROOTFS` + gzip cpio); распаковывается в Android init/ramdisk для отката и изучения.
- `firmware/` — штатные прошивки Wi-Fi/BT/GPS/FM (WMT), конфиги Wi-Fi, thermal и
  touchpanel (см. ниже).

### Что удалось извлечь и проверить

- `system.img` (p2) — ext4 со смещения 128 МиБ внутри дампа, длина раздела 1312 МиБ;
  распакован в `work/extracted/system_root` (локально, не коммитится).
- `userdata.img` (p19) — смещение 1552 МиБ, длина 2160 МиБ; содержимое/logs
  разобраны в `work/extracted/userdata_dump`.
- Штатная ramdisk распакована в `work/extracted/stock_ramdisk`; `07_boot.img` и
  `backup/boot-before-flash.img` идентичны, ядро извлекается из `boot.img` как
  gzip-член со смещения 18 676 байт.
- В `system` подтверждено отсутствие `*.ko` и пустой `/system/lib/modules`:
  `init.project.rc` пытается сделать `insmod mtk_wmt_detect.ko`, но файла нет.
- Штатный Android init и сервисы (`wmtLoader`, `conn_launcher`, `eth0setup`,
  `resetlongpress`, `wdk_kicker`, `power_on`, `telnetd`, `flash_recovery` и др.),
  права устройств и WMT-узлы задокументированы в `docs/stock-system.md`.
- Стоковые файлы 2019 года отделены от доработок 2026 года (список изменённых
  файлов и их назначение — `docs/stock-system.md`, раздел 7).
- На живом Linux-хабе проверены UART/I2C/SPI/input/fb/GPIO и статусные узлы;
  результаты и открытые вопросы — `docs/hardware-map.md`.
- WMT/Wi-Fi в Linux проверен вручную на живом хабе: `wmt_loader`,
  `6620_launcher` и `echo 1 > /dev/wmtWifi` создают `wlan0`, `wpa_supplicant`
  поднимает control-сокет, сканирование сетей работает через `wifictl`.
  Автоматический запуск `S45wifi` и перезагрузка проверены на образе №7;
  полное подключение WPA2/DHCP ещё требует проверки. Zigbee и Z-Wave в Linux
  ещё не запускались; `zbridge_tcp2` 2026 года синтетический и не является
  доказательством протокола.

## Содержимое `firmware/`

- `firmware/WMT_SOC.cfg` — `coex_wmt_ant_mode=1`, параметры GPS LNA,
  `co_clock_flag=0`, `sdio_driving_cfg=0`.
- `firmware/WIFI_RAM_CODE_6752` (416 768 байт) и другие варианты
  `WIFI_RAM_CODE*` (MT6628/MT6630/E6), модемные `dsp_1_*`/`modem_1_*`, FM
  `mt6627/*`, `S_ANDRO_SFL.ini`.
- `wifi/` — `wpa_supplicant.conf` и overlay-конфиги.
- `tp/` — `thermal.conf`, `thermal.off.conf`, `.ht120.mtc`.

Модель комбо-чипа в плане указана как MT6625L, но по файлам `build.prop`
(`CONSYS_MT6752`) и `firmware/` она однозначно не доказана; это гипотеза.

## Целостность

`SHA256SUMS` — контрольные суммы всех файлов раздела `stock/` (включая ядро,
ramdisk, boot, firmware и разделы загрузчиков). Для проверки:

```sh
sha256sum -c stock/SHA256SUMS
```
