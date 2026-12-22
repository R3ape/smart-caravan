# Display ESP, device documentation — Waveshare ESP32-S3-Touch-LCD-7B

[Deutsch](GERAET.md) · **English**

Operating and display unit of the [Smart Caravan system](../../docs/HANDBUCH.en.md). This device shows the
measurements, is operated by touch, runs the own access point with a web interface and
writes the measurement log to the microSD card.

> **Important about the division of labour:** this device **measures nothing itself**. All sensor values
> arrive over Bluetooth from the [sensor ESP](../../sensor-esp/README.en.md). The display's only
> measurement source is the Shelly shore-power meter, which it polls over HTTP.
>
> In particular **JBD BMS, Victron BLE and VE.Direct do NOT run through this device** but
> exclusively through the sensor ESP.

---

## Contents

- [Hardware](#hardware)
- [Pin assignment](#pin-assignment)
- [Build environments](#build-environments)
- [Framework and libraries](#framework-and-libraries)
- [Memory and partitions](#memory-and-partitions)
- [Graphics output and LVGL](#graphics-output-and-lvgl)
- [Boot screen](#boot-screen)
- [Wi-Fi and access point](#wi-fi-and-access-point)
- [Web interface and HTTP API](#web-interface-and-http-api)
- [BLE connection to the sensor ESP](#ble-connection-to-the-sensor-esp)
- [Shelly integration](#shelly-integration)
- [Storing settings](#storing-settings)
- [Data logging](#data-logging)
- [Diagnostics](#diagnostics)
- [Security mechanisms](#security-mechanisms)
- [Flashing](#flashing)
- [Known limitations and open points](#known-limitations-and-open-points)

---

## Hardware

| | |
|---|---|
| Board | **Waveshare ESP32-S3-Touch-LCD-7B** |
| Module | ESP32-S3 (QFN56), revision 0.2 |
| Display | 7 inch, **1024 × 600** pixels, RGB parallel interface |
| Touch | **GT911**, capacitive, over I²C, address `0x5D` |
| I/O expander | **CH32V003-based**, I²C address `0x24`, with a register protocol |
| Flash | 16 MB, mode **DIO** |
| PSRAM | 8 MB, mode **OPI** (octal) |
| Memory card | microSD over FSPI |

> **About the I/O expander:** the 7B does **not** use the CH422G of the older 7-inch model but
> a CH32V003 with a register protocol of its own. Example code for the old board does not fit
> here.

*PSRAM = additional working memory outside the chip. It is slower than the internal
memory but large enough for the display's two full-frame buffers.*

## Pin assignment

### RGB display

| Signal | GPIO |
|---|---|
| HSYNC | 46 |
| VSYNC | 3 |
| DE | 5 |
| PCLK | 7 |
| DISP | not assigned (−1) |

**Data lines** (16 bit, in this order):
`14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40`

**Timing** (taken from the Waveshare reference example):

| Parameter | Value |
|---|---|
| Pixel clock | 30 MHz |
| HSYNC pulse / back / front | 162 / 152 / 48 |
| VSYNC pulse / back / front | 45 / 13 / 3 |
| Refresh rate | about 32.7 Hz |

> Change the timing values only with the display in view: a wrong pixel clock shows up as a
> torn picture.

### I²C, touch and memory card

| Signal | GPIO | Note |
|---|---|---|
| I²C SDA | 8 | shared by touch and I/O expander |
| I²C SCL | 9 | |
| Touch interrupt | 4 | |
| SD MOSI | 11 | FSPI |
| SD SCK | 12 | |
| SD MISO | 13 | |
| SD CS | **no GPIO** | sits on the I/O expander, see below |
| SD clock | — | 20 MHz |

The SD library is handed GPIO 15 as a **dummy**, because it insists on a CS pin.
This pin is not wired; the actual selection of the card is done by
`BoardDisplay::setSdSelected()` through the I/O expander.

### Pins on the I/O expander (`0x24`)

| Number | Function |
|---|---|
| 1 | touch reset |
| 2 | backlight on/off |
| 3 | display reset |
| 4 | chip select of the memory card |
| 5 | USB switch-over |

| Register | Meaning |
|---|---|
| `0x02` | mode per pin (input/output) |
| `0x03` | output level |
| `0x04` | input level |
| `0x05` | PWM: brightness control |
| `0x06` | analog input |

> **The PWM is inverted:** a high value means darker. The firmware converts this and
> limits it at 247 so that the backlight never goes out completely.

## Build environments

There are **two** environments in `platformio.ini`:

| Environment | Definition | Use |
|---|---|---|
| `waveshare_7` | complete configuration | default (`default_envs`) |
| **`waveshare_7_knaus`** | `extends = env:waveshare_7`, **no deviations** | **Knaus display** |

Both produce the same firmware. `waveshare_7_knaus` exists as an alias so that
existing calls with this name keep working; the earlier stand-alone
UI is outside the build, in the archive.

```bash
pio run -e waveshare_7_knaus              # build
pio run -e waveshare_7_knaus -t upload    # flash
pio run -e waveshare_7_knaus -t uploadfs  # boot image into the LittleFS partition
```

### Own package tree

The display builds with **`core_dir = .pio-core`**, a PlatformIO package tree of its own in the
project folder. Two reasons:

1. The global package tree is no longer modified. Display and sensor use
   different Arduino major versions and used to overwrite each other's core.
2. The display needs an ESP-IDF of its own, built from source.

The **first** build downloads the packages again and builds the IDF completely; that takes a few
minutes and occupies about 6 to 9 GB.

### Adapted IDF configuration

| Option | Reason |
|---|---|
| `CONFIG_ESP32S3_DATA_CACHE_LINE_64B=y` | stable RGB output |
| `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y` | program code from PSRAM |
| `CONFIG_SPIRAM_RODATA=y` | constant data from PSRAM |
| `CONFIG_LCD_RGB_RESTART_IN_VSYNC=n` | fixes offset image remnants, see below |

> **About the last option:** the precompiled Arduino IDF sets it to `y`; the manufacturer's
> default is `n`. With `y` the picture output could shift by one buffer height at start and
> leave pale text remnants. The fix is stored in `platformio.ini`.

> **Stumbling block when changing `custom_sdkconfig`:** whether the IDF is rebuilt at all is
> decided solely by a checksum in the header of the generated `sdkconfig.defaults`. And
> `sdkconfig.<environment>` is generated only if it does **not exist yet**. If a new
> option does not take effect, delete **both** generated files and rebuild.

## Framework and libraries

| | Version |
|---|---|
| Platform | pioarduino `55.03.311` |
| Arduino core | 3.3.11 |
| ESP-IDF | 5.5.x |
| Board ID in PlatformIO | `esp32-s3-devkitc-1` |
| Memory type | `dio_opi` (flash DIO, PSRAM OPI) |

> **About the flash mode:** the 7B's flash chip starts **only with DIO**. With `qio_opi`
> the ROM loader hangs after the first segment. Verified on the Waveshare factory image.

| Library | Version | Purpose |
|---|---|---|
| `lvgl/lvgl` | **9.5.0** | graphical interface |
| `bblanchon/ArduinoJson` | 6.21.6 | JSON for the HTTP API |
| `h2zero/NimBLE-Arduino` | **2.5.1** | Bluetooth Low Energy |
| Wire, SPI, SD, FS, LittleFS | core | I²C, memory card, file systems |
| WiFi, WebServer, DNSServer, HTTPClient | core | network and web interface |

> The sensor ESP uses **NimBLE 1.4.3**, a different major version with a deviating API.
> When working on the BLE layer, always check which device the code is for.

## Memory and partitions

`partitions16.csv` for 16 MB flash:

| Name | Type | Size | Use |
|---|---|---|---|
| `nvs` | data | 20 KB | settings |
| `otadata` | data | 8 KB | choice of the active app slot |
| `app0` / `app1` | application | **3 MB each** | current and new firmware |
| `littlefs` | data | **9.9 MB** | boot image and temporary update package |
| `coredump` | data | 64 KB | crash image |

Current firmware: about 2.3 MB per app slot, roughly 64 KB internal RAM.

> `littlefs` keeps its previous offset and size on the change-over;
> the boot image is kept. The partition table has to be flashed once over USB.

LVGL's working memory is **512 KB in PSRAM**, not in internal memory; otherwise only a few
kilobytes would remain for Wi-Fi, Bluetooth and the memory card.

## Graphics output and LVGL

| | |
|---|---|
| LVGL | 9.5.0 |
| Colour depth | RGB565 (16 bit) |
| Draw mode | `LV_DISPLAY_RENDER_MODE_DIRECT` |
| Frame buffer | **two** full-frame buffers in PSRAM, used without copying |
| Bounce buffer | 5 lines, twice in internal memory |
| Fonts | Montserrat 16/18/20/24, each with a umlaut substitute font |

*A bounce buffer is a small intermediate buffer in fast internal RAM. The
picture output reads from it instead of directly from the slower PSRAM.* Without it the picture tears
at 30 MHz; it is not optional.

LVGL's v8 compatibility names are **switched off** with `LV_DISABLE_API_MAPPING=1`.
Example code from the web for LVGL 8 cannot be taken over unchanged here: it is
`lv_obj_delete` instead of `lv_obj_del`, `lv_obj_remove_flag` instead of `lv_obj_clear_flag`.

## Boot screen

At start the logo appears with a status line while Bluetooth, Wi-Fi and the
memory card come up. It stays for **at least 5 seconds** and disappears after
10 seconds at the latest; the boot itself needs only about 3 seconds to get there,
so the picture deliberately waits a little.

The image is stored as **raw RGB565** under `/bootlogo.rgb565` in the LittleFS partition; there
would be no room for 1.2 MB in program memory. It is generated from `assets/bootlogo-source.png`:

```bash
python3 tools/make_bootlogo.py          # creates data/bootlogo.rgb565
pio run -e waveshare_7_knaus -t uploadfs
```

If the file is missing, the device starts normally and shows only the lettering.

> **Pitfall:** `LittleFS.begin()` looks for the partition by its **label** and assumes
> `spiffs` if none is given; ours is called `littlefs`. Without the explicit name the
> picture is not found although it is there.

## Wi-Fi and access point

| | |
|---|---|
| Mode | `WIFI_AP_STA`: own access point always, connection to a foreign Wi-Fi optional |
| Access point address | `192.168.4.1/24` |
| Default name | `CaravanCockpit` |
| Password | generated per device on first start (10 characters, `esp_random()`), in NVS key `apPass`; visible in the wizard and the AP dialog; a value from `Secrets.h` or a password set by the user takes precedence |
| Captive portal | DNS runs only while a client is attached to the own AP |
| Modem sleep | **must stay active**, otherwise the coexistence of Wi-Fi and BLE breaks down |

> **The access point also starts without an external Wi-Fi and without a configuration password.**
> As long as no configuration password is set on the display, the web settings stay
> locked; the level and taking over the time from the phone keep working.
>
> **Exception:** if the display does not come up, the web configuration remains reachable as a
> rescue path through the access point's Wi-Fi password.
>
> The mode is fixed **once** at start and not switched in operation.
> The Arduino core's automatic STA reconnection is switched off. The device's own
> connection attempt pauses while an AP client is connected and during the network search; after
> two failures the external Wi-Fi stays off until restart or manual selection.
> The search shows scan errors separately from empty results.
> A stored external network can be removed under Setup → Wi-Fi → Disconnect or on the
> web configuration page; the own access point stays active.

The captive portal deliberately runs only with a connected AP client: the DNS
library used otherwise answers **every** request with `192.168.4.1` and would appear in the
home Wi-Fi as a wrongly answering DNS server.

## Web interface and HTTP API

| Path | Content | Protection |
|---|---|---|
| `/`, `/waage` | level and measurements | **open** |
| `/konfig`, `/full` | extensive configuration; without login a password page appears | password (form + session cookie) |
| `/i18n.js` | language file of the web interface: dictionary of the chosen language and translator | **open** |
| `/van-side.jpg`, `/van-rear.jpg` | vehicle graphics | open |
| Captive-portal paths | `/generate_204`, `/hotspot-detect.html`, `/ncsi.txt` … | open |

**API paths reachable without login**, deliberately kept short:
`/api/telemetry`, `/api/time`, `/api/status`, `/api/system`, `/api/network`,
`/api/sensor/status` and `/api/login` (the login itself).

**Everything else under `/api/` is protected.** The check runs as middleware **before**
routing on the pattern "everything protected except this list"; a route added later is
thus protected automatically.

Important protected routes (selection):

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/config` | read the whole configuration |
| PUT | `/api/config/ap` | change the access point |
| PUT | `/api/config/brightness` | brightness |
| PUT | `/api/config/language` | language (0 German, 1 English, 2 Dutch); the display restarts afterwards |
| POST | `/api/login` | login: JSON `{"password": …}`, sets the session cookie `sc` (`HttpOnly`, `SameSite=Strict`, 30 min) |
| PUT | `/api/config/modules` | active modules |
| PUT | `/api/config/calibration` | tank and vehicle dimensions |
| PUT | `/api/config/shelly` | set up Shelly |
| GET/POST | `/api/ble/scan`, `/api/device/scan` | BLE search |
| PUT | `/api/device/select`, `/api/device/clear` | assign BMS/Victron |
| POST | `/api/level/zero` | zero the level |
| POST | `/api/gas/tare` | tare the gas scale |
| GET | `/api/history`, `/api/history.csv` | history |
| GET | `/api/backup` | back up settings as JSON |
| POST / GET | `/api/ota/upload`, `/api/ota/status` | upload a signed package and read progress |
| PUT | `/api/wifi/connect` | connect the external Wi-Fi |

## BLE connection to the sensor ESP

The display is the **client (central)**, the sensor is the server. The shared contract is in
[`include/BleLink.h`](../include/BleLink.h); this file is identical in both projects. A
pre-build script (`tools/check_blelink.py`) checks that on every build.

| | |
|---|---|
| Own BLE name | `CaravanDisplay` |
| Target device | `CaravanSensor` |
| MTU | 185, so that the 180 bytes of telemetry fit into one notify |
| Protocol version | 11 (`CARAVAN_BLE_VERSION`) |
| Receive interval | 1 packet per second |
| Encryption | LE Secure Connections, **bonded, without a passkey** ("Just Works") |

For sensor updates the display uses the GATT characteristics `-0006-` (blocks) and `-0007-` (status). The sensor checks
the signature itself. From version 10 the display sends in windows of 12 packets without individual acknowledgement; every packet carries its
offset in the image (`[5][offset u32 LE][payload]`), afterwards it reads the state from `-0007-` and resumes at gaps
(`include/OtaTransfer.h`, host test `test_ota_transfer`).

Pairing runs **without a passkey** ("Just Works", version 11): both devices negotiate the key themselves, and there is no secret in
the source. The sensor accepts a new display only while it is not paired anywhere yet, or for five minutes after a press of its
**BOOT button**; the paired display may always connect. After three failed attempts both sides discard their bonds. If the display
was replaced, release the sensor briefly with the BOOT button.

Without a stored counterpart it **does not even search**; otherwise the display would pair
with the first device that advertises the service.

The BLE controller is started **before** Wi-Fi. The other way round the IDF's
coexistence check aborts.

Connection maintenance runs in the own task `sensor-gateway` (core 0, 12 KB stack) so that
a blocking scan does not stop the user interface. Connection drops are
counted and appear under `/api/system` as `ble_disconnects`.

## Shelly integration

The display's **only** own measurement source. A Shelly plug on the same Wi-Fi
is polled over HTTP.

| | |
|---|---|
| Polling interval | 5 s on success |
| On error | doubling up to at most 60 s |
| Detection | generation 1 and 2 are told apart automatically |
| Measured | power, voltage, energy counter |
| Calculated | cost since start, from the configured electricity price |

> **Open check point:** with generation 1 the energy counter is divided by 60, because it counts
> in watt-minutes according to the manufacturer's documentation. That is **not verified on any device**.
> Raw counter value and detected generation are in `/api/telemetry` for the cross-check.

## Storing settings

All settings live in **NVS** under the namespace `display`.

At start `deviceInitConfig()` checks a configuration version and adds missing fields
with safe defaults; existing values are **never** overwritten. An already
used installation counts as set up so that the wizard does not ambush it.

**Factory reset** (Setup → System, set apart in red, with a confirmation) erases the display's
memory. With an existing BLE connection the sensor first gets the erase command;
it then empties **all three namespaces**. If it is offline, it keeps its settings.
The measurement data on the card is kept.

## Data logging

| | |
|---|---|
| File | `/logs/current.csv` on the microSD |
| Interval | every 30 seconds |
| Format | semicolon-separated, with time and a validity field; **15 columns** |
| Columns | `uptime_ms;epoch_s;valid;inside_c;outside_c;awning_c;pitch_mm;roll_mm;water_l;water_pct;battery_v;solar_w;shore_w;humidity_pct;dewpoint_c` |
| Rotation | at 2 MB, archive file with timestamp |
| Retention | 30 days |
| Lower limit | below 32 MB free logging pauses |
| System log | `/logs/system/YYYY-MM-DD.log` |

Humidity and dew point are **at the end** of the line, not in the middle. That is not a
cosmetic flaw but a must: the history reader evaluates the line with a fixed
`sscanf` format over 13 fields. A new column in the middle would shift everything behind it;
the humidity would then show up as pitch angle in the chart. Appended, `sscanf` simply ignores it
and existing files stay evaluable.

If the humidity sensor is missing, both columns stay **empty** instead of `nan`; an empty cell is
unambiguous when evaluating.

### Pulling the card during operation

The recovery is proven on the device. If the card is pulled, the display notices the error
on the next write attempt (so after 30 seconds at the latest) and then retries
at growing intervals: 5, 10, 20, 40, 80 seconds. Every attempt reports in the
system log what it found. When the card is back, `Card ready` appears
with the actual size; that shows that the driver really was set up again.

> **Three pitfalls are hidden in this**, all uncovered on the device:
> `SD.begin()` returns `true` at once as long as a card driver is still registered;
> without a prior `SD.end()` no new attempt takes place at all. A pulled card reports
> **0 bytes total size**, which does not mean "full" but "gone". And after a failed
> retry the next one has to be scheduled explicitly, otherwise the device gives up until
> restart.

The card accesses run **in the sensor task**, not in the main loop: appending to the
CSV blocks for up to 346 ms when the file system has to allocate a new block; in the
main loop that would be a visible stutter in touch and web interface. All accesses share
one lock with a bounded wait.

## Diagnostics

`/api/system` returns, among other things:

| Field | Meaning |
|---|---|
| `heap_free`, `heap_min`, `heap_largest` | internal memory |
| `psram_free` | free PSRAM |
| `uptime_ms` | uptime |
| `sd_online`, `logging` | state of the memory card |
| `sensor_online`, `ble_disconnects` | sensor connection |
| `ble_encrypted` | *only on the development branch* |
| `lv_*` | LVGL memory |
| `task_loop_hwm`, `task_sensor_hwm` | remaining stack headroom |
| `fb.frames`, `fb.late_writes` | picture output; `late_writes` must stay 0 |

In addition the device writes a metrics line to the serial interface every 10 seconds
(115200 baud), including the longest dwell times for LVGL, UI, web
and memory card.

**Safe mode:** after **four** quick restarts in a row the device starts without Bluetooth and
without Shelly, to rule out the most frequent cause of crashes. Display, Wi-Fi and
web interface stay available. After 20 seconds of stable running the counter is
reset.

## Security mechanisms

| Mechanism | Effect |
|---|---|
| Restriction to the own AP | all web accesses from the external Wi-Fi are rejected with `403`, including display pages and telemetry |
| Fail-closed middleware | runs before routing; new routes are protected automatically |
| Password | in NVS as a **salted SHA-256**; login through a form page with a session cookie (`HttpOnly`, `SameSite=Strict`, 30 min), HTTP Basic remains valid for scripts |
| Brute-force limit | after five failed attempts a temporary block (`429`); a wrong password returns `401` |
| Web configuration locked without a password | the AP and the level stay reachable; rescue path if the display fails |
| CSRF check | writing requests check the `Origin` header |
| Signed firmware | upload only from the own AP, with web password and a one-time approval on the touch display; signature and SHA-256 are checked before writing |
| BLE bonded | telemetry and commands are encrypted |

## Flashing

```bash
cd display-esp-next
pio run -e waveshare_7 -t upload --upload-port /dev/cu.usbmodem1101
```

Flash this OTA-capable version **once over USB**. Port name on macOS
`/dev/cu.usbmodem…`, on Windows a COM port. After that upload signed `.scu` packages
through the configuration page. The display writes the inactive app slot;
it forwards sensor packages over BLE. A new display image is confirmed only after
successful start of display, access point and LittleFS; otherwise
it requests a rollback.

Before the upload tap "Allow wireless update (15 min)" under **Setup → System**. A full-screen page then shows readiness,
the remaining time and, during the update, the progress (sensor or display, bar, percent, kilobytes); "Cancel" withdraws the
approval. The approval expires after 15 minutes and is used up at once after an accepted package. A
rejected upload names the reason (not approved or expired, another update running, login failed,
upload only through the caravan Wi-Fi). The package's version number must be higher than the running one.

> **Known quirk:** after flashing the USB port occasionally disappears.
> Unplug the cable and plug it back in. Opening the serial monitor restarts the device;
> that is normal for the USB serial/JTAG interface of the ESP32-S3.

With a boot loop the device can be brought into download mode with **BOOT + RESET**.

## Known limitations and open points

| Point | State |
|---|---|
| **No HTTPS** | login in plain text, but only inside the own WPA2 network |
| **Wireless update** | display and sensor updates are proven on the device; the duration of the sensor update depends on the radio |
| **NVS unencrypted** | Wi-Fi password in plain text; flash encryption deliberately not enabled |
| **Pairing without a passkey** | "Just Works": encrypted, but an active attacker at the very first pairing would not be noticed; new displays pair only after the BOOT button on the sensor |
| **Shelly Gen1** | conversion factor rests solely on the manufacturer's documentation, no Gen1 device available to check; a Shelly Plus 1PM (Gen2) has been tried |
| **Condensation warning** | needs a BME280; with a BMP280 the humidity is missing and the warning stays silent |
| Operating system | tested on macOS only |

---

## Related documentation

- [Overall system and getting-started guide](../../docs/HANDBUCH.en.md)
- [Sensor ESP](../../sensor-esp/README.en.md)
