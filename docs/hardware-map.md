# Карта периферии MCLH-01 (Eleps, MT6732): подтверждённые факты и гипотезы

Документ фиксирует результаты этапа **T1.2** по живому хабу с образами №7/№8 и по
декомпиляции штатного ядра 3.10.48 / вендорских библиотек и `LytCentral`
(2019, отдельно от доработок 2026 года). Дополнительно учтены сведения
стороннего проекта Qwarts (прошивка 404 Beta.4, декабрь 2026), см.
`docs/qwarts.md` и отдельную пометку в разделах ниже; они **не проверены** на
нашем хабе. Всё, что не проверено на устройстве или не доказано кодом, явно
помечено как гипотеза.

Обозначения достоверности:

- **подтверждено** — видно в `/proc`, `/sys`, `/dev`, живом тесте или в дизассемблере
  конкретного драйвера/библиотеки;
- **кандидат** — есть косвенные признаки (имена узлов, строки, вызовы), но привязка
  к конкретному радиомодулю не доказана;
- **неизвестно** — данных пока нет.

## 1. UART (`ttyMT0..3`)

Подтверждено на живом хабе: ядро `3.10.48 #1 SMP PREEMPT Wed Dec 4 02:21:32 MSK 2019`,
модулей нет (`/proc/modules` пуст), UART-драйвер `mtk-uart` встроенный.
Тайминг/раскладка подтверждены через `/sys/bus/platform/drivers/mtk-uart`,
`/proc/tty/driver/mtk-uart` и `/proc/interrupts`.

| Узел | Платформенное устройство / MMIO | IRQ | Live termios (простой) | Назначение / доказательства |
|---|---|---|---|---|
| `/dev/ttyMT0` (204:209) | `11002000.AP_UART0` | 123 | `921600`, `cflag=0x1cb7` | Консоль ядра Linux (`console=ttyMT0,921600n1` в `/proc/cmdline`); IRQ 123 активен (`mtk-uart`, tx ~833680, rx 0). В стоковом `init.project.rc` — комментарий «for sensors»; `factory`/`meta_tst` упоминают порт. Вендорский Z-Wave `openSerial` для HUB_3G (fallback-ветка `com.takeoff.b.a.a`) задаёт `/dev/ttyMT0` и 115200 8N1. |
| `/dev/ttyMT1` (204:210) | `11003000.AP_UART1` | 124 | `9600`, `cflag=0xcbd` | В `init.project.rc` — «for sensors». Вендорский Z-Wave `openSerial` для HUB_4G (`com.takeoff.b.a.a.f()`) задаёт `/dev/ttyMT1` и 115200 8N1; HUB_4G — значение по умолчанию, SDK 19 → ожидаемый путь Z-Wave. `6620_launcher` упоминает `/dev/ttyMT1` лишь в примере `-d`. Живые пробы на 115200 и 9600 без ответа (`rx=0`), см. 1.1; Qwarts утверждает, что Z-Wave на MCLH-01 не распаян. |
| `/dev/ttyMT2` (204:211) | `11004000.AP_UART2` | 125 | `9600`, `cflag=0xcbd` | В `init.project.rc` — «Connectivity BT/FM/GPS usage». `6620_launcher` имеет default `-d /dev/ttyMT2`, но на живом хабе процесс держит только `/dev/stpwmt`. Вендорский helper CC1110 `com.takeoff.MazeDomotics.a` открывает `/dev/ttyMT2` (см. 1.2). |
| `/dev/ttyMT3` (204:212) | `11005000.AP_UART3` | 126 | `9600`, `cflag=0xcbd` | В стоковом `init.project.rc` не настраивается; потребителя в коде вендора не найдено. Кандидат на резервный/внешний UART. |

Live termios в таблице снят при простое, когда порт никто не открывал (все четыре
порта создаются mdev как `root:root 0660`, в отличие от `0666 system:system` в
`init.project.rc`). Вендорские Z-Wave-библиотеки при `openSerial` сами переводят
порт в **115200 8N1** (подробности в 1.1). На живом хабе `ttyMT1..3` не открыты
ни одним процессом (`tx=0 rx=0`), а `ttyMT0` используется только консолью ядра.

Дополнительно:

- Все четыре порта имеют `uartclk=26000000`, FIFO 16 байт; в `/proc/interrupts`
  IRQ 124–126 имеют счётчики 2/1/1 без активной нагрузки.
- В `/proc/interrupts` видны **IRQ 136–138** с действием `mtk-uart` и нулевым
  счётчиком; `/proc/irq/136..138/mtk-uart` существует. В
  `/sys/bus/platform/drivers/mtk-uart` привязаны только четыре `AP_UART0..3`.
  Источник этих трёх IRQ пока **неизвестен** (возможны неиспользуемые/виртуальные
  линии из DT или DMA-каналы; требует отдельной проверки).
- В дереве есть каналы AP_DMA для UART (`11000300..11000680`).
- `libserial-data-transmission2.so` ссылается на `/dev/mcu`, а
  `libserial-data-transmissio.so` — на `/dev/tcc-uart0`. Оба узла на живом хабе
  **отсутствуют**; вероятно, это варианты других плат/модулей.
- `libbluetooth_relayer.so` ссылается на `/dev/ttyMT%d` и `/dev/ttyGS2`.

### 1.1. Z-Wave: выбор транспорта в вендорском `LytCentral` (2019)

Разобраны `classes.dex` (`LytCentral`) и `.so` из `/system/lib`; это
**доказательства уровня кода**, но не подтверждение реального обмена с модулем.
Пакет `com.takeoff.datadealer.zw.*` и классы `com.takeoff.b.*` относятся к
Z-Wave-тракту приложения.

- `Lit/a/a/a.a` — статическое поле типа `Lit/a/a/a$a`; в `<clinit>` ему
  присваивается `HUB_4G` (`HUB_3G` — ordinal 0, `HUB_4G` — ordinal 1).
  Сеттера в `LytCentral` не найдено: значение по умолчанию — **HUB_4G**.
- `com.takeoff.c.a.a.a()` создаёт `com.takeoff.b.a.c` и оборачивает его в
  `com.takeoff.datadealer.zw.a`; менеджер `com.takeoff.b.a$a` вызывает
  open/close/read/write через `com.takeoff.b.d`.
- `com.takeoff.b.a.c` хранит два кандидата: поле `b` = `com.takeoff.b.a.b`
  (пробуется первым) и поле `c` = `com.takeoff.b.a.a` (fallback). После первого
  успешного открытия выбранный кандидат закрепляется в поле `a`.
- В `com.takeoff.b.a.a` и `com.takeoff.b.a.b` packed-switch синтетического
  `$1.a` отображает `HUB_3G` → 1, `HUB_4G` → 2; таблица переходов подтверждена
  по DEX payload.

| Кандидат (порядок) | Ветка `Lit/a/a/a.a` | Java-вызов → библиотека | Что делает native | Итог на MCLH-01 |
|---|---|---|---|---|
| `com.takeoff.b.a.b` (первый) | HUB_3G | `com.gpsstandard.mazezwave.SerialDataTransmission.openSerial()` → `libserial-data-transmission2.so` | игнорирует аргументы, `open("/dev/mcu", O_RDWR)`, без настройки termios | **fail**: `/dev/mcu` отсутствует |
| `com.takeoff.b.a.b` (первый) | HUB_4G | `MazeDomotics.AlytJni.openSerial("")` → `libalytjni_4G.so` | путь из Java через `GetStringUTFChars`; `open(path, O_RDWR|O_NOCTTY)`; пустая строка → `ENOENT` | **fail**: пустой путь |
| `com.takeoff.b.a.a` (fallback) | HUB_3G | `MazeDomotics.SerialDataTransmission.openSerial("/dev/ttyMT0")` → `libserial-data-transmission-alyt.so` | открывает `/dev/ttyMT0`, termios 115200 8N1, затем `bdPoweron()` → `/dev/lytradiopower` ioctl `0x13` → GPIO92=1 | не выбран при HUB_4G; `/dev/ttyMT0` занят консолью |
| `com.takeoff.b.a.a` (fallback) | HUB_4G | `MazeDomotics.AlytJni.openSerial("/dev/ttyMT1")` → `libalytjni_4G.so` | открывает `/dev/ttyMT1`, termios 115200 8N1, `TCFLSH(TCIOFLUSH)` + `TCSETS` | **ожидаемый путь** на этом хабе (HUB_4G, SDK 19) |

В `com.takeoff.b.a.a` ветки SDK: при `SDK_INT < 16` передаётся `""`, при
`SDK_INT >= 16` — явные пути `/dev/ttyMT1` (HUB_4G) и `/dev/ttyMT0` (HUB_3G).
Стоковый `build.prop` содержит `ro.build.version.sdk=19`, поэтому на MCLH-01
выбираются явные пути. `com.takeoff.MazeDomotics.SerialDataTransmission`
загружает `libserial-data-transmission-alyt.so` при SDK>=16 (иначе
`libserial-data-transmission.so`), а `MazeDomotics.AlytJni` — `libalytjni_4G.so`
для HUB_4G / `libalytjni.so` для HUB_3G. Таким образом, при штатном запуске
Z-Wave-тракта кандидат `b` не откроется, а кандидат `c` откроет
**`/dev/ttyMT1` на 115200 8N1**. Это код-уровневый вывод; фактический ответ
модуля на `/dev/ttyMT1` ещё не снят (см. `T3.3`).

#### Точные termios-настройки Z-Wave-библиотек

Во всех трёх реализациях `openSerial` (проверено дизассемблированием):

- открытие: `open(path, 0x102)` = `O_RDWR | O_NOCTTY`;
- `TCGETS = 0x5401`, `TCSETS = 0x5402` (не `TCSETSW`); `libalytjni*` дополнительно
  вызывают `TCFLSH = 0x540b` с аргументом `2` (`TCIOFLUSH`) перед финальным `TCSETS`;
- итоговый `c_cflag` в младших битах: `0x18b2` = `B115200 | CS8 | CREAD | CLOCAL`;
  предварительно сбрасываются `CBAUD`, `CSIZE`, `CSTOPB`, `PARENB` и `CRTSCTS`;
- `c_iflag &= 0xfffffacd` (сбрасываются `BRKINT`, `INPCK`, `ISTRIP`, `ICRNL`, `IXON`);
- `c_oflag &= ~OPOST`;
- `c_lflag &= ~0x1b` (`ISIG | ICANON | ECHO | ECHOE`);
- `libalytjni_4G.so` дополнительно задаёт `c_cc`: `VQUIT=0x7f`, `VSTOP=0`,
  `VMIN=1`, `VTIME=5` (0.5 с); в более старом `libalytjni_orig.so` —
  `VMIN=0`, `VTIME=0`;
- `libserial-data-transmission-alyt.so` не меняет `c_cc` (остаются значения
  после `TCGETS`), после `TCSETS` вызывает `bdPoweron()`, который открывает
  `/dev/lytradiopower` и делает `ioctl(fd, 0x13, ...)` (GPIO92=1, см. 2.1).
- Альтернативная `libserial-data-transmission.so` (`libserial-data-transmissio.so`)
  открывает фиксированный `/dev/tcc-uart0` и настраивает те же 115200 8N1;
  `libserial-data-transmission2.so` открывает фиксированный `/dev/mcu` и termios
  не настраивает. Оба узла на живом хабе отсутствуют.

#### Вендорский формат кадров Z-Wave-тракта (пока без живой проверки)

- `com.takeoff.b.a.a` собирает запрос как `[0x01, len+1, payload..., XOR]`
  (XOR-контроль `com.takeoff.f.c.a(payload, false)`), отправляет через
  `AlytJni.serialSendData`, ждёт ответ до 3000 мс; в разборе ответа
  sparse-switch по первому байту содержит ветки `2, 6, 15, 18, 24`.
- `com.takeoff.b.a.b` использует запросы с заголовками `0x23`/`0x24`,
  длиной/последовательностью/контрольной суммой и статические init-кадры
  (`21 03 48 01 fd 00`, `21 03 48 01 fe 00`, `21 03 38 01 01 00`,
  `21 03 38 01 02 00`, `21 02 18 02`, `21 06 48 02 f0 38 02 0e`); после
  отправки — задержка 80 мс.
- Это **вендорская обёртка**, а не подтверждённый стандартный Z-Wave Serial API
  (SOF/ACK/checksum Z-Wave пока не сняты на живом модуле).

#### Живые пробы UART на образе №7

Пробы выполнялись с сохранением и восстановлением исходного termios портов
(`stty -g`), без переключения GPIO питания/сброса:

- `/dev/ttyMT1`, 115200 8N1 raw: пассивное прослушивание 2 с — 0 байт; отправка
  стандартного кадра `GET_VERSION` `01 03 00 15 E9` (первая попытка с ошибочной
  контрольной суммой `E8` не в счёт) — 0 байт в ответ; `tx` UART1 увеличился на
  5, `rx` остался 0.
- `/dev/ttyMT1`, 115200 8N1 raw: отправка `MEMORY_GET_ID` `01 03 00 20 DC` —
  0 байт в ответ; `rx=0`.
- `/dev/ttyMT1` на 9600 и `/dev/ttyMT3` на 115200/9600 — та же картина: 0 байт
  в ответ, `rx=0`; счётчики `tx` соответствующих UART растут.
- `/proc/interrupts`: после открытия и записи в `ttyMT1`/`ttyMT3` активны
  IRQ 124 и 126 (`mtk-uart`), т.е. передача обслуживается драйвером; IRQ 136–138
  при этом не менялись. Счётчики `/proc/tty/driver/mtk-uart` после проб:
  UART1 `tx=20 rx=0`, UART3 `tx=10 rx=0`.

Таким образом, отсутствие ответа на `/dev/ttyMT1` не объясняется ошибкой
отправки или IRQ. По сведениям Qwarts (`docs/qwarts.md`) Z-Wave на MCLH-01
**не распаян**, что согласуется с молчанием UART1. Это стороннее утверждение,
которое стоит проверить визуально на плате, но дальнейший поиск Z-Wave-модуля
на этой ревизии имеет низкий приоритет.

### 1.2. Zigbee / CC2538 и CC1110 / 868 МГц по коду вендора

**Zigbee (CC2538 ZNP) — SPI + GPIO, а не UART:**

- В `LytCentral` класс `com.takeoff.zigbeedemo.AlytJni` грузит
  `libalytjni_2.so` для HUB_3G и `libalytjni_4G_debug.so` (в
  `/system/vendor/lib`) для HUB_4G. В Java-классе объявлены только
  SPI/GPIO/capacitor-методы (`openSpi`, `openSpiSrdy`, `spiWriteRead`,
  `readSpiSrdy`, `setGPIO`), вызовов `openSerial` из Java нет — нативные
  `*_openSerial` остались неиспользуемыми экспортами.
- `openSpi()` открывает `/dev/spidev0.1`; `openSpiSrdy()` открывает
  `/dev/lyt_spi_status` (`GPIO73`); `spiWriteRead()` использует
  `ioctl(SPI_IOC_MESSAGE(1) = 0x40206b00)` и дергает линии через
  `/dev/lytradiopower`: перед передачей `0x56`/`0x50` (GPIO35=0, GPIO144=0),
  после — `0x57`/`0x51` (GPIO35=1, GPIO144=1). `readSpiSrdy()` читает 4 байта
  статуса GPIO73 (чтение узла переводит GPIO в input).
- `zigbeedemo/a` (reset-обёртки): `c()` переводит GPIO37=0, затем GPIO36=0;
  `b()` — GPIO36=1, затем GPIO37=1; `d()` шлёт SPI-команду `0x20`.
  `zigbeedemo/m$a` при старте: GPIO37=0, GPIO36=0, пауза ~500 мс, сброс
  ожидания SPI, GPIO36=1, GPIO37=1, пауза 10 мс, проверка ready, пауза
  200 мс, инициализирующие SPI-команды и опрос координатора/GET DEV INFO.
- `Lit/takeoff/lytcentral/b/a` управляет **GPIO146** через
  `/dev/lyt_gpioctl` (в логах приложения — CC2538 backdoor/ROM pin):
  normal reset `Z=false` — `a.c()` (GPIO37=0, GPIO36=0), затем GPIO146=0;
  backdoor `Z=true` — `a.c()`, пауза 200 мс, GPIO146=1, `a.b()`
  (GPIO36=1, затем GPIO37=1), пауза 200 мс, GPIO146 mode 1. Методы
  `a/b.e()` и `c/a/b/b.f()` определяют полярность backdoor динамически:
  выставляют GPIO146=1, сбрасывают/отпускают и проверяют SPI-команду `0x20`;
  при успехе сохраняют полярность, иначе инвертируют.
- В `LytCentral` есть путь прошивки
  `firmware/CC2538NF23ZNP_HA1.2.1_20161217_01_TI_PATCH.bin`; SPI-загрузчик
  использует команды `0x20`, `0x21`, `0x23`, `0x26`, `0x27`, `0x2a` и проверяет
  CRC/валидность flash. Это сильное подтверждение **CC2538 ZNP**, но физическая
  привязка выводов к плате остаётся **кандидатом** до проверки на живом модуле.
- Сторонний проект Qwarts (404 Beta.4) независимо подтверждает: на плате распаян
  **CC2538**, связанный с SoC по SPI; в своей Android-прошивке он заменил
  вендорскую прошивку на Z-Stack 3.0.2 ZNP и отдаёт её через прозрачный мост
  `zbridge_tcp2` (SPI↔TCP, порт 9999). В `system.img` Qwarts есть `znp.bin`,
  `bsl_read`, `flash2538`, `fw_check.sh`; подробности и хеши — в
  `docs/qwarts.md`. Это подтверждает выбор SPI/CC2538, но ещё не проверено на
  нашем Linux-хабе.
- Разбор бинарников Qwarts (`zbridge_tcp2`, `bsl_read`, `flash2538`, аннотации
  в `work/asm/`) даёт готовые последовательности того же транспорта (внешний
  источник, живая проверка нужна):
  - SPI `/dev/spidev0.1`, **mode 3**, 8 бит; частоты: мост 500 кГц, флешер
    2 МГц, BSL-чтение 4 МГц; перед/после транзакции — `/dev/lytradiopower`
    `0x56`/`0x50` (GPIO35=0, GPIO144=0) и `0x51`/`0x57` (GPIO144=1,
    GPIO35=1); SRDY читается из `/dev/lyt_spi_status` (GPIO73);
  - сброс/вход в BSL: GPIO146 (через `/dev/lyt_gpioctl`) mode 0, dir 1,
    значение 0/1 с паузами, затем `ioctl` `0x60` (GPIO37=0), `0x30`
    (GPIO36=0), `0x31` (GPIO36=1), `0x61` (GPIO37=1); `ioctl(fd, 2, &zero)`
    в этой последовательности — no-op `FIGETBSZ` (см. 2.1);
  - BSL-пакет TI: `[len][checksum][cmd][data...]`, `len = 2 + len(payload)`,
    `checksum = sum(payload) & 0xff`; MEMORY READ —
    `[0x08][sum][0x2a][addr_be4][0x04]`, CRC32 — cmd `0x27` с адресом
    `0x00200000` и длиной, ERASE — `[0x26][0x00200000][0x0003F800]`
    (127 страниц по 2 КБ), DOWNLOAD — cmd `0x21` + чанки cmd `0x24` до
    128 байт;
  - мост по TCP `9999` использует raw-запись `[L][cmd_lo][cmd_hi][payload]`
    (длина L — payload, всего L+3), TCP-кадр
    `[FE][L][cmd_lo][cmd_hi][payload][checksum]`, `checksum = L ^ cmd_lo ^
    cmd_hi ^ payload...`; входящая checksum не проверяется.
  - Подробности, тайминги и оговорки — в `docs/qwarts.md`.

**CC1110 / 868 МГц — bit-bang GPIO + `/dev/ttyMT2`:**

- `com.takeoff.MazeDomotics.a` (singleton): `open()` вызывает
  `MazeDomotics.AlytJni.setGPIO` (открывает `/dev/lytradiopower` и делает
  `ioctl(fd, cmd, ...)`): `0x25`/37 → GPIO90=1, `0x27`/39 → GPIO89=1,
  `0x23`/35 → GPIO88=1, `0x21`/33 → GPIO91=1, затем открывает `/dev/ttyMT2`;
  `close()` — `0x20`/32 → GPIO91=0 и `0x22`/34 → GPIO88=0. Операции
  чтения/записи flash CC1110 bit-bang-ят GPIO89/90/88 через тот же интерфейс.
  Классы `com.takeoff.lyt.z.a.a.a.*` — прошивальщик CC1110 с командами
  bit-bang flash. Это код-уровневая привязка **CC1110 к `/dev/ttyMT2`**, но она
  конфликтует с комментарием стока «Connectivity BT/FM/GPS» и default `-d`
  у `6620_launcher`; на живом хабе `6620_launcher` держит только `/dev/stpwmt`
  (fd `ttyMT2` не наблюдался), однако перед открытием `/dev/ttyMT2` для CC1110
  нужна проверка/координация с WMT. Сторонний Qwarts, напротив, утверждает, что
  CC1110 физически распаян и связан с процессором **по SPI** (канал прошивки),
  а не по UART; это расхождение пока не разрешено и требует проверки по
  бинарникам Qwarts/плате (см. `docs/qwarts.md`).

**Статусные узлы и ИК:**

- `/dev/lyt_cc_icp_data` (`GPIO89`), `/dev/lyt_cc_irq` (`GPIO59`),
  `/dev/lyt_zb_prog_data` (`GPIO127`) в `LytCentral` DEX и вендорских
  `.so`/бинарниках **потребителей не имеют**; `/dev/lyt_spi_status` (`GPIO73`)
  используется только SPI-слоем `zigbeedemo.AlytJni`. Чтение любого из этих
  узлов переводит соответствующий GPIO в input (см. раздел 4).
- ИК-передатчик (`/dev/ircontrol`) — отдельный bit-bang по GPIO117/116
  (старт GPIO119/118, см. раздел 6), не UART.
- Старый `zbridge_tcp2` из пользовательских доработок 2026 года (в нашем дампе)
  синтезирует ответы ZNP сам и **не является доказательством** реального
  протокола или UART. В сторонней прошивке Qwarts 404 Beta.4 `zbridge_tcp2`
  уже другой — прозрачный SPI↔TCP мост реального CC2538 (см. `docs/qwarts.md`).

## 2. GPIO: `/dev/lytradiopower` и `mtgpio`

### 2.1. `/dev/lytradiopower` (misc 242:0)

Драйвер `GPIO_LYT_unlocked_ioctl` (`0xc05c49cc`) принимает команды в диапазоне
`0x10..0x95`, вычитает `0x10` и использует таблицу переходов. Каждый штатный
обработчик выставляет `mt_set_gpio_mode(pin, 0)`, `mt_set_gpio_dir(pin, 1)` и
`mt_set_gpio_out(pin, value)`, после чего возвращает `1`. Для необработанных
команд в диапазоне `0x10..0x95` и для команд вне таблицы (default-ветка
`0xc05c4c5c`) также возвращается `1`; третий аргумент `ioctl` драйвер не
читает и в userspace не копирует.

**`ioctl(fd, 2, ...)` — это не команда драйвера.** Живой вызов
`ioctl(fd, 2, NULL)` вернул `-EFAULT (-14)`, а `ioctl(fd, 2, &zero)` — `0`, но
это обрабатывает VFS: `do_vfs_ioctl` (`0xc01779e4`) особо перехватывает
`cmd == 2` как Linux `FIGETBSZ` (`_IO(0x00,2)`) и копирует inode blocksize
через `__put_user_4`; до `unlocked_ioctl` драйвера вызов не доходит. Поэтому
`open("/dev/lytradiopower")` + `ioctl(fd, 2, &zero)` в стоковом `/sbin/power_on`,
а также в Qwarts `bsl_read`/`flash2538`/`zbridge_tcp2`, для GPIO/питания/сброса
является **no-op**. Живая проверка неизвестной команды
`ioctl(fd, 0xdeadbeef, 0)` и `ioctl(fd, 9, 0)` вернула `1` без обращения к
аргументу.

| Команда(ы) | GPIO | Значение | Примечание |
|---|---:|---:|---|
| `0x10` / `0x11` | 93 | 0 / 1 | |
| `0x12` / `0x13` | 92 | 0 / 1 | `0x13` вызывает `bdPoweron()` в `libserial-data-transmission-alyt.so` |
| `0x14` / `0x15` | 147 | 1 / 0 | |
| `0x16` / `0x17` | 145 | 1 / 0 | |
| `0x18` / `0x19` | 146 | 1 / 0 | |
| `0x1a` / `0x1b` | 144 | 1 / 0 | `0x50` = 0, `0x51` = 1 (алиасы) |
| `0x20` / `0x21` | 91 | 0 / 1 | `0x20`/`0x21` также пишут 0/1 в глобальную переменную `0xc0ebee70` |
| `0x22` / `0x23` | 88 | 0 / 1 | |
| `0x24` / `0x25` | 90 | 0 / 1 | |
| `0x26` / `0x27` | 89 | 0 / 1 | |
| `0x30` / `0x31` | 36 | 0 / 1 | |
| `0x40` / `0x41` | 69 | 0 / 1 | |
| `0x52` / `0x53` | 126 | 0 / 1 | |
| `0x54` / `0x55` | 127 | 0 / 1 | |
| `0x56` / `0x57` | 35 | 0 / 1 | |
| `0x60` / `0x61` | 37 | 0 / 1 | |
| `0x80` / `0x81` | 62 | 1 / 0 | |
| `0x90` / `0x91` | 31 | 1 / 0 | |
| `0x92` / `0x93` | 32 | 1 / 0 | |
| `0x94` / `0x95` | 34 | 1 / 0 | |

Живая проверка: `ioctl(0x12)` устанавливает GPIO92=0, `ioctl(0x13)` — GPIO92=1,
оба возвращают `1`.

### 2.2. Инициализация `lyt_gpio_switch_init` (`0xc0c51a70`)

При загрузке ядро переводит перечисленные GPIO в mode 0 / output и выставляет
значения по умолчанию:

| GPIO | Init default | GPIO | Init default |
|---:|---:|---:|---:|
| 31 | 0 | 90 | 1 |
| 32 | 1 | 91 | 1 |
| 34 | 0 | 92 | 1 |
| 35 | 1 | 93 | 1 |
| 37 | 1 | 126 | 1 |
| 62 | 1 | 127 | 1 |
| 69 | 1 | 144 | 1 |
| 88 | 1 | 145 | 1 |
| 89 | 1 | 146 | 1 |
| 94 | 1 (только boot mode 0 или 3) | 147 | 1 |

На обычной загрузке (`get_boot_mode()` не 0 и не 3) ветка для GPIO94 пропускается;
на живом хабе его выходной latch всё равно прочитался как `1` — значит, он был
выставлен раньше загрузчиком/инициализацией ядра. Значения `31/32/34` после запуска
Linux переопределяются userspace: `S00hub` (как и штатный `eth0_setup`) пишет в
`/sys/devices/virtual/misc/mtgpio/pin` конфигурацию PHY Ethernet — на живом хабе
latches стали `31=1, 32=0, 34=1`.

### 2.3. `/sys/devices/virtual/misc/mtgpio/pin`

Стандартный MTK-интерфейс присутствует (misc 10:50); `/sys/class/gpio` в этом
ядре отсутствует. Формат строки — `pin: MODE PULL_SEL DIN DOUT PULL_EN DIR IES SMT`.
Использование для LAN GPIO 31/32/34 подтверждено стоковым `eth0_setup` и живым
`S00hub`.

## 3. `/dev/lyt_gpioctl` (misc 10:38)

Используется вендорской `liblyt_gpio_control.so`. ABI восстановлен из
`gpio_switch_misc_unlocked_ioctl` (`0xc05d5f24`), аргументы — указатель на структуру
из двух `int` (`{pin, val}`) либо на один `int` для чтения:

| Request | Направление | Назначение |
|---|---|---|
| `0x40046701` | userspace → kernel | `{pin, val}`: настроить mode+dir |
| `0x40046702` | userspace → kernel | `{pin, val}`: установить output |
| `0xc0046703` | kernel → userspace | прочитать input |
| `0xc0046704` | kernel → userspace | прочитать dir |
| `0xc0046705` | kernel → userspace | прочитать output latch |
| `0x40046706` | userspace → kernel | `{pin, val}`: установить mode |

Живые проверки:

- `0x40046701` с `NULL` вернул `-22` (`EINVAL`);
- неизвестный request `0xdeadbeef` вернул `-25` (`ENOTTY`);
- чтение `pin=31` через `0xc0046703/0xc0046704/0xc0046705` прошло успешно
  (`ret=0`, прочитанное значение `1`).

На момент чтения состояние GPIO было таким:

- output-направление: `31, 32, 34, 35, 37, 62, 69, 88, 90, 91, 92, 93, 94, 126,
  144, 145, 146, 147`;
- input-направление: `59, 73, 89, 127`;
- входные значения: `31=1, 32=0, 34=1, 35=1, 37=1, 59=1, 62=1, 69=1, 73=0,
  88=1, 89=1, 90=1, 91=1, 92=1, 93=1, 94=1, 126=1, 127=0, 144=1, 145=0,
  146=0, 147=0`;
- latch: в основном `1`, кроме `32=0` и `59=0`.

## 4. Статусные узлы (`lyt_*_status`)

| Узел | Major:minor | GPIO | Live-значение | Read-функция |
|---|---|---:|---|---|
| `/dev/lyt_spi_status` | 10:42 | 73 | `00` | `0xc05c54b0` |
| `/dev/lyt_cc_irq` | 10:41 | 59 | `01` | `0xc05c57a8` |
| `/dev/lyt_cc_icp_data` | 10:40 | 89 | `01` | `0xc05c5a80` |
| `/dev/lyt_zb_prog_data` | 10:39 | 127 | `00` | `0xc05c5d74` |

Каждый read-обработчик переводит свой GPIO в mode 0 / input, отключает pull,
читает `mt_get_gpio_in`, копирует до 4 байт в userspace и возвращает длину (при
ошибке копирования — `-13`). Открытие/чтение этих узлов **меняет направление**
соответствующих GPIO, это нужно учитывать при работе с радио.

## 5. Кнопки, LED, SPI, I2C, input, framebuffer

### 5.1. `/dev/lyt_buttons` (misc 10:37)

- Прерывание: EINT44; init: GPIO 123/122/121 — input, mode 0, pull off;
  GPIO125 — output 0; GPIO124 — mode 4, input, pull.
- Poll читает GPIO123/122/121 в 3-битное состояние кнопок; EINT-обработчик
  сохраняет это состояние.
- IOCTL: `0xa0` → GPIO125=0, `0xa1` → GPIO125=1, неизвестный запрос → `-515`.
- Read через waitqueue возвращает 4 байта.

### 5.2. `/dev/et6034a` (misc 10:33)

- I2C-адрес `0x23` на шине I2C1; драйвер LED/подсветки.
- Запись отправляет 2 байта по I2C; probe инициализирует LED-контроллер и GPIO114
  как output. Есть отладочный интерфейс `ET6034A Debug`.
- Упоминается в вендорских JNI-библиотеках (`openLytRgbLed`).

### 5.3. SPI

- `spi0.1` / `1100a000.SPI1`, IRQ 150, драйвер `spidev` → `/dev/spidev0.1`
  (major 155, minor 0).
- Вендорские `libalytjni*.so` содержат `openSpi`, `openSpiSrdy`,
  `spiWriteRead` и ссылаются на `/dev/spidev0.1` и `/dev/lyt_spi_status`.
  В `LytCentral` этот SPI-слой использует `zigbeedemo/AlytJni`, а рядом есть
  загрузчик прошивки `CC2538NF23ZNP_HA1.2.1_20161217_01_TI_PATCH.bin`; это
  указывает на Zigbee-координатор **CC2538 ZNP** на SPI (см. 1.2). Qwarts
  подтверждает наличие CC2538 на SPI и использует его с Z-Stack 3.0.2 ZNP
  через `zbridge_tcp2`. На нашем Linux-хабе живой обмен подтверждён
  (`work/tools/zigprobe.c`): после reset через GPIO146/36/37 на запрос
  `04 25 05 00 00 00 00` получен ответ `01 65 05 00` (ZDO_ACTIVE_EP_RSP) со
  сменой SRDY; нативный мост `tools/zbridge.c` отдаёт его по TCP :9999
  (`S50zigbee`), см. `docs/qwarts.md` и `docs/stock-system.md`. Детали
  прошивки/TC-команды Qwarts на нашей версии несовместимы (см. `docs/qwarts.md`).

### 5.4. I2C

| Шина | Устройства, видимые в sysfs |
|---|---|
| `i2c-0` | `ft5206`, `mt6306`, `tps6128x` |
| `i2c-1` | `BMA250`, `et6034a` (0x23), `mt6605`, `orap29044`, dummy eeprom/cam, `AD5820AF`, `kd_camera_hw_bus2` |
| `i2c-2` | `mt6311` (контроллер `10059c00.SCP_I2C2`) |
| `i2c-3` | `DW9714AF`, `BU64745GWZAF`, `kd_camera_hw` |

Узлы `/dev/i2c-0..3` имеют major 89.

### 5.5. Input и framebuffer

- Input-устройства: `mtk-kpd`, `hwmdata`, `ACCDET`, `m_alsps_input` (датчик
  освещённости/приближения), `mtk-tpd` и `mtk-tpd-kpd` (тачскрин).
  Соответствие конкретных имён файлам `/dev/input/eventN` на живом хабе ещё не
  зафиксировано.
- `/dev/fb0` (major 29, minor 0): live-параметры — **320×1440, 32 bpp**
  (в плане фигурирует 480×320; из-за `ro.sf.hwrotation=90` и особенностей MTK FB
  нужно отдельно проверить ориентацию и активную область в T4.1).
- `fb1..fb3` присутствуют (29:1..3), права в стоковом Android ограничены.

### 5.6. IR-передатчик `/dev/ircontrol` (misc 10:43)

- Декодирован драйвер `DC6008` в области `0xc05c3600..0xc05c4900`:
  bit-bang управление через GPIO117/116, старт — через GPIO119/118.
- IOCTL: `0` — start/write `0x57`; `1` — quick_start/write `0x58` с wake;
  `2` — quick_start/write `0x59`.
- Read использует `0x56 + len`; CRC-полином `0x8c` и XOR
  (`xCal_crc`/`getDataCRC` в районе `0xc05c40bc`).
- Sysfs `remocon_store` принимает hex-строку и отправляет её; в стоковом init
  также фигурирует `/sys/class/sec/sec_ir/ir_send`.

## 6. Радиомодули: что доказано кодом, а что ещё нужно проверить

| Наблюдение | Подтверждено кодом/живым хабе | Что пока гипотеза / не проверено |
|---|---|---|
| `/dev/ttyMT1` | Z-Wave `com.takeoff.b.a.a` для HUB_4G (ветка SDK>=16) вызывает `AlytJni.openSerial("/dev/ttyMT1")`; `libalytjni_4G.so` ставит 115200 8N1; default `Lit/a/a/a` = HUB_4G. Живые пробы 115200/9600 — 0 байт ответа, `rx=0` | Qwarts утверждает, что Z-Wave на MCLH-01 не распаян; это согласуется с молчанием UART1, но требует визуальной проверки платы |
| `/dev/ttyMT0` | Linux console; Z-Wave HUB_3G ветка `com.takeoff.b.a.a` использует его же через `libserial-data-transmission-alyt.so` (115200 8N1, GPIO92=1) | Кто реально висит на порту и можно ли освободить его от консоли |
| `/dev/ttyMT2` | `com.takeoff.MazeDomotics.a` (CC1110/868 helper) открывает `/dev/ttyMT2` и bit-bang-ит GPIO90/89/88/91; `6620_launcher` имеет default `-d /dev/ttyMT2`, но живой процесс держит только `/dev/stpwmt` | Конфликт с WMT/BT/FM/GPS при открытии `ttyMT2`; Qwarts утверждает, что CC1110 подключён по SPI, — расхождение не разрешено |
| `/dev/ttyMT3` | Физический UART, IRQ 126, `9600 8N1` на простое; живые пробы 115200/9600 без ответа | Потребитель в вендорском коде не найден |
| `/dev/spidev0.1`, `/dev/lyt_spi_status` (GPIO73) | `zigbeedemo/AlytJni`: `openSpi`/`openSpiSrdy`/`spiWriteRead` (`SPI_IOC_MESSAGE 0x40206b00`), рукопожатие через `/dev/lytradiopower` (`0x50/0x51` → GPIO144, `0x56/0x57` → GPIO35); прошивка `CC2538NF23ZNP_*` и backdoor GPIO146. Qwarts подтверждает CC2538 на SPI и использует Z-Stack 3.0.2 ZNP через `zbridge_tcp2`. **Живая проверка**: после reset GPIO146/36/37 получен ZNP-ответ `01 65 05 00` на `04 25 05 00 00 00 00`, SRDY 0→1→0; нативный мост `tools/zbridge.c` работает по TCP :9999 | Реальная прошивка CC2538 на чипе (вендорская `CC2538NF23ZNP_HA1.2.1`?) точно не считана; TC-команда Qwarts (`01 2f 09 00`) несовместима и залипает SRDY=1 до reset; `SYS_PING` даёт отложенный ответ в следующем запросе |
| `/dev/lyt_cc_icp_data` (GPIO89), `/dev/lyt_cc_irq` (GPIO59), `/dev/lyt_zb_prog_data` (GPIO127) | Драйверные read-обработчики (меняют GPIO на input); имена согласуются с CC1110/Zigbee | Потребителей в `LytCentral` DEX и вендорских `.so`/бинах не найдено; назначение узлов не доказано |
| `/dev/lytradiopower`, `bdPoweron` → GPIO92=1 | Драйвер, таблица команд, вызов из `libserial-data-transmission-alyt.so` (`ioctl 0x13`) | К какому модулю относится GPIO92 и полярность enable/reset |
| Config `lyt_gpio_switch_init` | Значения mode/out по GPIO | Назначение большинства GPIO (питание/сброс/линии прерываний) |

Практические следующие шаги для T1.2/T3:

1. **Не трогать `ttyMT0`** (консоль) и не открывать `ttyMT2` без необходимости:
   живые пробы `/dev/ttyMT1` на 115200/9600 уже не дали ответа, а Qwarts
   утверждает, что Z-Wave на плате не распаян; до визуальной проверки платы
   считать Z-Wave отсутствующим и не тратить на него время.
2. Основной путь радио — Zigbee CC2538 на SPI: SPI/GPIO-транспорт и reset
   проверены на живом Linux, нативный мост `tools/zbridge.c` и init-скрипт
   `S50zigbee` готовы (TCP :9999, формат Qwarts). Следующее — подключить
   ZNP-клиент (zigpy/bellows и т.п.), отфильтровать возможные паразитные кадры
   `extract_frames`, проверить сопряжение датчика. Прошивка Qwarts `znp.bin`
   через BSL не выполнялась: наше живое железо на вендорской прошивке, а
   TC-команда/`znp.bin` Qwarts с ней несовместимы без отдельного решения.
3. При необходимости отдельно проверить CC1110 только после разрешения
   расхождения «UART `/dev/ttyMT2` по вендорскому коду» vs «SPI по Qwarts» —
   без одновременного использования WMT/BT/FM/GPS.
4. Снять физическую распиновку/прозвонить плату, чтобы подтвердить отсутствие
   Z-Wave, наличие CC2538/CC1110 и модели чипов.
5. Отдельно разобраться с IRQ 136–138 (`mtk-uart` без счётчиков) и с
   отложенными ответами `SYS_PING`/межзапросным MISO.
6. Для старого синтетического `zbridge_tcp2` из нашего дампа 2026 года не
   опираться на его ответы как на доказательство протокола; при этом в
   сторонней прошивке Qwarts 404 Beta.4 новый `zbridge_tcp2` уже прозрачный и
   работает с реальным CC2538 (см. `docs/qwarts.md`).

## 7. Итог

- Подтверждены состав устройств Linux, UART-адреса/IRQ/termios, GPIO-интерфейсы
  (`lytradiopower`, `lyt_gpioctl`, `mtgpio`), статусные узлы, кнопки, LED, ИК,
  SPI/I2C/input/fb.
- По вендорскому коду 2019 года доказаны: Z-Wave-тракт `com.takeoff.b.*`
  (default HUB_4G; кандидат `b` не открывается на Linux, fallback `c` →
  `/dev/ttyMT1` 115200 8N1 для HUB_4G / `/dev/ttyMT0` для HUB_3G), termios и
  формат кадров; Zigbee-слой `zigbeedemo` — SPI `/dev/spidev0.1` + GPIO
  (CC2538 ZNP, backdoor GPIO146), CC1110-helper — `/dev/ttyMT2` + bit-bang.
- Живые пробы UART1/UART3 на 115200 и 9600 не дали ответа (`rx=0`), что
  согласуется со сторонним утверждением Qwarts об отсутствии Z-Wave-модуля на
  MCLH-01. Qwarts также подтверждает CC2538 на SPI (Z-Stack 3.0.2 ZNP) и
  сообщает, что CC1110 распаян по SPI, что расходится с вендорским UART-кодом.
- **Живой SPI-обмен с CC2538 подтверждён**: reset через GPIO146/36/37,
  handshake GPIO35/144 и запрос `04 25 05 00 00 00 00` дают валидный
  ZNP-ответ `01 65 05 00`; роли GPIO и SRDY подтверждены. Нативный мост
  `tools/zbridge.c` (`S50zigbee`) отдаёт ZNP по TCP :9999. Прошивка CC2538,
  сопряжение Zigbee-устройства, CC1110 и физическая модель чипов остаются
  открытыми; WPA2-подключение требует тестовых учётных данных. Подробности
  Qwarts и живой проверки — в `docs/qwarts.md`.
- Этот документ дополняет `docs/stock-system.md` (состав стоковой системы) и
  используется при выполнении T2/T3/T4.
