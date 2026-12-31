# Стоковая система MCLH-01 (Eleps / MT6732): состав и происхождение

Документ фиксирует результаты распаковки и анализа штатной прошивки (этап **T1.1**).
Проверка выполнена по полному дампу eMMC и артефактам, извлечённым локально в
`work/extracted/` (каталог `work/` не коммитится, см. `.gitignore`).

## 1. Источники и происхождение

| Что | Где в исходниках | Параметры / результат |
|---|---|---|
| Полный дамп eMMC | `backup/mmcblk0.img.gz` | 582 693 742 байта; `backup/backup.log` = `BACKUP_OK 582693742` |
| `system.img` (p2) | внутри дампа | ext4 со смещения **128 МиБ**, длина раздела 1312 МиБ; распакован в `work/extracted/system_root` |
| `userdata.img` (p19) | внутри дампа | смещение **1552 МиБ**, длина 2160 МиБ; смонтирован/скопирован в `work/extracted/userdata_dump` |
| Штатный `boot.img` (p7) | `stock/partitions/07_boot.img` | SHA256 `0ef6cc6e…3846fb`; совпадает с `backup/boot-before-flash.img` |
| Штатная ramdisk | `stock/kernel/stock-ramdisk.cpio.gz` | MTK-заголовок `ROOTFS` 512 байт + gzip cpio; распакована в `work/extracted/stock_ramdisk` |
| Ядро | `stock/kernel/zImage` | gzip-член со смещением 18 676 → `work/extracted/z_18676.bin`; загружается по `0xc0008000`, символы из `work/extracted/kallsyms_hub.txt` |

Важно разделять датировку файлов:

- **2019 и ранее** — вендорская прошивка (`v0.78`, сборка 04.12.2019). Основная масса
  файлов `system` имеет mtime 2019-12-04, часть библиотек — 2015-08-27.
- **2026** — пользовательские доработки (adb/telnet, `zbridge`, `lan_mode.sh`,
  `install-recovery.sh`, отключение `LytWatchDog`, заменённые APK и т. п.). Они не
  являются частью исходной прошивки Life Control/Eleps.

## 2. Build properties (2019)

Из `system/build.prop` и `ramdisk/default.prop`:

- Android **4.4.4**, `ro.build.id=KTU84P`, `ro.build.version.incremental=eng.root.1575415304`.
- `ro.build.display.id=v0.78`, дата сборки: **04.12.2019 02:24:35 MSK**, host `mimik-S5520UR`.
- Модель `Eleps`, проект `mt6752_lwt_h89_om_kk`, производитель `alps`.
- Платформа: `ro.mediatek.platform=MT6752`, `ro.mediatek.version.release=ALPS.KK2.MP13.V1.16`;
  FOTA: `MTK6732_KK` / `ALYT6732_KK`.
- Wi-Fi: `mediatek.wlan.chip=CONSYS_MT6752`, `persist.mtk.wcn.combo.chipid=-1`;
  `ro.btstack=blueangel`; `ro.sf.hwrotation=90`.
- USB: `ro.sys.usb.storage.type=mtp,mass_storage`, `persist.service.adb.enable=1`,
  `service.adb.tcp.port=5555`, `persist.adb.tcp.port=5555`.
- `default.prop` (ramdisk): `ro.secure=1`, `ro.debuggable=0`.

## 3. Штатный init и сервисы

Ramdisk содержит `init.rc`, `init.mt6752.rc`, `init.project.rc`, `init.usb.rc`,
`init.modem.rc`, `init.ssd.rc`, `init.charging.rc`, `factory_init.rc`,
`factory_init.project.rc`, `fstab`, `sbin/power_on`, `sbin/gpio_set` и др.

`init.project.rc` (раздел `on fs`):

- монтирует `ext3 /dev/block/mmcblk0p2 /system`;
- делает `symlink /system/data /data`;
- содержит вендорские workaround'ы `chmod 0777 /` и `/system/data/system`;
- создаёт/настраивает узлы устройств, WMT-узлы и права (см. раздел 4).

### 3.1 Сервисы, активные в стоковом Android

| Сервис | Команда / назначение | Файл |
|---|---|---|
| `wmtLoader` | `/system/bin/logwrapper /system/bin/wmt_loader`, `oneshot`, class `main` | `init.project.rc` |
| `conn_launcher` | `/system/bin/logwrapper /system/bin/6620_launcher -p /system/etc/firmware/`, class `core` | `init.project.rc` |
| `eth0setup` | `/system/bin/sh /system/bin/eth0_setup`, `oneshot`, class `core` | `init.project.rc` |
| `resetlongpress` | `/system/bin/sh /system/bin/reset_longpress`, class `core` | `init.project.rc` |
| `wdk_kicker` | `/sbin/busybox sh -c "while true; do echo 0 20 30 > /proc/wdk; usleep 50000; done"` | `init.rc` |
| `power_on` | `/sbin/power_on`, `oneshot`, class `core`; открывает `/dev/lytradiopower` и делает `ioctl(fd, 2, &zero)` — это перехватывается VFS как `FIGETBSZ`, до драйвера не доходит и для GPIO/питания является no-op (см. `hardware-map.md`, 2.1) | `init.rc` |
| `telnetd` | `/sbin/telnetd -p 2323 -l /system/bin/sh`, `user root` | `init.rc` |
| `flash_recovery` | `/system/etc/install-recovery.sh`, `oneshot`, class `main` | `init.rc` |
| `ueventd`, `healthd`, `vold`, `netd`, `servicemanager`, `zygote`, `surfaceflinger`, `media`, `installd`, `keystore`, `fotabinder` и др. | стандартный Android 4.4 init | `init.rc` |

### 3.2 Отключённые/неактивные сервисы

- `crond` — закомментирован в `init.project.rc` комментарием
  `# DISABLED (patched 14.09)`; в `system/bin/crond` подменён 24-байтной заглушкой
  (2026-06-24), возвращающей 0.
- `shell_wdog.sh` — отключён (в 2026 также убран из `eth0_setup`, так как приводил к
  перезагрузкам).
- `set_ppp`, `set_pppoe`, `dhcpcd_eth0` — `disabled` в `init.project.rc`.
- `console` — `disabled`, запускается только при `ro.debuggable=1`.
- `adbd`, `sshd`, `racoon`, `mtpd`, `bootanim`, `dumpstate`, `mdnsd` — `disabled` или
  управляются свойствами USB; `adbd` включается через USB-конфигурацию/`persist.adb.tcp.port`.

## 4. Устройства и права в стоковом Android (`init.project.rc`)

| Устройство / узел | Тип / major:minor | Права, владелец | Примечание |
|---|---|---|---|
| `/dev/ttyMT0` | tty | `0666 system:system` | в комментарии init — «for sensors»; 921600 на живом хабе |
| `/dev/ttyMT1` | tty | `0666 system:system` | комментарий «for sensors» |
| `/dev/ttyMT2` | tty | `0666 system:system` | комментарий «Connectivity BT/FM/GPS usage» |
| `/dev/ttyMT3` | tty | в `init.project.rc` не настроен | присутствует в ядре |
| `/dev/et6034a` | misc | `0666 system:system` | драйвер LED/I2C |
| `/dev/lytradiopower` | misc 242:0 | `0666 system:system` | GPIO-контроллер питания/управления (`BEIDOU`) |
| `/dev/lyt_buttons` | misc | `0666 system:system` | кнопки, EINT44 |
| `/dev/lyt_gpioctl` | misc | `0777 system:system` | ABI см. `hardware-map.md` |
| `/dev/spidev0.1` | spidev 155:0 | `0666 system:system` | `spi0.1` / `1100a000.SPI1` |
| `/dev/lyt_spi_status` | misc | `0666 system:system` | чтение GPIO73 |
| `/dev/lyt_cc_irq` | misc | `0666 system:system` | чтение GPIO59 |
| `/dev/lyt_cc_icp_data` | misc | `0666 system:system` | чтение GPIO89 |
| `/dev/lyt_zb_prog_data` | misc | `0666 system:system` | чтение GPIO127 |
| `/dev/ircontrol` | misc | `0666 system:system` | ИК-передатчик (bit-bang GPIO) |
| `/sys/class/sec/sec_ir/ir_send` | sysfs | `0666` | интерфейс ИК |
| `/dev/stpwmt` | mknod c 190:0 | `0660 system:system` | WMT STP |
| `/dev/stpgps` | mknod c 191:0 | `0660 gps:gps` | GPS |
| `/dev/stpbt` | mknod c 192:0 | `0660 bluetooth:radio` | BT |
| `/dev/wmtWifi` | mknod c 153:0 | `0660 system:system` | WMT Wi-Fi |
| `/dev/fm` | mknod c 193:0 | `0660 system:media` | FM |
| `/dev/wmtdetect` | misc 154:0 | `0660 system:system` | WMT detect |
| `/dev/GAF001AF`, `/dev/DW9714AF`, `/dev/AD5820AF`, `/dev/BU64745GWZAF` | camera | `0660 system:camera` | узлы камеры |

В `init.project.rc` также есть `insmod /system/lib/modules/mtk_wmt_detect.ko`, но каталог
`/system/lib/modules` пуст, а файлов `*.ko` на диске нет: все драйверы встроены в ядро
3.10.48. На живом Linux-хабе права отличаются: mdev создаёт узлы как `root:root`
`crw-rw----` — Android-права из `init.project.rc` не применяются.

## 5. WMT / Wi-Fi: что есть в стоке

- `/system/bin/wmt_loader` — ссылается на `/dev/wmtdetect`, `/proc/wmt_tm/wmt_tm`,
  `/proc/driver/wmt_aee`, `/proc/driver/wmt_dbg`.
- `/system/bin/6620_launcher` — в стоке запускается как
  `6620_launcher -p /system/etc/firmware/`; в строках есть `/dev/stpwmt`,
  `/dev/ttyMT2`, примеры `-d /dev/ttyMT1`, `/dev/ttyMT2`, `/dev/ttyHS2`.
  На живом Linux-хабе (образ №7) процесс держит только fd 3 → `/dev/stpwmt`;
  `/dev/ttyMT2` им не открыт.
- `/system/etc/firmware/`: `WIFI_RAM_CODE_6752` (416 768 байт), `WIFI_RAM_CODE`,
  `WIFI_RAM_CODE_E6`, `WIFI_RAM_CODE_MT6628`, `WIFI_RAM_CODE_MT6630`, `WMT_SOC.cfg`
  (98 байт: `coex_wmt_ant_mode=1`, параметры GPS LNA, `co_clock_flag=0`,
  `sdio_driving_cfg=0`), прошивки FM `mt6627/*`, модемные `dsp_1_*`/`modem_1_*` и др.
- `build.prop` указывает `mediatek.wlan.chip=CONSYS_MT6752` и
  `persist.mtk.wcn.combo.chipid=-1`. Точная модель комбо-чипа (в плане упоминается
  MT6625L) по этим файлам не доказана; это гипотеза.
- Проверено на живом Linux-хабе (2026-12-25): при смонтированном ro `/system`
  (p16), `/dev/__properties__` (128 КиБ с сигнатурой `PROP`) и
  симлинках `/etc/firmware`, `/etc/fmr` выполняются
  `wmt_loader` (регистрирует WMT/WLAN-драйверы) и
  `6620_launcher -p /system/etc/firmware/` (открывает `/dev/stpwmt`), после
  `echo 1 > /dev/wmtWifi` появляется `wlan0` (MAC `00:08:22:ec:31:38`,
  драйвер `mtk_wmtd`). Стоковый `/system/bin/wpa_supplicant -iwlan0 -Dnl80211`
  создаёт control-сокет `wlan0` и сбрасывает UID до 1010; обмен через
  SOCK_DGRAM проверен вспомогательной утилитой (`PING`→`PONG`, `STATUS`,
  `SCAN`→`OK`, `SCAN_RESULTS` со списком WPA2-сетей). Штатный `wpa_cli` к
  этому сокету подключиться не сумел, поэтому в образе используется
  `wifictl` (`tools/wifictl.c`). Поскольку `wpa_supplicant` сбрасывает UID до
  1010, а корень p17 (`/mnt/cache`) имеет права `0770`, `S45wifi` выставляет
  `chmod o+x /mnt/cache`; без этого `wpa_supplicant` молча завершается с кодом
  255 и не создаёт control-сокет.
- Важно: повторный запуск `wmt_loader`/`6620_launcher` и повторное
  `echo 1 > /dev/wmtWifi` при уже существующем `wlan0` в одном из тестов
  привёл к сбросу/зависанию платы (точная причина не доказана; вероятна
  небезопасная повторная инициализация WMT). Поэтому `S45wifi` инициализирует
  WMT только один раз за загрузку и только при отсутствии `wlan0`, а
  `stop`/`restart` управляют лишь `wpa_supplicant` и `udhcpc`.

## 6. Ключевые вендорские библиотеки и бинарники (2019)

| Файл | Что делает / JNI | Устройства и примечания |
|---|---|---|
| `lib/libalytjni.so`, `libalytjni_2.so`, `libalytjni_4G.so`, `libalytjni3.so`, `libalytjni_orig.so`, `libalytjni_zigbee4G.so`; `vendor/lib/libalytjni_4G_debug.so` | `Java_com_takeoff_MazeDomotics_AlytJni_*` (в `_2`/`_4G_debug` — `zigbeedemo`): `openSerial`, `serialSendData`, `serialReceiveData`, `openSpi`, `openSpiSrdy`, `spiWriteRead`, `openLytRgbLed`, `openCapacitorKey` | `/dev/spidev0.1`, `/dev/lyt_spi_status`, `/dev/lyt_buttons`, `/dev/et6034a`, `/dev/lytradiopower`; путь serial задаётся вызывающим (`GetStringUTFChars`), `open(path, O_RDWR|O_NOCTTY)`, termios 115200 8N1; строки `open beidou device`, `ttyMT0` — текст логов |
| `lib/libserial-data-transmission-alyt.so` | `Java_com_takeoff_MazeDomotics_SerialDataTransmission_*`; `openSerial(path)` настраивает termios 115200 8N1 и вызывает `bdPoweron` | `bdPoweron`: `open("/dev/lytradiopower")` → `ioctl(fd, 0x13)` → `close`; `0x13` в драйвере = GPIO92=1 |
| `lib/libserial-data-transmission2.so` | `Java_com_gpsstandard_mazezwave_SerialDataTransmission_*` | `/dev/mcu` (`O_RDWR`, без termios) — на живом хабе отсутствует |
| `lib/libserial-data-transmissio.so` | `Java_com_takeoff_MazeDomotics_SerialDataTransmission_*` | `/dev/tcc-uart0`, termios 115200 8N1 — на живом хабе отсутствует |
| `lib/liblyt_gpio_control.so` | JNI-обёртка GPIO | `/dev/lyt_gpioctl` |
| `lib/libbluetooth_relayer.so` | serial/UART helper | `/dev/ttyMT%d`, `/dev/ttyGS2` |
| `bin/6620_launcher`, `bin/wmt_loader`, `bin/factory` | WMT/BT/FM/GPS и заводские тесты | строки `/dev/ttyMT2`, `/dev/stpwmt`, `/dev/wmtdetect`; `factory` упоминает `/dev/tty0` и др. |

В `LytCentral` (`classes.dex` из `/system/app/LytCentral.apk`) найдены вызовы
`AlytJni.openSerial`, `SerialDataTransmission.openSerial` и весь Z-Wave-тракт
`com.takeoff.b.*`, а также Zigbee-слой `com.takeoff.zigbeedemo.*`; разбор
транспорта, termios и кандидатов путей — в `docs/hardware-map.md`, разделы
1.1–1.2. Библиотеки `libserial-data-transmission2.so` и
`libserial-data-transmissio.so` относятся к альтернативным вариантам
платы/модулей (`/dev/mcu`, `/dev/tcc-uart0`) и не подтверждаются наличием
устройств на живом хабе.

## 7. Пользовательские доработки 2026 года (не вендор)

По mtime и содержимому в `system` изменены:

- `bin/eth0_setup` (2026-09-17) — LAN GPIO 31/32/34 и порты 5555/2323/9999, отключение
  `shell_wdog.sh`, делегирование LAN-режимов в `/system/etc/zbridge/lan_mode.sh`.
  Сохранённая копия штатного/раннего скрипта: `etc/zbridge/backup/eth0_setup.orig`
  (2014-01-01; уже с закомментированным `crond`). `etc/zbridge/eth0_setup.orig`
  (2026-09-15) — предыдущая пользовательская версия, не вендорская.
- `etc/install-recovery.sh` (2026-09-17) — стартовый скрипт `zbridge`: ADB root/TCP 5555,
  журнал загрузок, обход KPOC без батареи, телеметрия питания, FTP, запуск
  `HubLauncher`, timezone, `lan_mode.sh`, `hb.sh`.
- `etc/zbridge/` — пользовательский каталог 2026 года: `busybox`, `lan_mode.sh`,
  `hb.sh`, `alyt_fence.sh` (отключает вендорский `LytWatchDog` и закрывает его
  устройства), `zbridge_keeper.sh`, `zbridge_tcp2` (2026-09-15), диагностические скрипты,
  каталог `backup/` с копиями как вендорских файлов (`LytWatchDog.apk.orig`,
  `shell_wdog.sh.orig`, `recovery.xml.orig`), так и промежуточных 2026-версий
  (`*.before_*`).
- `zbridge_tcp2` — синтетический TCP-мост, который **сам генерирует ответы ZNP**;
  его логи/строки нельзя использовать как доказательство реального протокола модуля.
  Это относится именно к версии из нашего дампа (2026-09-15). В сторонней
  прошивке Qwarts 404 Beta.4 (11.12.2026, в наш дамп не входит) уже используется
  другой, прозрачный `zbridge_tcp2` с реальным CC2538 Z-Stack 3.0.2 ZNP по SPI;
  см. `docs/qwarts.md`.
- `bin/crond` — 24-байтная заглушка (2026-06-24).
- `lib/libduktape.so` (2026-06-20), `media/bootanimation.zip*`, `etc/hosts`,
  `etc/resolv.conf`, `etc/hub_timezone.conf`, `app/MQTTDash.apk` (2026-09-15),
  `app/HubLauncher.apk` (2026-09-18), `app/LytWatchDog.apk.off`.

В `userdata` найдены установленные пользовательские пакеты `it.alyt.hublauncher` и
`net.routix.mqttdash`; журналы `work/extracted/userdata_dump/` в основном относятся к
2026-доработкам (включая `zbridge_daemon.log` — 2026 синтетический лог).

## 8. Открытые вопросы T1.1/T1.2

- Точная модель Zigbee- и Z-Wave-модулей по файлам не доказана. По сторонним
  данным Qwarts (`docs/qwarts.md`): Zigbee — CC2538 на SPI, Z-Wave на MCLH-01
  не распаян, CC1110 распаян (но Qwarts указывает SPI, а вендорский helper —
  `/dev/ttyMT2`). **Живой обмен с CC2538 на нашем Linux подтверждён**:
  после reset GPIO146/36/37 запрос `04 25 05 00 00 00 00` даёт ответ
  `01 65 05 00`; нативный мост `tools/zbridge.c`/`S50zigbee` отдаёт его по
  TCP :9999 (`docs/qwarts.md`). Прошивка чипа и сопряжение датчика ещё не
  проверены; TC-команда Qwarts `01 2f 09 00` на нашей вендорской прошивке
  несовместима (оставляет SRDY=1 до reset).
- Старый `zbridge_tcp2` из нашего дампа не может служить подтверждением
  протокола Zigbee; прозрачный мост Qwarts 404 Beta.4 — отдельный артефакт.
- WMT/Wi-Fi: ручной запуск, создание `wlan0`, control-сокет и сканирование
  сетей проверены на живом Linux; автоматический запуск из образов №7/№8 и
  перезагрузка проверены. Полное подключение WPA2 и получение IP по DHCP не
  проверены (нет тестовых учётных данных).
- Отсутствующие `/dev/mcu` и `/dev/tcc-uart0` — вероятно, варианты других плат/модулей;
  на живом MCLH-01 их нет.
