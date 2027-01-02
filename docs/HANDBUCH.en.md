# Smart Caravan – Manual

[Deutsch](HANDBUCH.md) · **English** · [To the quick guide](../README.en.md)

Caravan monitoring built from two ESP32 devices: a **display ESP** with a 7-inch touch screen
inside the caravan and a **sensor ESP** that collects the sensors and the third-party devices.

| | |
|---|---|
| Display ESP | Waveshare ESP32-S3-Touch-LCD-7B · **Cockpit UI 2.2.5**, landscape or portrait · [Details](../display-esp-next/README.en.md) · [Device documentation](../display-esp-next/docs/GERAET.en.md) |
| Sensor ESP | classic ESP32 (`esp32dev`) · firmware **1.20.9** · [Details](../sensor-esp/README.en.md) |
| License | MIT · [Web flasher and releases](#release-and-web-flasher) |
| Link | Bluetooth Low Energy, telemetry once per second, protocol version **11** |
| Languages | German, English, Dutch (display and web interface) |
| Flashing | once over USB, afterwards signed wireless updates over the display's Wi-Fi and BLE |

---

## Contents

- [Purpose and benefits](#purpose-and-benefits)
- [The two devices](#the-two-devices)
- [System architecture](#system-architecture)
- [Communication between sensor and display](#communication-between-sensor-and-display)
- [Supported sensors and third-party devices](#supported-sensors-and-third-party-devices)
- [Available measurements](#available-measurements)
- [Display and web interface](#display-and-web-interface)
- [Charge control](#charge-control)
- [Climate automation](#climate-automation)
- [Charging warnings and off-grid stays](#charging-warnings-and-off-grid-stays)
- [Wi-Fi, access point and BLE](#wi-fi-access-point-and-ble)
- [Project structure](#project-structure)
- [Required hardware](#required-hardware)
- [Software requirements](#software-requirements)
- [Complete guide: from zero to a running system](#complete-guide-from-zero-to-a-running-system)
- [Build it yourself (for developers and rebuilds)](#build-it-yourself-for-developers-and-rebuilds)
- [Basic configuration](#basic-configuration)
- [Data logging and diagnostics](#data-logging-and-diagnostics)
- [Troubleshooting](#troubleshooting)
- [Known limitations](#known-limitations)
- [Security and maintenance](#security-and-maintenance)
- [Notes on use](#notes-on-use)
- [Release and web flasher](#release-and-web-flasher)
- [Change history](#change-history)

---

## Purpose and benefits

In a caravan the interesting values are scattered across many devices: the battery management
in the storage compartment, the solar charger under the bench, the fresh-water tank in the floor,
the gas bottle in the drawbar box. Each of them has, at best, an app of its own.

Smart Caravan brings it all together on **one screen**:

- **One glance instead of five apps**: battery, solar, shore power, water, temperatures and the
  vehicle's tilt on a single overview page.
- **Leveling without a spirit level**: the tilt sensor converts the slope directly into
  millimetres of ramp height.
- **History instead of a snapshot**: every 30 seconds the display writes the measurements to a
  microSD card; the history page shows the daily curve.
- **Self-contained**: the system needs no cloud, no internet and no third-party account. Its own
  access point is enough.

## The two devices

The division of labour is strict: the sensor ESP **measures**, the display ESP **shows,
stores and is operated**.

| Task | Sensor ESP | Display ESP |
|---|:---:|:---:|
| Read sensors (I²C, OneWire, UART) | ✅ | — |
| JBD battery management over BLE | ✅ | — |
| Victron solar over BLE and VE.Direct | ✅ | — |
| Gas level: scale (HX711), Mopeka Pro (radio) **or** Senso4s (radio), selectable | ✅ | — |
| Plausibility check of the measurements | ✅ | — |
| Touch operation, LVGL user interface | — | ✅ |
| Wi-Fi, access point, web interface | — | ✅ |
| Shelly shore-power measurement over HTTP | — | ✅ |
| Logging to microSD | — | ✅ |
| Store settings permanently | ✅ (its own) | ✅ (leading) |
| Time over NTP | — | ✅ |

**The sensor ESP has no Wi-Fi.** It can only be reached over Bluetooth. All settings reach it as
a command from the display.

## System architecture

```mermaid
flowchart LR
    subgraph Fremdgeraete["Third-party devices in the caravan"]
        BMS["JBD BMS<br/>battery management"]
        VIC["Victron<br/>solar charger"]
        SHELLY["Shelly<br/>shore-power meter"]
    end

    subgraph Fuehler["Sensors on the sensor ESP"]
        BNO["BNO055 / BNO08x<br/>tilt"]
        BME["BME280 / BMP280<br/>indoor climate"]
        DS["2x DS18B20<br/>outside / awning"]
        TANK["A02YYUW<br/>fresh water"]
        HX["HX711<br/>gas scale"]
    end

    SENSOR["<b>Sensor ESP</b><br/>ESP32<br/>firmware 1.20.9"]
    DISPLAY["<b>Display ESP</b><br/>ESP32-S3 + 7-inch touch<br/>Cockpit 2.2.5"]
    SD[("microSD<br/>measurement log")]
    BROWSER["Phone / laptop<br/>web interface"]

    BNO -->|I²C| SENSOR
    BME -->|I²C| SENSOR
    DS -->|OneWire| SENSOR
    TANK -->|UART2| SENSOR
    HX -->|GPIO| SENSOR
    BMS -->|BLE| SENSOR
    VIC -->|"BLE + VE.Direct (UART1)"| SENSOR

    SENSOR <==>|"<b>BLE</b><br/>telemetry 1x/s"| DISPLAY
    SHELLY -->|"Wi-Fi / HTTP"| DISPLAY
    DISPLAY --> SD
    DISPLAY <-->|"own access point"| BROWSER
```

The sensor ESP is **both a BLE server and a BLE client**: server towards the display, client
towards the JBD BMS. It reads the Victron data passively from the Bluetooth advertisements,
without connecting.

## Communication between sensor and display

The link runs over **BLE GATT**. The sensor offers one service with seven characteristics; the
shared contract is in `include/BleLink.h`. That file is byte-for-byte identical in **both**
projects (sensor and Cockpit) and has to stay that way.

*GATT is the data model of Bluetooth Low Energy. A "service" bundles several "characteristics";
these are individual data points that can be read, written or sent on their own as a
"notify".*

| Characteristic | UUID (short form) | Access | Content |
|---|---|---|---|
| Telemetry | `…0002…` | read + notify | all measurements, 180 bytes, **every second** |
| Calibration | `…0003…` | read + write | tank and vehicle dimensions |
| Command | `…0004…` | write | control commands from the display |
| Device search | `…0005…` | read + notify | result of the BLE search for BMS/Victron |
| Update data | `…0006…` | encrypted write | firmware blocks for the sensor; from version 10 with an offset in the packet |
| Update status | `…0007…` | encrypted read | bytes received, error code; the display reads it to resume at the gap |
| Gas | `…0008…` | encrypted read + notify | gas report (source, level, Mopeka details), 36 bytes |

Service UUID: `5ca7ab00-0001-4b00-8b00-000000000001`; the characteristics contain `-0002-`
to `-0008-`. The current protocol version (`CARAVAN_BLE_VERSION`) is **11**. Version 9 added the
gas characteristic, version 10 the sensor transfer with an offset (see below), version 11 pairing without a passkey.

The telemetry is a **packed binary structure**, not JSON; only that way does it fit into a
single notify packet (MTU 185). Besides the measurements it contains three status fields:

- `online`: which sensor is currently delivering data (BMS, Victron, tank, BNO055, climate sensor, DS18B20),
- `flags`: additional states such as simulation mode or charge/discharge direction,
- `solarState`: charge state of the solar charger (offline, bulk, absorption, float).

This lets the display tell "measured 0" from "nothing received" and show `--` in the second
case instead of an invented zero.

Sensor and display check the protocol version: if the versions do not match, no telemetry
arrives. After a protocol change **both** devices therefore have to be flashed.

**Sensor update over BLE (from version 10).** The display sends the image in **windows of 12
packets without individual acknowledgement**; every data packet (`[5][offset u32][payload ≤ 176 bytes]`)
carries its offset in the image. After each window the display reads the sensor's state. The sensor
accepts a packet only if its offset equals exactly what has been received so far; if something is
missing, it reports its state and the display resumes right there. A lost packet therefore costs
at most one window instead of the whole transfer. During the transfer the sensor does not scan for
Victron or Mopeka and does not poll the BMS; the display requests a short connection interval and
large packets and pauses Wi-Fi reconnection attempts. The procedure is tested on the computer
against a simulated sensor (`test_ota_transfer`: packet loss up to 15 %, read errors, full send
queue). Sensor and display updates are proven on the devices; afterwards the serial log shows
"Sensor-OTA: … bytes in … ms" with the duration and the repeated bytes.

**Commands from the display to the sensor** (excerpt, complete in `BleLink.h`):

| Code | Meaning |
|---|---|
| `0x01` | set the level to zero |
| `0x04` / `0x05` / `0x06` | search / select / delete a BLE device |
| `0x07` / `0x08` | tare the gas scale / set bottle data |
| `0x09` | set active modules (which sensors are polled) |
| `0x0A` | choose the Victron source (BLE or VE.Direct) |
| `0x0B` | factory reset: erases all three namespaces of the sensor |
| `0x0C` | assign a DS18B20 (role + ROM address) |
| `0x0D` | calibrate the gas scale (reference weight in kg) |
| `0x0E` | mounting orientation: resting reference and a small pitch movement, or a manually chosen forward axis |
| `0x0F` | choose the gas source (0 off, 1 scale, 2 Mopeka, 3 Senso4s) |
| `0x10` | Mopeka: set the height at empty and full |
| `0x11` | Mopeka: take the current height as empty (0) or full (1) |
| `0x12` | connect to the Senso4s briefly: byte 1 = action (0 read the configuration, 1 write with empty weight, gas capacity and usage, 2 zeroing) |
| `0x13` | reader for Mopeka/Senso4s: 0 = sensor box (default), 1 = display. With 1 the sensor box stops listening for the gas sensors |

## Supported sensors and third-party devices

| Device | Connected to | Interface | Status |
|---|---|---|---|
| BNO055 **or** BNO08x orientation sensor | sensor ESP | I²C, `0x28`/`0x29` or `0x4A`/`0x4B` | implemented; the chip is detected automatically at start |
| BME280 **or** BMP280 climate sensor | sensor ESP | I²C, `0x76` or `0x77` | implemented; the chip is detected automatically at start. A BMP280 has **no humidity sensor** |
| BME280 **or** BMP280 as a second indoor sensor | display | display I²C connector (SDA GPIO 8, SCL GPIO 9), `0x76` or `0x77` | implemented, **not yet tried on the device**; can be switched on and off under Settings → Sensors → "Inside at the display"; the chip is detected automatically, a BMP280 has no humidity sensor |
| DS18B20 (1 or 2 units) | sensor ESP | OneWire, GPIO 27 | implemented, **tried on the device**; **a single probe is enough**: it counts as "outside", "awning" stays empty (then switch the awning module off under Setup → Modules); with two probes the outside/second assignment is made **on the display** and stored in the sensor's memory |
| A02YYUW ultrasonic | sensor ESP | UART2, 9600 baud | implemented and in use on the device; with a **foam collar** about 40 mm high around the sensor it runs stably and reliably |
| JBD BMS | sensor ESP | BLE (client) | implemented, **tried on the device**; a BMS with new firmware (e.g. DGJBD 4.x) stays silent without a login, so the sensor logs in like the JBD app (factory password 123123; a password of your own is entered in the BMS dialog on the display) |
| Victron solar (Instant Readout) | sensor ESP | BLE (passive listening) | implemented, **tried on the device** (power, current, battery voltage; the broadcast contains **no PV voltage**) |
| Victron solar (VE.Direct) | sensor ESP | UART1, 19200 baud, receive only | implemented, **not yet tried on the device** |
| HX711 gas scale | sensor ESP | GPIO 34 (DT) / 32 (SCK) | implemented; calibratable on the display; in use on the device (load cells rewired) |
| Senso4s gas bottle scale | sensor ESP | BLE, **passive**: level, battery and status are in the advertisement; only configuration and zeroing connect **briefly** | implemented, host test available, **not yet tried on the device with a real sensor** |
| Mopeka Pro gas sensor | sensor ESP | BLE, **passive listening only** | implemented, host test available, **tried on the device with a real sensor** |
| Shelly shore-power meter | **display ESP** | Wi-Fi / HTTP | implemented; tried on the device with a **Shelly Plus 1PM (Gen2)**; the Gen1 factor rests only on the manufacturer's documentation |
| Door contact | — | — | **only prepared**, no evaluation |

## Available measurements

| Area | Values |
|---|---|
| Orientation | pitch and roll in degrees, ramp height in millimetres, vehicle dimensions |
| Climate | indoor temperature, air pressure, outside temperature, awning temperature; humidity and from it the **dew point** only with a BME280. Inside 1 can come from the sensor box, a sensor on the display or the average of both (see below) |
| Water | level in litres and percent, measured distance in millimetres |
| Battery | voltage, state of charge, current, power, temperature, cell voltage min/max/difference, cell count, charge cycles |
| Solar | power, current, PV voltage, battery voltage, charge state of the controller |
| Shore power | power, voltage, energy, cost today and since the start of the trip |
| Gas | percent and kilograms; for the scale the raw value and calibration factor, for the Mopeka fill height, temperature, sensor battery, signal quality, reception and age, for the Senso4s level, sensor battery, status, warnings, reception and age (*only with the module enabled*) |
| Diagnostics | free memory of both devices, firmware versions, connection drops |

### Weather trend and altitude

From the air pressure the **climate overview** (tap the indoor climate card) shows a weather trend in words:
"The weather is likely to stay the same", "... improve", "... get worse" or "... get worse quickly".
This is a **trend, not a forecast**. The display looks at how the pressure changed over the last three hours
(a best-fit line through readings 10 minutes apart):

| Pressure change in 3 hours | Display |
|---|---|
| between −1.5 and +1.5 hPa | stays the same |
| +1.5 hPa or more | improves |
| −1.5 hPa or more | gets worse |
| −4 hPa or more | gets worse quickly (roughly: a change in the weather, wind) |

The first statement appears about **one hour** after start; before that it says readings are still missing.
The pressure values are in the data log (new column `pressure_hpa`). After a restart the display reloads the last
hours from it **once the time is known** (Wi-Fi with internet). Without the time the measurement starts over after a restart.

The trend is only meaningful at a **fixed location**. While driving, or when the altitude changes, the pressure changes
without any weather; if it jumps by more than 6 hPa in 10 minutes, or more than an hour of readings is missing, the
evaluation starts over.

**Altitude and sea-level pressure:** A weather report gives the pressure converted to sea level, but a sensor measures it
on site. Under **Climate → Set altitude** enter the altitude of your pitch in metres (from a map or a place name,
−400 to 5000 m). The overview then shows the air pressure at sea level so you can compare it with the weather report.
The altitude stays until you change it; enter it again when you move. The trend does not depend on the altitude.
The sensors measure the absolute pressure only to about ±1 hPa, the change much more precisely.

### Second indoor sensor on the display

A BME280 or BMP280 can be connected to the display's free I²C connector (SDA GPIO 8, SCL GPIO 9). The display detects
which chip it is. Under **Settings → Sensors → Inside at the display → Set up** (or in the web interface under **Settings & devices → Inside at the display**) you switch the sensor on or off, see whether and which chip was detected, and choose:

| Choice | Inside 1 shows |
|---|---|
| Off (default) | only the sensor box's sensor; the display sensor is not read |
| Average of both | the average; if one drops out, the other counts |
| Display sensor only | the sensor on the display; if it drops out, "--" is shown (no silent replacement) |

Humidity always belongs to the temperature of **its own** sensor. The dew point is therefore never calculated from
one sensor's humidity and the other's temperature. If the chosen sensor has no humidity (BMP280), it comes from the
other one. When you tap the inside tile with two sensors selected, both individual values appear below. Mount the
display sensor with a little cable **away** from the display, whose waste heat would otherwise push the reading up. It
is read in single-shot mode every 10 seconds so that it does not heat itself.

## Display and web interface

**On the display** (Cockpit, LVGL 9.5.0): six pages behind a floating navigation bar with icons:
Overview · Leveling · Water & Gas · Energy · History · Setup. The bar is at the bottom in landscape and in
**portrait** (Setup → Language and orientation); the active page is highlighted in blue.
The overview shows battery, water and gas as a battery cell, a tank and a gas bottle in one card (switched-off
sensors disappear and the others share the width), next to it the indoor climate as a table with the weather trend and
below an energy strip with solar, consumption, shore power and battery current; for gas it shows kilograms in large type and the remaining range in days, calculated from the
actual consumption of the last 24 hours. Missing values appear as dashes.
Tapping the indoor climate card opens a **climate overview** with inside 1, inside 2 or awning, outside, humidity,
dew point, air pressure and the condensation assessment; a button leads on to the history.

The **settings** are organised like on a phone: eight large tiles with an icon and the current state,
and each opening a sub-page with only a few entries. The round back button at the top left returns to the list; tapping "Setup" again does too. In portrait the controls sit under their title and the sub-page can be swiped, in landscape they sit on the right in the same row.

| Row | Content |
|---|---|
| Brightness and dimming | brightness, automatic dimming (fixed times or sun position, see the cockpit README) |
| Language and orientation | language, landscape or portrait |
| Sensors | switches for inside, outside, awning and gas; inside at the display |
| Accessories and assignment | pair BLE devices, find BMS and Victron, assign temperature probes, set up gas |
| Wi-Fi | own access point, external network, password |
| Energy | Victron source, find Shelly, electricity price (also when starting a trip) |
| Device and diagnostics | readings of the display, SD card, sensor ESP and firmware (display only) |
| Maintenance | allow radio update, restart the wizard, search for the SD card again, demo data, factory reset |

Under Setup you can set, among other things, brightness and automatic night dimming
(by a fixed time window or by the position of the sun, see the Cockpit README),
sensor modules, BLE devices, Wi-Fi, the Victron source and Shelly. "Water & Gas"
calibrates the tank and sets up the gas source; "Leveling" offers vehicle dimensions,
mounting orientation and zero point. Lists of wireless networks and devices show reception as four
bars, like on a phone. Further settings such as nominal battery capacity and the reserve for the
remaining runtime are in the web configuration.

On first start, and after a reset, a **thirteen-step setup wizard** guides through basic settings
(brightness, **language**), Wi-Fi, modules, BLE pairing, BMS, Victron, tank, level, temperature
probes, electricity price and pairing the phone app. The step reached is saved, so a power cut does not reset it. The wizard and all dialogs
are also usable in portrait.

**Languages.** The whole display and the web interface are available in **German, English and Dutch**.
You choose in the wizard, under Setup → Language and orientation, or in the web interface
(card "Display"); the display then restarts by itself. Where a translation is missing, the German
text stays. The display font only knows umlauts and ß, so the translations get by without ë, é and ï.

**Wireless update in full screen.** As soon as "Allow wireless update (15 min)" is pressed under Setup → Maintenance, a
full-screen page covers the interface: ready (with instructions and remaining time), receiving the file,
preparing, updating the sensor or the display (bar, percent, kilobytes), and at the end "completed" (green)
or "failed" (red, with the reason). "Cancel" withdraws the approval.

**History.** The evaluation of the SD logs runs in a task of its own with an intermediate buffer; display
and web interface stay usable (on first opening "Loading history …" is shown briefly).

**Vacation mode.** Since the start of the trip the dialog shows the cost, the shore power in kWh, the water use in litres and the gas use in kg. Water and gas are calculated from the fill level: only decreases count, refilling and changing a bottle do not, and sloshing and noise are filtered out (median over ten minutes, threshold 1 L or 0.1 kg). A single drop of more than 40 L or 3 kg counts as draining, not as use. Without a gas sensor the gas shows "--". The values also appear in the web interface and under `trip` in `/api/telemetry`.

**In the browser** (reachable only through the device's own access point):

| Path | Content | Protection |
|---|---|---|
| `/` and `/waage` | level and measurement display | open |
| `/konfig` and `/full` | extensive configuration; without login a **password page** appears | **password protected** |
| `/i18n.js` | language file of the web interface (dictionary of the chosen language) | open |
| `/api/…` | JSON interface | only through the own AP; changes and exports additionally password protected |

The display page can be reached in the own AP without login: when leveling, the phone should
show the values at once. Over the home or campsite Wi-Fi this page and the telemetry are not
served either. Configuration and history additionally require a login in the own AP: a form page
(`POST /api/login`) sets a session cookie that is valid for 30 minutes without activity. HTTP Basic remains valid
for scripts.

### Boot screen

On start-up the display shows a full-screen image from the LittleFS partition: in landscape
`data/bootlogo.rgb565` (1024×600), in portrait `data/bootlogo_h.rgb565` (600×1024, the
drawing on top, the lettering below). It stays up for **at least 5 and at most 10 seconds**,
with a status line below. If the file is missing, a plain screen with lettering appears
instead; the start does not fail because of it.

`tools/make_bootlogo.py` generates both images from a PNG (the `data/` folder is not
versioned); they are flashed once with `pio run -e waveshare_7 -t uploadfs`. They
survive normal updates.

### Condensation warning

A **large red bar** reports when condensation forms or is about to. It sits on the topmost
layer and is therefore visible on every page; a tap dismisses it, a change of state brings it back.

The real value is not in the warning but in the **recommendation for action**:

| Situation | Recommendation |
|---|---|
| Outside air, even at 100 %, can carry less water than is present inside | **Cross-ventilate**: this reliably dries |
| otherwise | **Dehumidify or heat**: ventilating would not help |

Behind this is that ventilating exchanges the *absolute* humidity, not the relative: 80 % at
5 °C is **less** water than 50 % at 20 °C. The system has no outdoor humidity sensor, so it works with
the upper limit of what the outside air can carry at all. If that is already below the indoor value, the
statement holds independently of the weather.

A warning is given when the dew point reaches the estimated coldest interior surface or comes
closer than 2 K to it. The physics is in `display-esp-next/include/Feuchte.h` and is checked
against table values by the host test `test_feuchte`.

**No humidity, no warning.** With a BMP280 the bar stays off; that is intended, because without a
humidity value nothing can be said.

## Charge control

*From Cockpit 2.7.0, currently a pre-release.*

A caravan that stays on shore power keeps its battery full all the time. Charge control therefore switches the
230 V charger on and off according to the state of charge. It is optional and off by default.

> **Important:** The Cockpit switches a real device. Check during the first days that the charger switches on and off
> as expected. It replaces neither the battery management system nor the charger's protective functions.

The German names shown below in brackets are the labels in the German interface.

### What you need

- A Shelly plug of **its own** (Gen2 or newer, e.g. Plug M Gen3) with **only** the charger plugged into it.
  The Shelly that meters the whole shore power is a different device and is never switched.
- Battery values from the JBD BMS.
- A charger that resumes its LiFePO4 programme **by itself** when 230 V come back. Many do, not all: try it first.
- A charger whose power suits the plug.

### Setting up

1. Plug in the Shelly. It opens its own Wi-Fi "Shelly…". Connect your phone and open `192.168.33.1`.
2. Under Wi-Fi, enter the name and password of the display's Wi-Fi.
3. Choose **"Static IP"** there, e.g. IP `192.168.4.200`, netmask `255.255.255.0`, gateway `192.168.4.1`.
   Use another address for the shore power Shelly, e.g. `192.168.4.201`.
4. Set **no password** on the Shelly.
5. Plug the charger into the plug.
6. On the display, **Settings → Energy and charging → Shellys**: assign the plug as **charger** ("Ladegerät") and the
   meter as **shore power** ("Landstrom").
7. Start the **switch test**. The charger goes off for 8 seconds and on again. Confirm only if you saw that.
   Only then can a profile be selected.

The setup wizard offers the same steps.

### Profiles

Open them under **Settings → Energy and charging → Charge control**, or tap the charging line on the Energy page.

| Profile | Charges below | Switches off at | Meant for |
|---|---|---|---|
| Off | – | – | the charger stays on |
| Storage ("Standzeit") | 40 % | 70 % | long stays on shore power |
| Ready to travel ("Reisebereit") | 70 % | 100 % | leaving soon |
| Winter | 40 % | 60 % | winter storage |
| Custom ("Eigenes") | your choice | your choice | your own limits |

At least 30 minutes pass between two regular switchings. While a solar charger delivers, mains charging waits and only
starts 10 percentage points below the lower limit.

**Full charge:** every 3 weeks the charger charges fully once and holds for an hour (can be switched off, not in the
Winter profile). "Charge full now" does it at once.

**Planning a departure:** enter date and time on the number pad and choose the wanted state of charge. The display
starts in good time, with a reserve for the slow end of charging. This needs the clock.

**Display:** the Energy page shows profile and state, and during a pause also the expected time. It is an
**estimate** from the consumption during pauses, the planned departure and the next full charge. Heating, fridge or
solar can shift it considerably.

### Safety

| Case | Behaviour |
|---|---|
| Battery below **12.4 V** or a cell below **3.0 V** for more than 2 minutes | **Emergency charge**, even during a pause. It ends once at least 13.2 V are present and the lower limit is reached |
| No values from the BMS for 5 minutes | The charger is switched on |
| Battery below **1 °C** | **No** charging, not even in an emergency, because it damages LiFePO4. It resumes from 3 °C |
| Display fails or loses the Wi-Fi | The Shelly switches itself back on after 30 minutes at the latest |
| Profile "Off" | The charger is always on, also in frost |

Without shore power nothing can be charged.

## Climate automation

*From Cockpit 2.7.0. **Not yet tried on a real air conditioner**.*

The display takes the place of the remote control: it measures the inside temperature and sends the air conditioner
the fitting infrared commands. It is meant for the Dometic FreshJet; the keys of other units can be learned too.
The unit reports nothing back: the display only knows what it has sent.

### What you need

An IR receiver (for learning only) and an IR transmitter with a transistor at the display's **GPIO** connector.
Wiring and parts are described in [ANSCHLUSS.md](../ANSCHLUSS.md) (German). The connector can do only one of the two:
the receiver is plugged in for learning, the transmitter afterwards.

### Learning

Under **Settings → Sensors and climate → Air conditioner (infrared)**. The **"?"** there shows these instructions on
the device. With **"SET"** the remote sends everything at once: mode, temperature and fan level.

1. Choose "Learn" and plug in the receiver.
2. Turn the remote away from the display and set mode, temperature and fan level.
3. Tap "Learn" at the matching command, point at the receiver, press "SET", and once more when asked.

| Command | Setting on the remote |
|---|---|
| Cool level 1, 2, 3 (and 4) | mode Cool, 19 °C, the fan level |
| Fan | mode Fan |
| Heat (only with a heater) | mode Heat, 26 °C |
| Off | see below |

**"Off":** the power key sends off and on alternately. With the remote showing on: point at the receiver and press
power. Turn away, press power (on again). Point at the receiver, press power.

At least **"Off" and one cooling level** must be learned. Then plug in the transmitter, choose "Send" and check that
"Cool level 1" also switches the unit on from standby.

### Using it

Via the **"Klima"** button in the indoor climate card on the overview.

- **Wanted temperature** 19 to 28 °C.
- The further the inside is above it, the higher the fan level, up to the chosen level by day and a separate, quieter
  one for the **night** (default 22:00 to 7:00, at most level 2).
- Inside is the mean of the sensor box and the sensor on the display.
- Once the target is reached the unit circulates quietly by day (if "Fan" is learned) and goes off at night.
- The compressor stays in one state for at least 10 minutes.
- Below 16 °C outside there is no cooling.
- From 30 °C outside the display suggests a higher wanted temperature.
- Without shore power the automation waits, likewise if the site fuse has not enough headroom.
- **After a restart the automation is always off.** If the inside temperature is missing for 5 minutes it sends "Off".

## Charging warnings and off-grid stays

| Message | When |
|---|---|
| Charger is not charging | charge control finds that the charger does not charge despite power |
| Charger plug unreachable | a profile is active and the plug has been gone for 5 minutes (not if the shore power Shelly is gone too) |

**Off-grid:** without shore power the Shellys are dead. So that the display does not report them each time, set
**"Off-grid"** to on under **warning triangle → Settings**. The messages about the shore power Shelly and the charger
plug are then dropped, all other warnings remain. Back on shore power, set it to off again.

## Wi-Fi, access point and BLE

| Function | Device | State |
|---|---|---|
| Own access point | display | implemented; starts independently of the external Wi-Fi |
| Connection to home/campsite Wi-Fi | display | optional; after two unsuccessful attempts reconnection pauses until restart or manual selection |
| Time over NTP or phone | display | implemented; can be set from the phone via `http://192.168.4.1` even without internet |
| BLE to the sensor | display | implemented |
| BLE encryption and bonding | both | implemented and proven on the device |
| BLE to the phone (app without Wi-Fi) | display | tried on the display with a self-built app; protocol in [HANDY-PROTOKOLL.md](HANDY-PROTOKOLL.md) (German), pairing under Settings → Wi-Fi and phone → Phone app (Bluetooth) or in the setup wizard |
| Wi-Fi on the sensor | sensor | **not present** |

**The BLE connection is encrypted and bonded** (LE Secure Connections with bonding, from protocol
version 11 **without a passkey**, "Just Works"). There is therefore no secret in the source, and the same
binaries can be built for everyone or distributed through a web flasher. Both devices negotiate the key
themselves at the first pairing; after that everything is encrypted, and eavesdropping gets nobody anywhere. The one
remaining gap is an *active* attacker who interferes at exactly the first pairing. Against that the sensor applies:

- **Nothing paired yet:** the sensor accepts the first display immediately. There is no time limit.
- **Already paired:** only the paired display may connect. A new display (display or sensor replaced) is rejected
  until the **BOOT button** on the sensor has been pressed. That opens a pairing window for five minutes; whoever
  pairs inside it replaces the old bond, after which the window closes.
- **Factory reset** (on the display) also deletes the bond.

The firmware is additionally protected by its signature, even against an attacker during pairing.

If pairing fails three times in a row, **both** sides discard their stored bonds and start over.
That is the safeguard against a bond deleted on one side only, in which display and sensor would
lock each other out permanently.

For the first installation of the OTA-capable firmware USB is required. After that the display
accepts signed update packages over its own access point; it updates the sensor over the
existing BLE connection. Both devices write to a second app slot. If the first start of the new
firmware fails, the bootloader can fall back to the previous application.

## Project structure

```
smart-caravan/
├── README.md / README.en.md      quick guide for everyone (German / English)
├── LICENSE                       MIT license
├── VERSION                       version of the whole system (= Cockpit version)
├── display-esp-next/             firmware of the display ESP: Cockpit UI (the only display firmware)
│   ├── README.md                 device-specific documentation
│   ├── docs/GERAET.md            hardware, pins, interfaces
│   ├── platformio.ini            build environments waveshare_7 / waveshare_7_knaus
│   ├── partitions16.csv          partition layout for 16 MB flash
│   ├── include/                  headers, e.g. Config.h, BleLink.h, Drehung.h, OtaTransfer.h, I18n.h
│   ├── src/                      source (main, KnausUi, BoardDisplay, SensorLink, I18n …)
│   ├── i18n/                     translation tables (German → English, Dutch) for display and web
│   ├── assets/                   image sources (vehicle drawing, boot logo)
│   ├── data/                     generated boot images for LittleFS (not versioned)
│   └── tools/                    helper scripts (boot image, icons, font, make_i18n.py)
├── sensor-esp/                   firmware of the sensor ESP
│   ├── README.md                 device-specific documentation
│   ├── schaltplan.svg            circuit diagram
│   ├── platformio.ini            build environment esp32dev
│   ├── include/                  headers, e.g. Config.h and BleLink.h
│   ├── src/                      source (App, I2cSensors, JbdBms, VeDirect …)
│   └── tools/                    helper scripts for the build
├── docs/HANDBUCH.en.md           ← this file
├── web/                          page of the web flasher
├── scripts/                      build_site.py: assembles the web flasher
├── .github/workflows/            CI and release (GitHub Actions)
└── tests/                        host tests, run on the PC (./tests/run.sh)
```

## Required hardware

**Mandatory:**

| Part | Note |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-7B | 7 inch, 1024 × 600, capacitive touch |
| ESP32 development board | classic ESP32, PlatformIO board `esp32dev` |
| microSD card | for the measurement log; without a card everything works except the history |
| 5 V supply | sufficiently rated; the display draws noticeable current at power-on |
| 2 USB cables | for flashing; **data cables**, not charge-only cables |

**Depending on the desired scope:**
BNO055 or BNO08x, BME280 or BMP280, two DS18B20 with a 4.7 kΩ resistor,
A02YYUW ultrasonic sensor, JBD BMS, Victron solar charger, Shelly plug, HX711 with
load cell, Mopeka Pro or Senso4s gas sensor.

## Software requirements

| | |
|---|---|
| **PlatformIO** | as a VS Code extension or as the `pio` command-line tool |
| **Python 3** | comes with PlatformIO; also needed for the helper scripts |
| **USB driver** | for the sensor ESP usually CP2102 or CH340, depending on the board |
| Operating system | developed and tested on macOS; Linux and Windows are untested |

PlatformIO fetches the libraries itself on the first build; they are pinned to fixed versions in
the two `platformio.ini` files.

---

## Complete guide: from zero to a running system

This guide leads step by step through the whole commissioning. Whoever only wants to install the finished firmware
needs only step 3 (the [web flasher](#release-and-web-flasher)); building it yourself is in the section [Build it yourself](#build-it-yourself-for-developers-and-rebuilds).

> ### ⚠️ Read before touching any hardware
>
> - **Switch the power off** before anything is plugged in or reconnected. Also when
>   re-plugging a single sensor.
> - **ESP32 inputs do not tolerate 5 volts.** They work at 3.3 V. A 5 V signal on a GPIO
>   destroys the input, often not at once but gradually. Sensors with a 5 V output need a
>   level shifter.
> - **Common ground.** All devices must share the same ground (GND), otherwise measurements are
>   random or equalising currents flow. This applies especially to the solar charger and the BMS.
> - **VE.Direct is not RS232.** The port uses 3.3 V logic and may only be connected through the
>   cable intended for it.
> - **Do not power from the computer's USB port** for continuous operation. For programming
>   it is fine.
> - **GPIO 34 is input only.** It has no internal pull-up and cannot switch anything.

### 1. Gather the hardware

Lay out everything from [Required hardware](#required-hardware). For a first test the two ESP32s
and the cables are enough; sensors can be added later.

### 2. Tell the two devices apart reliably

Mixing them up is the most common beginner's mistake, because both are called "ESP32".

| | Display ESP | Sensor ESP |
|---|---|---|
| Appearance | large board with a 7-inch screen | small board without a screen |
| Chip | ESP32-**S3** | classic ESP32 |
| USB chip | integrated in the ESP32-S3 ("USB JTAG/serial") | separate CP2102 or CH340 |
| Port name (macOS) | `/dev/cu.usbmodem…` | `/dev/cu.usbserial…` |
| Port name (Windows) | its own COM port | its own COM port |

Plug in only **one** device and see which port appears, then the other.

```bash
ls /dev/cu.*
```

### 3. Install the firmware

Open the [web flasher](#release-and-web-flasher) in Chrome or Edge (`https://r3ape.github.io/smart-caravan/`) and install
the devices **one after the other**:

1. Connect only the **sensor ESP** with a USB data cable, click "Install" at the sensor, choose the port, wait.
2. Then connect the **display** (unplug the sensor) and click "Install" there.
3. For a used device with an old state choose **"Erase"** in the dialog, so no old settings and pairings are left.
   The display then creates its Wi-Fi password anew.
4. If it does not connect, hold the device's **BOOT** button while plugging it in.

Whoever wants to change the firmware, build it themselves or run it with an update key of their own follows the section
[Build it yourself](#build-it-yourself-for-developers-and-rebuilds) instead.

### 4. Connect the sensors to the sensor ESP

**Disconnect the power first.** The complete pin assignment is in the
[sensor README](../sensor-esp/README.en.md#pin-assignment); there is also the circuit
diagram [`sensor-esp/schaltplan.svg`](../sensor-esp/schaltplan.svg).

Short version:

| Sensor | Connection on the ESP32 |
|---|---|
| BNO055, BME280 | SDA → GPIO 21, SCL → GPIO 22, both 3.3 V |
| DS18B20 | data → GPIO 27, plus 4.7 kΩ to 3.3 V |
| A02YYUW | its TX → GPIO 16 |
| VE.Direct | its TX → GPIO 26 |
| HX711 | DT → GPIO 34, SCK → GPIO 32 |

The 4.7 kΩ resistor on the DS18B20 is **not optional**; without it the bus stays silent.

### 5. Check the display peripherals

Nothing has to be wired on the display. Only check:

- is the display's ribbon cable seated firmly,
- is the microSD card inserted (formatted FAT32),
- is the 5 V supply sufficiently rated.

### 6. First start

Power both devices. Expected:

1. The display shows the **boot logo** with a status line below it (at least
   5 seconds, at most 10).
2. Then the **setup wizard** appears.
3. The sensor announces itself over Bluetooth; it can be paired in the wizard.

If the screen stays dark, the serial monitor helps:

```bash
cd display-esp-next && pio device monitor -b 115200
```

### 7. Connect to the access point

The own access point starts independently of whether a home or campsite Wi-Fi is
reachable. In the wizard, under "Wi-Fi" → "Protect settings", assign a configuration password:
until then the web configuration is locked; the level page stays reachable. Also change the
Wi-Fi password of the access point is generated by each display on first start; it is shown in the wizard under
"Wi-Fi", where it can be changed.

Then, on the phone or laptop, choose the Wi-Fi with the configured name (default:
`CaravanCockpit`) and open **`http://192.168.4.1`** in the browser. Since Cockpit 2.3.2 there is
no captive portal any more: no "Sign in" window opens. If the phone reports "no internet", keep the connection.

### 8. Set up an external Wi-Fi

In the wizard or under Settings → Wi-Fi and phone → "Choose network", select the home or
campsite Wi-Fi and enter the password. This is **optional** and is needed only for
the time over NTP and for a Shelly on the same network. Without an external Wi-Fi tap
"Take time from phone" on the level page in the browser. The access point stays
reachable; its clients take priority when reconnecting. Under **Setup → Wi-Fi and phone →
Disconnect** a stored external network can be removed, so that the display does not keep
trying to connect to it while travelling.

### 9. Pair the sensor ESP over Bluetooth

In the wizard step "BLE devices": start the search and select the entry **`CaravanSensor`**.
The address is saved; afterwards the display connects by itself.

If the search finds nothing: is the sensor powered? Further away than about ten metres?
Is the display in safe mode (after four quick restarts in a row Bluetooth is
switched off)?

### 10. Set up sensors and third-party devices

One after another in the wizard:

- **Modules**: which sensors are polled at all. Disabled modules cost no time.
- **JBD BMS**: select it through the BLE search. If the BMS does not answer, the sensor logs in like the JBD app (factory password 123123); if a password of your own is set, enter it in the BMS dialog under "Passwort". The "Bericht" button shows what the BMS reported.
- **Victron**: either over BLE (the encryption key from the
  VictronConnect app is needed then) or over a VE.Direct cable. **Only the cable provides the panel (PV) voltage:**
  the charger's Bluetooth broadcast contains only battery voltage, current and power. Over Bluetooth the display therefore
  shows no PV voltage (the assignment dialog then shows power, current and battery voltage); it does not estimate a value.
- **Fresh-water tank**: enter the distance at empty and full tank and the capacity.
- **Level**: if the orientation sensor is mounted rotated, first teach the mounting
  orientation on the "Leveling" page. If both directions then point exactly the wrong way, tap
  "Reverse both" in the teaching dialog. Then place the vehicle level
  and tap "Current position as zero point".
- **Temperature probes**: the two DS18B20 look alike. Which one is "outside" and which is "awning" depends on the
  ROM address, *not* on the order on the bus: that can change on restart and would swap the probes. "Assign probes"
  opens the dialog with the live reading next to each address: take one probe in your hand, the rising value is the
  one. The assignment is stored in the sensor's memory and survives restarts. The same dialog is available later under
  Settings → Accessories and assignment.
- **Shore power**: let it search for the Shelly automatically and enter the electricity price. You can change the price
  later under **Settings → Energy → Change electricity price** without repeating the wizard.

Only under **Settings → Accessories and assignment** (not in the wizard):

- **Set up the Mopeka**: under Settings → Accessories and assignment → Gas choose the source *Mopeka*,
  tap "Choose sensor" and confirm the Mopeka from the list, enter bottle size or
  fill weight, then tap "Set as EMPTY now" with an empty bottle and "Set as FULL now" with a full one.
- **Set up the Senso4s**: under Settings → Accessories and assignment → Gas choose the source *Senso4s*,
  tap "Choose sensor" and confirm the Senso4s from the list. The sensor sends level, battery and
  status itself in its advertisement (measured anew every 15 minutes); nothing has to be connected for that.
  "Read from sensor" fetches empty weight, gas capacity and usage from it, "Write to sensor" sets them
  (empty weight 3 to 45 kg, gas capacity 0.5 to 30 kg). After changing the bottle, "Zeroing" adjusts the
  **empty scale**: take the bottle off, tap (the first tap arms it, the second runs it), then put the bottle
  back. Only then does the sensor ESP connect, for a few seconds; during that time the maker's app cannot be
  connected. The card warns on a low level, a weak or empty sensor battery and on the warnings of the PLUS
  version (tilt, movement, temperature).
- **Calibrate the gas scale**: tare when empty, enter bottle tare weight and size, then
  place a known weight on it and report its kilograms. The dialog **proves**
  success through the factor it determines instead of claiming it: if the calibration does not
  take, it says so explicitly.

### 11. Check the measurements

Plausible values must be shown on the overview page. **`--` means: no value received**;
that is not a zero but a missing sensor. As a cross-check in the browser:

```
http://192.168.4.1/api/telemetry
```

### 12. Check the display pages and the web interface

Click through all six pages. In the browser `http://192.168.4.1/` (level, open) and
`http://192.168.4.1/konfig` (configuration, password required).

### 13. Install updates

The first installation of an OTA-capable version is done over USB, as in the web flasher or under "Build it yourself". After that it works
**without a cable**:

1. On the touch display under **Setup → Maintenance** tap "Allow wireless update (15 min)". The display immediately shows the
   full-screen page "Wireless update ready" with the remaining time. One approval is valid for one update.
2. Connect the phone or computer to the caravan Wi-Fi, open **`http://192.168.4.1/konfig`**, log in
   (password page) and upload the signed `.scu` file under **System → Update firmware**. For this a
   configuration password must be set on the display; uploading works only over the own access point.
3. The display shows the progress: receiving the file, preparing, then "Updating sensor" or "Updating
   display". After a display update it restarts by itself. The sensor needs no Wi-Fi; the image
   travels over the BLE connection (a few minutes, depending on radio conditions, see above).

   **Combined package:** a single `.scu` file can contain the sensor and the display. The display checks both parts, installs the sensor first, waits briefly for it to restart and then installs itself. One upload is enough. Requirement: the display already runs Cockpit 2.1.0 or newer; an older display does not know the format and needs the two separate files. Create it with `tools/make_bundle.py` from the two signed single packages.
4. The result appears on the full-screen page ("completed" in green or "failed" in red with the reason). If an
   upload is rejected, the response names the **reason**: not approved or expired, another update running, login
   failed, wrong path into the Wi-Fi.

**The version number must increase.** The new package must carry a higher firmware version than the running one,
otherwise you cannot tell on the device whether it was installed. The version is in the respective project's
`include/Version.h`.

The signed `.scu` packages (format: `OtaFormat.h`) are created by the author with a tool of their own that is not part
of this repository; the device checks signature and SHA-256 checksum itself. The private signing key lives only locally
under `.ota-private/` and is excluded from Git. **Back it up separately:** if it is lost, new packages can no longer be
signed for this installed firmware; USB is then needed again. Binaries without a valid signature are rejected. The
`release/` folder with finished packages is not versioned.

> **If the protocol version changes, BOTH devices must be flashed.** Otherwise sensor and
> display do not match and no telemetry arrives at all. The current version is in
> `BleLink.h` (`CARAVAN_BLE_VERSION`).

Before an update, `/api/backup` can download an **excerpt** of the settings as a JSON file
(login required). An automatic import is not implemented; passwords, BLE bonds and further settings
are not included.

### 14. Use logging and diagnostics

- **History on the display:** page "History" (24 hours or 7 days) with the tabs Temperature, Water, Solar, Shore power, Battery and Pressure. The pressure tab shows the air pressure at sea level once the altitude is set under "Sensors", otherwise the value on site.
- **Download raw data:** `http://192.168.4.1/api/history.csv`
- **System state:** `http://192.168.4.1/api/system`: memory, uptime, frame counter,
  BLE drops.
- **System log:** on the microSD under `/logs/system/YYYY-MM-DD.log`.

Logging can be paused or resumed through the protected API `/api/logging`.

### 15. Typical errors

See [Troubleshooting](#troubleshooting).

---

## Build it yourself (for developers and rebuilds)

Only needed if the firmware is to be changed or run with an **update key of your own**. For normal commissioning the web
flasher is enough (step 3 of the complete guide).

### Install the development environment

1. Install **Visual Studio Code**.
2. In it, install the **PlatformIO IDE** extension (sidebar → Extensions → "PlatformIO IDE").
3. Restart VS Code. PlatformIO sets itself up on first start, which takes a few minutes.

### Open the project

Open the project directory `smart-caravan-software` in VS Code. **Important:** display and
sensor are two independent PlatformIO projects in the subfolders `display-esp-next` and
`sensor-esp`. PlatformIO recognises both as soon as the parent folder is open.

**Update key (when rebuilding).** `include/OtaPublicKey.h` (byte-for-byte identical in both projects) holds the public
verification key of the original author; the matching private key is not in the repository. You cannot sign wireless
updates of your own with it. A rebuild replaces the key with an RSA-2048 key of its own
(`openssl genrsa -out .ota-private/signing-key.pem 2048`, put the public part from `openssl rsa -in … -pubout` into both
`OtaPublicKey.h`) and flashes both devices once over USB. A tool that creates the `.scu` packages is not part of this
repository; the package format is in `OtaFormat.h`. If you do not build such a tool, update both devices over USB
(sections "Flash the sensor ESP" and "Flash the display ESP" below).

### Choose the environment for the sensor ESP

The sensor has exactly one environment: **`esp32dev`**.

```bash
cd sensor-esp
pio run -e esp32dev
```

### Choose the environment for the display

The display has **two** environments:

| Environment | Meaning |
|---|---|
| `waveshare_7` | default environment |
| `waveshare_7_knaus` | **Knaus environment** |

Both produce the same firmware: `waveshare_7_knaus` is defined in `platformio.ini` as
`extends = env:waveshare_7` and changes nothing about it. It exists so that older
flash commands with this name keep working. For the Knaus display
**`waveshare_7_knaus`** is the intended name.

```bash
cd display-esp-next
pio run -e waveshare_7_knaus
```

### Flash the sensor ESP

1. Plug in the sensor ESP **alone** over USB.
2. Flash:

```bash
cd sensor-esp && pio run -e esp32dev -t upload
```

If it does not work, hold the **BOOT** button when the process starts. Some boards
need that.

### Flash the display ESP

1. Plug in the display ESP.
2. Flash the firmware:

```bash
cd display-esp-next && pio run -e waveshare_7_knaus -t upload
```

3. Once, generate the boot images (landscape and portrait) and write them to the LittleFS partition:

```bash
cd display-esp-next
python3 tools/make_bootlogo.py
pio run -e waveshare_7_knaus -t uploadfs
```

*LittleFS is a small file system in flash memory. The boot logo is stored there because at
1.2 MB it does not fit into program memory.*

> **Known quirk:** after flashing, the display's USB port occasionally disappears.
> Unplugging the cable and plugging it back in helps.

## Basic configuration

Almost everything is set **on the device** and stored in NVS (*NVS = the ESP32's settings
storage; it survives power cuts and restarts*).

| What | Where | Stored in |
|---|---|---|
| Configuration password | on the display only | display NVS, salted SHA-256 |
| Access point name and password | display or web interface | display NVS |
| External Wi-Fi | display or web interface | display NVS |
| Brightness, automatic dimming (fixed times or sun position with region and lead time) | display; brightness also web interface | display NVS |
| Language (German, English, Dutch) | wizard, display or web interface, applies after the automatic restart | display NVS |
| Orientation (landscape, portrait, each rotated by 180°) | on the display only, applies after restart | display NVS |
| Gas source, bottle data, warning thresholds | display or web interface | display NVS and sensor NVS |
| Active modules | display or web interface | both (display leading) |
| Tank and vehicle dimensions | display or web interface | sensor NVS over BLE |
| Mounting orientation and zero point of the level | display; zero point also web interface | sensor NVS |
| BMS and Victron address | display or web interface | sensor NVS |
| Electricity price, Shelly | display or web interface | display NVS |
| Nominal battery capacity and reserve | web interface | display NVS |

The files `include/Secrets.h` (both projects) are **optional** and not versioned.
They contain presets for Wi-Fi, Shelly and Victron; without them the defaults
from `Config.h` apply. Templates are included as `Secrets.example.h`. If `Secrets.h` defines `CARAVAN_AP_PASSWORD`, that value
applies; otherwise the display generates its own on first start (see below).

## Data logging and diagnostics

| | |
|---|---|
| Measurements | every 30 s to `/logs/current.csv`, semicolon-separated |
| Rotation | at 2 MB the file is put aside with a timestamp |
| Retention | archive files older than 30 days are deleted |
| Space reserve | below 32 MB of free space logging pauses |
| System events | `/logs/system/YYYY-MM-DD.log`, older files are cleaned up |
| Metrics | `/api/system`: heap, uptime, frame counter, stack headroom, BLE drops |

If a card drops out while running, the display tries to mount it again at growing intervals
(5, 10, 20, 40, 80, 160 s, then every 5 minutes). If there is no card at start, it searches only briefly
(in the first minute or so) and then stops, so the interface does not stutter. A card inserted later is found with
**Settings → Maintenance → "Search for SD card again"** or after a restart. Everything else keeps running without a card.

## Troubleshooting

| Observation | Probable cause | Check | Remedy |
|---|---|---|---|
| Display stays dark | supply too weak, ribbon cable loose | serial monitor | stronger power supply, check the cable |
| No own Wi-Fi | AP start failed or wrong SSID searched | display message, serial log | check the SSID under Setup → Wi-Fi and phone; restart the display and check the AP start in the log |
| Network search empty | no 2.4 GHz network in range or scan failed | scan message on the display | start the network search again; check that the router/hotspot Wi-Fi is on 2.4 GHz |
| Sensor offline | not paired, no power, safe mode | `/api/system` → `sensor_online` | pair, check the supply |
| All values `--` | sensor sends, modules switched off | `/api/telemetry` | enable the modules under Setup |
| Single value `--` | sensor does not respond | `online` bits in `/api/telemetry` | check wiring, address, pull-up |
| Level drifts or jumps | loose mounting, actual movement or unstable accelerometer | compare the raw angle via `/api/telemetry` over several minutes | screw the sensor down firmly, zero again after a short settling time; if the raw angle stays unstable at rest, check the sensor |
| No history | card missing, full or defective | `/api/system` → `sd_online` | reformat the card (FAT32) |
| Shore power stays empty | Shelly not reachable | `/api/telemetry` | Shelly and display on the same Wi-Fi? |
| Display restarts constantly | safe mode after four quick restarts | serial log | fix the cause; in safe mode BLE and Shelly stay off |
| Sensor not found over BLE | sensor hung after a USB flash or has a shaky supply | sensor serial log: "BLE advertising as 'CaravanSensor'"? | briefly cut the sensor's power, check USB cable and power supply; the display then pairs by itself |
| Display shows "encryption failed", sensor reports "unknown device rejected" | the sensor is already paired with another display (e.g. after replacing the display) | press the **BOOT button** on the sensor (5-minute pairing window), then the display pairs anew |
| Wireless update is rejected | not approved, expired, another update running, wrong path | reason in the response and the system log | approve again on the display and upload over the own access point |
| History shows "no data" | clock invalid or log empty | check the time | set the time via NTP or "Take time from phone" |

## Known limitations

- **No HTTPS.** The login runs in plain text, but only inside the own WPA2-encrypted access point;
  requests from other networks are rejected with `403`.
- **NVS is unencrypted.** Whoever physically has the device can read out the flash. The
  configuration password is stored as a salted hash, the Wi-Fi password in plain text.
- **Mopeka: accuracy.** The Mopeka works on the device with a real sensor. The measurement is
  accurate only to a few percent; rust or dirt on the bottle base can falsify it further. The
  transmit interval and the range in the gas locker depend on the installation.
- **Senso4s not yet tried with a real sensor.** Advertisement, service and characteristics come from the
  project `ksanislo/senso4s_ble` (Apache-2.0) and the description `NorbertRoller/Sensos4-BLE-ESP32`
  (no licence, so no code taken); the implementation is our own. At the first test check: is the
  sensor found in the list (manufacturer ID `0x09CC`, older devices `0x0059`), do percent and
  battery match the maker's app, do "Read from sensor", "Write to sensor" and "Zeroing" work, does the
  sensor require pairing for them, and in which byte order is the address in the advertisement (the
  source leaves this open, both are accepted).
- **The condensation warning needs a BME280.** With a BMP280 the humidity is missing;
  without it no dew point can be calculated and the warning deliberately stays silent.
  The estimated coldest interior surface (factor 0.3 in `Feuchte.h`) assumes a poorly
  insulated window; it is an estimate, not a measurement.
- **Shelly Gen1**: the conversion factor rests solely on the manufacturer's documentation
  and is not verified on any device. Only a Shelly Plus 1PM (Gen2) has been tried.
- **Charge control:** finding, assigning, the switch test and switching by state of charge run on the device. Emergency
  charge, full charge, cold block and departure are checked on a computer but not yet seen in real use.
- **Climate automation** has not been tried on a real air conditioner yet.
- **Door contact** is only provided for in the protocol; there is no evaluation.
- **Second water tank** (`fill2Percent`) is in the protocol but is filled by no sensor.
- **Wireless updates** are proven on the devices (display and sensor); how long the sensor update takes over BLE
  depends on the radio conditions and can only be measured on the device. After a failure following a confirmed
  start, USB remains the rescue path. With protocol versions 10 and 11 both devices had to be flashed once over USB; after version 11 the display must be
  paired with the sensor again (old bonds no longer apply).
- **Sun-based dimming** calculates with the fixed configured time zone (Central Europe with daylight saving); regions in other
  time zones are missing from the list. The deviation of the calculation is one to two minutes.
- **Not yet tried on the device:** the Senso4s gas sensor and the Victron connection over the VE.Direct cable. They
  are programmed and, as far as possible, checked on a computer, but may show errors or complications.
- **Fresh water:** The ultrasonic sensor runs stably and reliably with a foam collar about 40 mm high around the
  sensor.
- **Gas range** is based on measured consumption only after about a day of running; the history of the last 24 hours
  lives only in working memory and starts again after a restart.
- **Languages:** the display font has no ë, é and ï. Where a translation is missing, the German text appears.
- Developed and tested on **macOS**; other operating systems are untested.

## Security and maintenance

- **Web access only through the own AP.** Even level, telemetry and diagnostics are rejected
  from the external Wi-Fi. The STA connection serves only outgoing requests such as
  NTP and Shelly. Administration is additionally password protected.
- **Fail-closed.** The protection acts before routing: an API route added later is
  protected automatically instead of being accidentally open.
- **Brute-force limit.** After five wrong logins the login is temporarily
  blocked (`429`); a wrong password returns `401`. Login is done through a **form page**
  (`/api/login`) with a session cookie (`HttpOnly`, `SameSite=Strict`, 30 minutes without activity). HTTP Basic remains valid for
  scripts.
- **Origin check (CSRF).** Writing requests and the login must carry the origin of the AP address;
  all other names are rejected. Tested in `test_origin`.
- **AP and web configuration separated.** The own access point always starts. Without a locally
  set configuration password the web administration is locked while the
  level page stays reachable. If the display does not come up, administration remains
  reachable as a rescue path through the access point's Wi-Fi password.
- **BLE is encrypted and bonded, but without a passkey ("Just Works").** Eavesdropping gets nobody anywhere. An *active*
  attacker who interferes at exactly the first pairing could pose as the display. Against that the sensor accepts a new
  device only while it is not paired anywhere yet, or for five minutes after a press of the BOOT button. The device shows
  sensor values, no payment data; the firmware stays protected by its signature.
- **Factory reset** erases the display completely and, with an existing
  BLE connection, also sends the sensor the erase command for its three namespaces. If the
  sensor is offline it keeps its settings. The measurement data on the card stays.
- **Backup excerpt** through `/api/backup` as JSON; no automatic import.
- **Flash encryption and secure boot are deliberately not enabled**; eFuses are
  untouched.

---

## Notes on use

- **Provided without warranty.** This project is a home build. It replaces no safety device: do not rely
  on the display alone for gas, battery, condensation and fresh water, and check wiring and fusing
  (battery, gas system, 12 V network) yourself. Work on the gas system and the on-board electrics belongs in
  competent hands.
- **Your own keys and passwords.** When rebuilding, create an update key of your own (section "Build it yourself"), set a
  configuration password and change the access point's Wi-Fi password. BLE pairing needs no passkey (see above), so there is no BLE secret in the source.
- **Trademarks.** Waveshare, Victron, Shelly, Mopeka, Senso4s, JBD, Adafruit, SparkFun, Espressif, Knaus and other names mentioned are
  trademarks of their respective owners and serve here only to describe compatibility. The project is not
  affiliated with these manufacturers.
- **Third-party libraries** are fetched by PlatformIO on the first build; they apply under their own licences.

---

## Release and web flasher

**Install without a development environment.** For every release GitHub Actions builds both firmwares from this repo's
source and publishes them as a **web flasher** on GitHub Pages (`https://r3ape.github.io/smart-caravan/`). There you pick
sensor or display, connect the device over USB and click "Install". This needs Chrome or Edge on a computer (Web Serial).
The web flasher installs **only the files stored there** and offers no file upload. For the display the boot image is included.

- **Wi-Fi password:** there is no fixed default password. On its very first start each display generates its own, ten
  easy-to-read characters from the hardware random generator, and stores it. It is shown in the setup wizard under "Wi-Fi"
  and in the "Change AP name / password" dialog, where you can also replace it with your own. Reinstalling keeps it;
  "erase" in the web flasher or a factory reset generates a new one on the next start.
- **Updates afterwards** go through the display's wireless update (step 13). It accepts only packages (`.scu`) signed with
  the project's key; the public key is embedded in `OtaPublicKey.h`. Whoever wants to build their own firmware creates a key
  of their own (section "Build it yourself") and builds both devices themselves.
- **Limit:** over USB any file can be written to a device if one talks to the chip directly. Signing protects the wireless
  path, not access at the USB port. Secure boot would be irreversible and is not enabled.

**For the repo's maintainer – publishing a release:**

1. Raise the versions in `sensor-esp/include/Version.h` and `display-esp-next/include/Version.h`, extend the change history,
   merge to `main`.
2. Set and push a tag, e.g. `git tag v1.48.0 && git push origin v1.48.0`. The `Release` workflow
   (`.github/workflows/release.yml`) builds both firmwares (the display build takes long: IDF and Arduino are built from
   source), creates a GitHub release with the raw firmware files and `SHA256SUMS`, and updates the web flasher.
3. Sign the wireless-update package **locally** from the raw firmware file of the release and attach it to the release.
   The signing key (`.ota-private/`) never lives in GitHub.

The `CI` workflow runs the host tests and builds the sensor firmware on every push to `main`. The display firmware is built
only in the release workflow. Locally the web flasher can be assembled from the build results with
`python3 scripts/build_site.py site`.

**License:** MIT (see `LICENSE`).

## Change history

The versions of the last days (details in the [Cockpit README](../display-esp-next/README.en.md)):

| Version | Content |
|---|---|
| Cockpit 2.7.0, Sensor 1.21.0 (pre-release) | charge control through its own Shelly plug, climate automation over infrared, manual Shelly assignment, arrow buttons for scrolling, charging warnings, "Off-grid" switch |
| Cockpit 2.3.x, Sensor 1.21.0 (pre-releases) | warning list with acknowledging, departure checklist, CO2 sensor (optional), infrared remote, test mode, warnings to the app over Bluetooth; no more Wi-Fi "sign in" window |
| Cockpit 2.2.5, Sensor 1.20.9 | A single DS18B20 is detected and kept. Before, the sensor always read "outside" and "awning", took the empty second slot for a broken cable, forgot the probe and searched again every 10 seconds: it only flashed up briefly in the assignment dialog. Now a single probe counts as "outside", "awning" stays empty, and an assignment is only required with several probes. An assigned probe that is missing from the bus is still an error. The display is unchanged, its version number just counts along |
| Cockpit 2.2.4, Sensor 1.20.8 | Victron solar charger: the energy page shows the charge stage (bulk, absorption, float, storage, equalise, fault, start, off; fault in red, "--" without a connection). The sensor now passes on all stages (storage, equalise, fault and start used to arrive as "active" only). `GET /api/telemetry` gains `solar.state_id` (number 0 to 8, see [HANDY-PROTOKOLL.md](HANDY-PROTOKOLL.md)); `solar.state` stays as German text |
| Cockpit 2.2.3, Sensor 1.20.7 | JBD BMS with login: a BMS with new firmware (e.g. DGJBD 4.x) stays silent until you have logged in like the JBD app; the sensor now does that itself (factory password 123123, one automatic retry), a password of your own is entered in the BMS dialog (command `0x14`); new "Bericht" button with services, values and the course of the login; cause code "login refused". Victron: single faulty records no longer set the charger offline, the sensor listens every 9 instead of every 18 seconds, offline only counts after 3 minutes; the assignment dialog no longer shows "PV nan V"; the status list names the reason instead of "not reachable". Only the VE.Direct cable provides the panel voltage |
| Cockpit 2.2.0, Sensor 1.20.2 | phone access over Bluetooth: the display offers the service, the app pairs with a code shown on the display and can then do the same as the web interface (except wireless update); new: time, altitude, brightness and dimming can also be set from the app (`/api/time`, `/api/config/altitude`, `/api/config/dimming`); the settings page "Wi-Fi" is now called "Wi-Fi and phone"; the setup wizard has a step for pairing the phone app; new protocol [HANDY-PROTOKOLL.md](HANDY-PROTOKOLL.md) (German); the display now keeps up to 8 Bluetooth pairings (sensor and phones). Tried on the device with a self-built app |
| Cockpit 2.1.0, Sensor 1.20.2 | air pressure as a tab in the history (display and web interface, converted to sea level when the altitude is set); vacation mode also counts water and gas since the start of the trip; wireless update with a combined package (one file for sensor and display, sensor first, then display) |
| Cockpit 2.0.3, Sensor 1.20.2 | BMS and Victron: the sensor picks the write mode of the BMS request from the BMS's capabilities (it always used "without response" before; a BMS that only supports "with response" connected but never answered). Victron BLE recognises solar charger records regardless of the product ID. When pairing, the display now names the reason if no data arrives |
| Cockpit 2.0.2, Sensor 1.20.1 | web interface: the module list under "Sensors / Modules" is shown (the call was missing), new card "Inside at the display" (sensor on/off, variant, BME280/BMP280 detection, live values); the sensor box's water measurement tolerates single bad readings (lower limit 30 instead of 40 mm; if the sensor only delivers values outside the measuring range, e.g. with a full tank, it stays online and the tank counts as full: 100 % with the note "Dead zone: level counts as full"; offline only without any reply); every module checks its values for plausibility, on a violation the module status gives the reason and the displays show "--" (new card "Module status" in the web interface); the humidity warning gives the dew-point margin in "degrees"; docs: foam collar for the water sensor |
| Cockpit 2.0.1 | setup sub-pages in the new look (header with a round back button, cards, larger buttons; compact in landscape, one swipeable column in portrait); diagnostics with state capsules; switched-off modules (solar, shore power, battery current) disappear from the overview and the energy page; the "Live data" hint sits at the bottom right edge in landscape |
| Cockpit 2.0.0 | new interface on the display and in the web interface: floating navigation bar with icons, overview with battery, water and gas shapes in one card, indoor climate as a table with weather trend, redesigned Leveling, Water & Gas, Energy, History and Setup pages (tiles instead of a list) and setup wizard; "Start trip" now asks for the electricity price first; web interface with the navigation at the bottom and an icon on every card; the "Classic" option is gone |
| Cockpit 1.58.1 | the stack of the main task is enlarged from 8 to 16 KB: it was tight while the interface is built, and depending on the stored state the display could get stuck in a restart loop |
| Cockpit 1.58.0 | settings reorganised like on a phone (a list with eight rows and sub-pages, "< Back"); approximate altitude at the top right of the indoor climate card |
| Cockpit 1.57.0 | weather trend from the air pressure in words, altitude above sea level can be set (sea-level pressure), humidity under inside 1 and per sensor in the climate overview, pressure in the data log (column `pressure_hpa`) |
| Cockpit 1.56.0 | climate overview when tapping the indoor climate card (instead of going straight to the history); more compact sensors page, narrower factory-reset button; second indoor sensor (BME280/BMP280) on the display's I²C connector, selectable: sensor box only, average of both or display sensor only; the chip is detected automatically |
| Cockpit 1.55.1 | without a microSD card the display used to search every ~12 seconds (freezing the interface for 1 to 2 seconds each time). It now searches only at start and briefly afterwards; new button "Search for SD card again" under Settings → System. If a running card drops out, the interval between attempts grows up to 5 minutes |
| Cockpit 1.55.0 | web interface in the new look: light and dark (follows the phone), glass header bar, round switches, buttons at least 48 pixels, press feedback; applies to configuration, level and login |
| Cockpit 1.54.0 | interface in the new look (calm greys, clear accent colours, generous rounding, fine borders, press feedback); all buttons at least 48 pixels tall; wizard with its own "Temperature probes" step; electricity price can also be changed under Settings → Energy |
| Cockpit 1.53.1 | the web interface sets the page's language attribute to match the chosen language |
| Cockpit 1.50.0 | the second temperature probe is called either "Inside 2" (default) or "Awning": choose it in the "Assign temperature probes" window on the display and in the web configuration (Display section); applies after a restart |
| Cockpit 1.49.0 | the access point's Wi-Fi password is random per device instead of a fixed `change-me`; shown in the wizard and the AP dialog |
| Cockpit 1.48.0, sensor 1.18.0 | BLE pairing without a fixed passkey ("Just Works", protocol 11); new displays pair only after the BOOT button on the sensor |
| Cockpit 1.47.2 | Login works in the captive-portal window (origin check knows the portal names) |
| Cockpit 1.47.0, sensor 1.17.2 | Wireless update in full screen with progress, login by form and session cookie, languages English and Dutch |
| Cockpit 1.46.0, sensor 1.17.0 | History in the background (no more freezing), sensor OTA in windows with an offset (protocol 10), reason for a rejected upload |
| Cockpit 1.45.1 | Dimming by sun position with a region instead of coordinates, fixed grid of the settings row |
| Cockpit 1.45.0 | Boot image in portrait, dimming by sun position (without internet) |
| Cockpit 1.44.x | Setup wizard in portrait, reception bars instead of dBm |
| Cockpit 1.43.x | Orientation landscape / portrait (90°, 180°, 270°), all pages and dialogs in portrait |
| Cockpit 1.42.4 | Remaining gas range from the actual consumption of the last 24 hours |
| Cockpit 1.42.1 – 1.42.3 | Gas bottle with range on "Water & Gas", overview card with a large gas value |
| Cockpit 1.42.0, sensor 1.16.0, protocol 9 | Selectable gas source: off, scale (HX711) or Mopeka Pro (radio) |
| Sensor 1.16.1 | Orientation calculation: roll decoupled, zero point as the new reference |
| Cockpit 1.51.0, sensor 1.19.0 | Fourth gas source: Senso4s (radio, passive from the advertisement; configuration and zeroing by a short connection); protocol unchanged (11) |
| Cockpit 1.45.1 | The classic display UI is removed from the repository; the Cockpit is the only display firmware |

---

## Further documentation

| File | Content |
|---|---|
| [display-esp-next/README.en.md](../display-esp-next/README.en.md) | Display ESP, Cockpit UI: pages, portrait, gas, building and flashing |
| [display-esp-next/docs/GERAET.en.md](../display-esp-next/docs/GERAET.en.md) | Display ESP in detail: hardware, pins, LVGL, web interface, interfaces |
| [sensor-esp/README.en.md](../sensor-esp/README.en.md) | Sensor ESP in detail: sensors, pins, measurements, BLE |
| [tests/README.en.md](../tests/README.en.md) | Host tests that run on the PC |
| [sensor-esp/schaltplan.svg](../sensor-esp/schaltplan.svg) | Circuit diagram for the sensors |
