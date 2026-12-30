# Sensor ESP — measurement node of the Smart Caravan system

[Deutsch](README.md) · **English**

Acquisition unit of the [Smart Caravan system](../docs/HANDBUCH.en.md). This device reads all
sensors and third-party devices, checks the values for plausibility and sends them once per
second over Bluetooth to the [display ESP](../display-esp-next/README.en.md).

**Firmware 1.20.9** · BLE protocol version 11

> **This device has no Wi-Fi and no user interface.** It can only be reached over
> Bluetooth. All settings arrive as a command from the display. For flashing
> and diagnostics there is the serial interface over USB.

---

## Contents

- [Hardware](#hardware)
- [Build environment](#build-environment)
- [Framework and libraries](#framework-and-libraries)
- [Pin assignment](#pin-assignment)
- [Connected devices](#connected-devices)
- [Measurements](#measurements)
- [Plausibility check and validity](#plausibility-check-and-validity)
- [BLE connection to the display](#ble-connection-to-the-display)
- [Transmitted data](#transmitted-data)
- [Storing settings](#storing-settings)
- [Flashing](#flashing)
- [Diagnostics](#diagnostics)
- [Failure behaviour](#failure-behaviour)
- [Known limitations and open points](#known-limitations-and-open-points)

---

## Hardware

| | |
|---|---|
| Chip | classic **ESP32** (ESP32-D0WD-V3, revision 3.1) |
| Flash | 4 MB |
| PlatformIO board | `esp32dev` |
| USB interface | CP2102 or CH340, depending on the board |
| Serial diagnostics | 115200 baud |

> **Do not confuse it with the display ESP.** The display ESP is an ESP32-**S3** with an
> integrated USB interface. On macOS the sensor shows up as
> `/dev/cu.usbserial…`, the display as `/dev/cu.usbmodem…`.

## Build environment

There is exactly **one** environment: **`esp32dev`**.

```bash
cd sensor-esp
pio run -e esp32dev              # build
pio run -e esp32dev -t upload    # flash
pio device monitor -b 115200     # follow the diagnostic output
```

| | |
|---|---|
| Platform | `espressif32 @ 6.6.0` |
| Arduino core | 2.0.14 |
| Partition table | `min_spiffs.csv` (PlatformIO's standard table, not in the project) |
| Core debug output | switched off (`CORE_DEBUG_LEVEL=0`) |

Current usage: about **33 %** of the program area, roughly 37 KB of RAM: plenty of headroom.

## Framework and libraries

| Library | Version | Purpose |
|---|---|---|
| `h2zero/NimBLE-Arduino` | **1.4.3** | Bluetooth: server towards the display, client towards the BMS |
| `adafruit/Adafruit BNO055` | 1.6.4 | orientation sensor BNO055 |
| `sparkfun/SparkFun BNO080 Cortex Based IMU` | 1.1.12 | orientation sensor BNO08x (SHTP) |
| `adafruit/Adafruit Unified Sensor` | 1.1.15 | base layer for the Adafruit drivers |
| `adafruit/Adafruit BusIO` | 1.17.4 | I²C/SPI base layer |
| `adafruit/Adafruit BME280 Library` | 2.3.0 | climate sensor with humidity |
| `adafruit/Adafruit BMP280 Library` | 2.6.8 | climate sensor without humidity |
| `paulstoffregen/OneWire` | 2.3.8 | OneWire bus |
| `milesburton/DallasTemperature` | 3.11.0 | DS18B20 |
| Wire, SPI, Preferences | core | I²C, settings storage |

> **Caution when working on BLE:** the display uses **NimBLE 2.5.1**, a different
> major version with a deviating API. Example code from one project cannot be taken over
> unchanged into the other.

## Pin assignment

All data comes from [`include/Config.h`](include/Config.h).

| Function | GPIO | Interface | Note |
|---|---|---|---|
| I²C SDA | **21** | I²C | BNO055 and climate sensor shared |
| I²C SCL | **22** | I²C | |
| Water tank RX | **16** | UART2 | TX of the A02YYUW goes here |
| Water tank TX | **17** | UART2 | optional, for mode selection |
| OneWire | **27** | OneWire | DS18B20, **4.7 kΩ to 3.3 V required** |
| VE.Direct RX | **26** | UART1 | **receive only**, TX is not assigned |
| HX711 DT | **34** | GPIO | data input; GPIO 34 is **input only** |
| HX711 SCK | **32** | GPIO | clock output |

### UART assignment

| UART | Use | Baud rate | Format |
|---|---|---|---|
| **UART0** | serial diagnostics over USB | 115200 | 8N1 |
| **UART1** | VE.Direct from the Victron controller | **19200** | 8N1, receive only |
| **UART2** | A02YYUW ultrasonic sensor | **9600** | 8N1 |

> ### ⚠️ Electrical notes
>
> - **ESP32 inputs do not tolerate 5 V.** All signals must have 3.3 V levels. A
>   5 V output needs a level shifter.
> - **Common ground** between ESP32, sensors, BMS and solar charger is mandatory.
> - **VE.Direct** is not RS232 but 3.3 V logic. Use only the intended cable.
> - **GPIO 34 is input only** and has no internal pull-up.
> - **Switch the power off before any change to the wiring.**

### Circuit diagram

![Circuit diagram of the sensor ESP with power supply, I²C bus, OneWire, ultrasonic sensor, VE.Direct and HX711](schaltplan.svg)

The drawing comes from this project and matches the table above.

## Connected devices

### I²C devices

| Device | Address | Measures | Status |
|---|---|---|---|
| **BNO055** or **BNO08x** | `0x28`/`0x29` or `0x4A`/`0x4B` | vehicle tilt | implemented, sampled every 200 ms; the chip is detected automatically at start |
| **BME280** or **BMP280** | `0x76` or `0x77` | indoor temperature and air pressure; humidity **only with the BME280** | implemented, every 3000 ms |

> **The sensor itself decides which chip is fitted.** At start it reads
> register `0xD0` at both usual addresses: `0x60` is a BME280, `0x58` a BMP280.
> It then starts the matching driver and reports the finding over the serial
> interface.
>
> This is no gimmick: **HW-611 boards are sold as BME280 but mostly carry
> a BMP280.** The Adafruit BME280 library checks the ID and then refuses to
> start; without this distinction there would be no *temperature* either, although the BMP280 does
> deliver it.
>
> With the BMP280 the humidity stays `NAN`, explicitly "not present". A 0 would be
> a measured value and thus a lie.
>
> Measurement is done in **forced mode** (`MODE_FORCED`). The library default would be
> continuous running with 16× oversampling; that noticeably heats the chip itself and made
> it read about 1 °C too warm.

> **The label lies here too.** Modules printed "GY-BNO055" often carry
> a **BNO08x** (BNO080/BNO085/BNO086): a different manufacturer, a different protocol.
> It can be recognised beyond doubt by the address (`0x4A`/`0x4B` instead of `0x28`/`0x29`) and
> by the fact that it **knows no registers at all**: every register query returns the same value,
> because in truth you always read the head of the same SHTP packet.
>
> Two pitfalls, both experienced on the device:
>
> 1. **The solder bridges on the module have to be right.** Ours was set at the factory to a
>    non-I²C mode in which the data pin is an *actively driving* output;
>    that killed the whole bus, also for the climate sensor. A single wrongly
>    configured chip takes everything down.
> 2. **Do not address the BNO08x with register queries.** It gets out of step and
>    can not be started afterwards. The bus scan therefore recognises it by the address alone.
>
> The SparkFun library is used; the one from Adafruit could not be started with this chip,
> although the transfer demonstrably worked flawlessly.

The **mounting orientation** is taught on the display in two steps: first record the resting
reference, then lift the front part with the jockey wheel slightly and measure again after about
4 seconds. The direction is recognised from as little as 0.3°, provided the
measurement noise is small enough; the interface shows the movement and the required threshold.
If the vehicle cannot be moved enough, an axis marked on the sensor
(`+X`, `-X`, `+Y`, `-Y`, `+Z`, `-Z`) that points to the drawbar can be chosen instead.
That requires a correspondingly aligned mounting. With an arbitrarily
rotated sensor the movement measurement is more accurate. Failed attempts do not change the
stored mounting orientation. After successful teaching, zero the level on a
horizontal surface. Mounting orientation and zero point survive restarts.
If after teaching both front/back and left/right are reversed,
**"Reverse both"** in the teaching dialog turns the stored directions by 180°.
Then set the zero point again; the jockey wheel does not have to be moved for that.

**Calculation of the orientation** ([`include/LageRechnung.h`](include/LageRechnung.h), host test `test_lagerechnung`):
from the settled gravity vector and the three vehicle axes. Pitch is `atan2(g·forward, √(g·right² + g·up²))`,
roll is `atan2(g·right, −g·up)`. The earlier formula `asin(g·right)` made the roll value shrink with the
pitch angle (factor cos(pitch)); at small angles that went unnoticed. The **zero point**
is no longer subtracted as an angle but resets the vertical (`nullup`); the taught
longitudinal direction stays. A previously stored angle offset no longer applies: after the update
set the zero point **once more**.
With the **BNO055** the tilt value comes from the accelerometer in mode
`ACCONLY`, with short smoothing for the display. Gyro/magnetometer fusion
is no longer used for the stationary level. The BNO08x still uses
its gravity report.

### OneWire

| Device | Connection | Status |
|---|---|---|
| **DS18B20** (2 units) | GPIO 27 | implemented, every 5000 ms |

*OneWire is a bus on which several sensors hang on a single data line. Every
sensor has a fixed, worldwide unique ROM address.*

Which sensor is "outside" and which is "awning" depends on its ROM address and is assigned
**on the display** (Settings → Sensors → Assign temperature sensors). The
assignment is stored in the sensor's memory (`dsOut`, `dsAwn`) and survives restarts.

> The order on the bus is **not** suitable for this: it can change on restart and
> would swap the sensors without anyone noticing. If no address is assigned,
> it is used as a fallback so that values appear at all; the sensor then reports itself
> explicitly as "not assigned".

The assignment dialog shows the live reading next to each address: take one sensor in your
hand, the rising value is the one. While it is open, the sensor measures every 900 ms instead of
every 5000 ms; otherwise the response to hand warmth would take up to 6.5 seconds.

### Fresh-water tank

| | |
|---|---|
| Sensor | **A02YYUW**, ultrasonic, measures the distance to the water surface |
| Connection | UART2, 9600 baud |
| Frame | 4 bytes: header byte `0xFF`, two data bytes, checksum |
| Checksum | sum of the first three bytes, lowest 8 bits |
| Valid range | 30 to 3000 mm (the module's blind zone starts below) |
| Mounting tip | With a foam collar about 40 mm high around the sensor it runs stably and reliably |
| Timeout | without a valid frame the sensor counts as offline after 5 s |

From the distance the firmware calculates the level in litres and percent using the stored values
for "empty", "full" and capacity.

### JBD battery management

| | |
|---|---|
| Connection | **BLE, the sensor ESP is the client** |
| Service UUID | `0000ff00-0000-1000-8000-00805f9b34fb` |
| Polling interval | 3000 ms |
| Offline after | 15000 ms without a valid response |
| Address | stored in NVS under `bmsAddr` |

Assignment is done through the BLE search on the display, not through a hard-coded
address. Deliberately **no** device-specific MAC is stored in the source.

### Victron solar

Two ways that complement each other:

| Way | Connection | Peculiarity |
|---|---|---|
| **Instant Readout** | BLE, **passive listening** | encrypted, key required |
| **VE.Direct** | UART1, 19200 baud, receive only | plain-text protocol, no key needed |

On the BLE way the sensor does **not** connect but listens to the advertisements. These are
AES-encrypted; the 32-digit hexadecimal key is in the VictronConnect app under
*Product info → Instant readout details → Encryption data*. Decryption uses `mbedtls`.

Which source takes priority is set by command `0x0A` (stored under `vicPrio`).

### Gas level: scale, Mopeka or Senso4s

The gas source is **selectable**: *Off*, *Scale* (HX711, below), *Mopeka Pro* (radio) or *Senso4s* (radio). You choose
on the display (Setup → Sensors → Gas) or in the web interface; the sensor remembers the
choice (`gasSrc`). The sensor ESP converts both sources to the same values (percent,
kilograms, valid yes/no, age); the display knows only those.

| | |
|---|---|
| Component | **Mopeka Pro** (ultrasonic under the bottle), radio only, no wiring |
| Reception | **passive**: the sensor listens to the advertisements, there is neither connection nor pairing |
| Recognition | manufacturer ID `0x0059`, 10 bytes of payload, hardware ID `0x03`, `0x06`, `0x08` or `0x0C`; others are rejected |
| Selection | on the display from the list of Mopeka sensors in range (MAC, reception); only the chosen one is evaluated (`mopMac`) |
| Filter | measurement quality 0 and 1 is discarded, then median over 5 values |
| Timeout | 30 minutes without a valid packet → "no data" instead of an old value |
| Calibration | height at **empty** and **full** (`mopEmp`, `mopFull`), by button from the current measurement; percent and kilograms follow from that and the fill weight (`gasCap`) |
| Code | [`include/MopekaDecode.h`](include/MopekaDecode.h), no Arduino dependency; host test `tests/host/test_mopeka.cpp` |

The decoding follows the ESPHome component `mopeka_pro_check`. The **temperature** enters the
height formula as the **raw value** (°C + 40), not in °C; with °C the height at 20 °C would be
about a third wrong. The measurement is accurate only to **a few percent** and becomes less accurate
through rust or dirt on the bottle base. Unverified: the meaning of bit 7 in the temperature byte
(it is only masked out) and bytes 5 to 9 (acceleration, MAC part).

The Mopeka shares the radio scan with BMS and Victron (one common passive scan); if
the gas module is set to Mopeka and a sensor is chosen, the scan also runs without Victron.
In demo mode the Mopeka value runs through as a simulation (triangle 8 to 100 %); in
normal operation that is off.

#### Senso4s (radio)

| | |
|---|---|
| Component | **Senso4s** (BASIC or PLUS), gas bottle scale with radio; calculates percent itself |
| Reception | **passive**: level, battery, usage and warnings are in the advertisement (sent every 500 ms, measured anew every 15 minutes). Manufacturer ID `0x09CC` (older devices `0x0059`), then 12 bytes: byte 0 model and usage, byte 1 level (0 to 100, otherwise `0xFF` zeroing missing, `0xFE` battery empty, `0xFC` setup error, `0xF1…0xF7` start-up warning), byte 4 battery in percent, bytes 6 to 11 address |
| Ambiguous ID | `0x0059` is Nordic's chip ID and counts only if the name is `SENSO4S` or all fields fit **and** the address in the packet matches the sender address |
| Selection | on the display from the list of Senso4s in range (MAC, reception); only the chosen one counts (`senMac`) |
| Connection | only for command `0x12`: read the configuration (`…7083…`: empty weight and gas capacity in 1/100 kg, usage), write it (read back after writing) and zeroing (`…7086…`: write `0x01`, reply `0x00` = success). A **separate short task** connects; the main task (VE.Direct, telemetry) is never stopped. It waits for a heard advertisement (at most one minute old) |
| Validity | advertisement older than 20 minutes: "no data" |
| Value ranges | empty weight 3 to 45 kg, gas capacity 0.5 to 30 kg, usage 1 to 5 (Caravanning only on the PLUS); the sensor checks them too |
| Code | [`include/Senso4sDecode.h`](include/Senso4sDecode.h) (evaluation, telegrams and state, no Arduino dependency; host test `tests/host/test_senso4s.cpp`), [`src/Senso4s.cpp`](src/Senso4s.cpp) (radio) |

Only **one** device can be connected to the Senso4s at a time; while the sensor ESP is connected
(seconds), the Senso4s does not broadcast and the maker's app cannot reach it. The protocol comes from
the project `ksanislo/senso4s_ble` (Apache-2.0, Home Assistant integration) and the description
`NorbertRoller/Sensos4-BLE-ESP32`; the latter's code is not used (no licence), the code here is
our own. **Unchecked** (no sensor at hand): the byte order of the address in the advertisement (the
source leaves it open, both are accepted), whether writing and zeroing require pairing, and the
sensor's address type. The sensor ESP does not set the measurement start (`…7087…`) because it has no clock; whether the
Senso4s calculates correctly without it is open. In demo mode the value runs through as a simulation.

### Gas scale (HX711)

| | |
|---|---|
| Component | **HX711** with a load cell |
| Connection | DT → GPIO 34, SCK → GPIO 32 |
| Sampling | every 2000 ms |
| Status | implemented; in use on the device |

The scale is switched on and off through the **module mask on the display** (`MOD_GAS`), no
longer in the source: otherwise retrofitting would require a rebuild. The values in `Config.h` are
only initial values; in operation those set on the display and stored in NVS apply
(`gasOff`, `gasScale`, `gasTare`, `gasCap`).

**Calibration is done on the display:** tare when empty (`0x07`), enter bottle data (`0x08`),
then place a known weight on it and report its kilograms (`0x0D`). That yields
the factor "raw values per kilogram". The sensor aborts if the HX711 does not respond, the
reference weight is below 0.5 kg or the raw value hardly differs from the tare.

> The factor is sent along in the telemetry (`gasScale`) so that the display can
> **prove** success instead of claiming it. The kilogram value alone would not do: it
> is clamped to 0 for a negative remainder, so a successful calibration with a weight
> below the bottle's tare weight would look like a failure.

## Measurements

| Area | Values | Source |
|---|---|---|
| Orientation | pitch angle, roll angle (raw and zero-corrected), ramp height in mm, vehicle dimensions | BNO055 |
| Indoor climate | temperature, air pressure; humidity only with the BME280 | BME280/BMP280 |
| Outdoor climate | outside temperature, awning temperature | DS18B20 |
| Water | litres, percent, measured distance in mm | A02YYUW |
| Battery | voltage, state of charge, current, power, temperature, cell voltage min/max/difference, cell count, charge cycles | JBD BMS |
| Solar | power, current, PV voltage, battery voltage, state of charge | Victron |
| Gas | percent, kilograms; raw value and calibration factor (scale) or height, temperature, sensor battery, quality, reception (Mopeka) | HX711 or Mopeka Pro |
| Diagnostics | free memory of the sensor, firmware version | internal |

**Calculated values:** ramp height in millimetres from tilt and vehicle dimensions; level in
litres and percent from distance and tank dimensions; battery power from voltage and current;
cell difference from minimum and maximum; gas percent from weight, bottle tare and fill weight.

## Plausibility check and validity

Every sensor keeps a state of its own with a timestamp. That is the difference between
"the value is zero" and "nothing is coming": in the second case the display shows `--` instead of an
invented zero.

| Check | Effect |
|---|---|
| A02YYUW checksum | a faulty frame is discarded; it does not count as a sign of life from the sensor |
| A02YYUW range | distances outside 30…3000 mm count as implausible. Single frames are discarded; if only frames below 30 mm (blind zone) keep coming, the module stays online and the tank counts as full (100 %, the display shows the note "Dead zone: level counts as full"); for values above 3000 mm there is no level and the display shows "Distance above 3000 mm" |
| A02YYUW timeout | only after 5 s without a frame with a correct checksum → offline |
| BMS timeout | 15 s without a response → offline |
| Victron timeout | 15 s without an advertisement → offline |
| I²C detection | chips not found are reported as offline |

The state travels as an **`online` bit field** in every telemetry packet:

| Bit | Meaning |
|---|---|
| `1 << 0` | JBD BMS |
| `1 << 1` | Victron |
| `1 << 2` | fresh-water tank |
| `1 << 3` | BNO055 |
| `1 << 4` | climate sensor (BME280/BMP280) |
| `1 << 5` | DS18B20 |

## BLE connection to the display

The sensor is the **server (peripheral)**, the display is the client.

| | |
|---|---|
| BLE name | **`CaravanSensor`** |
| Service UUID | `5ca7ab00-0001-4b00-8b00-000000000001` |
| Send interval | **1 packet per second** |
| Protocol version | 11 (`CARAVAN_BLE_VERSION`) |
| Encryption | LE Secure Connections with bonding, **without a passkey** ("Just Works"); new displays only after the **BOOT button** (5 minutes) or while nothing is paired |

| Characteristic | UUID (suffix) | Access | Content |
|---|---|---|---|
| Telemetry | `-0002-` | read + notify | all measurements |
| Calibration | `-0003-` | read + write | tank and vehicle dimensions |
| Command | `-0004-` | write | control commands |
| Device search | `-0005-` | read + notify | result of the BLE search |
| OTA data | `-0006-` | encrypted write, also without response | signed firmware blocks (operation 5: with offset) |
| OTA status | `-0007-` | encrypted read | progress and errors |
| Gas | `-0008-` | encrypted read + notify | gas report (`BleGasReport`, 36 bytes): source, flags, level, Mopeka height, temperature, battery, quality |

If the display drops the connection, the sensor restarts advertising by itself.

> **The sensor is also a client**, namely towards the JBD BMS. Both roles run
> in the same BLE stack. Keep that in mind when changing global BLE settings: they
> affect both roles.

The shared contract is in [`include/BleLink.h`](include/BleLink.h); this file must be
**byte-for-byte identical** in both projects. `tools/check_blelink.py` checks that on every
build.

## Transmitted data

The telemetry is a **packed binary structure** of 180 bytes, not JSON; only that way does it fit
into a single notify packet. Layout (shortened, complete in `BleLink.h`):

```c
struct BleTelemetry {
  uint8_t version;      // protocol version, currently 11
  uint8_t flags;        // simulation mode, charge direction, …
  uint8_t online;       // which sensor delivers (bit field, see above)
  uint8_t solarState;   // 0 offline, 1 bulk, 2 absorption, 3 float
  float pitchMm, rollMm, rawPitchDeg, rawRollDeg, pitchDeg, rollDeg;
  float vehicleLengthMm, vehicleWidthMm;
  float insideC, outsideC, awningC, humidity, pressure;
  float waterLiters, waterPercent, waterDistanceMm, fill2Percent;
  float batteryV, batterySoc, batteryA, batteryPower, batteryTemp;
  float cellMin, cellMax, cellDiff;
  uint16_t batteryCycles;  uint8_t cellCount;  uint8_t reservedB;
  float solarW, solarA, solarPvV, solarBattV;
  float gasPercent, gasKg;
  float reserved0, reserved1;   // CAUTION: NOT free, see below
  float gasRaw;                 // HX711 raw value, also without calibration
  float gasScale;               // raw values per kg; 0 or 1 = not calibrated
  float levelLearnDeg;          // proof of the taught mounting orientation
  float sensorFreeKb;      // free memory of the sensor, diagnostics
  char  firmware[12];
  uint16_t levelLearnRevision; // reply counter of the calibration
  uint8_t levelLearnState, levelLearnReserved;
  float levelMotionDeg, levelRequiredDeg;
};
```

The structure is **180 bytes** and therefore fits into a single notify at MTU 185.

> **`reserved0` and `reserved1` are NOT free, despite their name.** Since
> protocol version 3 they carry the remaining and total capacity of the battery in ampere-hours for the
> remaining-runtime estimate. The name stayed only so that the order of the fields
> remains unchanged. Whoever uses them for something new destroys the remaining-runtime display.

**Actually without function** are `fill2Percent` (a second level sensor) and
`reservedB`. They are provided for but filled by no sensor.

**State bits in `flags`:**

| Bit | Meaning | Status |
|---|---|---|
| `1 << 0` | simulation mode | implemented |
| `1 << 1` | gas value known | implemented |
| `1 << 2` / `1 << 3` | door open / door state known | **only prepared**: set only in simulation mode, there is no door contact |
| `1 << 4` / `1 << 5` | battery charging / discharging | implemented |
| `1 << 6` | second level known | **reserve** |
| `1 << 7` | gas weight in kg known | implemented with a valid HX711 measurement |

**Simulation mode:** command `0x02` can generate invented, plausible values
to test the interface without connected sensors. The bit `BLE_FLAG_SIMULATION` is
set in that case, so that it stays recognisable that these are not real measurements.

## Storing settings

Everything lives in **NVS**, spread over **three** namespaces:

| Namespace | Content |
|---|---|
| `caravan` | `bmsAddr`, `vicAddr`, `vicKey`, `vicPrio`, `modMask`, `demo`, `gasOff`, `gasScale`, `gasTare`, `gasCap`, `gasSrc`, `mopMac`, `senMac`, `mopEmp`, `mopFull`, `dsOut`, `dsAwn` |
| `level-zero` | zero point (`nullup`, plus `x`/`y` for display only), mounting orientation (`achsen`) and vehicle dimensions (`length`, `width`) |
| `tank-cal` | tank dimensions: `empty`, `full`, `capacity` |

The values in `Config.h` are only **defaults for first operation**. As soon as something has been
set through the display, the stored value applies.

The optional, unversioned file `include/Secrets.h` can pre-set address and key of the
Victron controller; a template is included as `Secrets.example.h`. It is not necessary;
both can also be entered on the display.

## Flashing

```bash
cd sensor-esp
pio run -e esp32dev -t upload --upload-port /dev/cu.usbserial-0001
```

Flash this OTA-capable version **once over USB**. After that the sensor accepts
signed firmware blocks over the existing, encrypted BLE connection from the
display. It still builds **no Wi-Fi**. During the transfer it keeps its radio free (no scan,
no BMS polling) and accepts a data packet only if its offset joins exactly to the previous
state; the display reads the state and resumes at gaps. From version 1.17.0 (protocol 10)
**the sensor also has to be updated once over USB** for this. Signature and SHA-256 checksum
are verified in the sensor itself; the new image lands in the inactive app slot.
The sensor confirms the new image after successful initialisation; if it crashes
before that, the bootloader can fall back to the previous image. For errors
after a confirmed start USB remains the rescue path.

If the board cannot be reached, hold the **BOOT** button when the process starts.

## Diagnostics

The serial interface (115200 baud) outputs plain text at start and in operation:

```bash
pio device monitor -b 115200
```

Among other things: I²C chips found, state of BMS and Victron, results of the
BLE search, connection and disconnection messages of the display, error messages of the
plausibility check.

At start it also says whether anything responds on the I²C bus; if the chips are missing (set-up without sensors, swapped SDA/SCL), it says
"NOTHING responds", and tilt and indoor climate stay empty. After flashing "BLE advertising as 'CaravanSensor'" appears
as soon as the sensor is visible to the display. If it is still not found, briefly cutting the power helps; also check the USB cable
and the power supply.

In addition the sensor reports its **free memory** (`sensorFreeKb`) and its
**firmware version** in every telemetry packet; both are visible on the display under `/api/system`.

## Failure behaviour

| Case | Behaviour |
|---|---|
| Sensor does not respond | the affected value is reported offline, the rest keeps running |
| Implausible measurement | frame is discarded, last valid value stays, then timeout |
| BMS not reachable | reconnection attempts; after 15 s it counts as offline |
| Display drops the connection | advertising restarts, measurement continues unchanged |
| Module switched off on the display | the sensor is no longer polled at all |

A single failed sensor therefore **never** takes down the whole device.

## Known limitations and open points

| Point | State |
|---|---|
| **Mopeka Pro** | checked on the computer and **tried on the device with a real sensor** |
| **Senso4s** | built and checked on the computer, **not yet tried with a real sensor** (advertisement, connection for configuration and zeroing, pairing and address type open) |
| **Wireless update of the sensor** | proven over BLE on the device (protocol 10, windows with offset); the duration depends on the radio |
| **Door contact** | prepared in the protocol, **not implemented** |
| **Second level** | `fill2Percent` is in the protocol, filled by no sensor |
| **Humidity** | only with a BME280; a BMP280 has no humidity sensor |
| **Pairing without a passkey** | "Just Works": encrypted, but an active attacker at the very first pairing would not be noticed; new displays pair only after the BOOT button (5 minutes) |
| **Library** | `Adafruit BMP280 Library` is additionally included so that both chips work |

---

## Related documentation

- [Overall system and getting-started guide](../docs/HANDBUCH.en.md)
- [Display ESP](../display-esp-next/README.en.md)
- [Circuit diagram of the sensors](schaltplan.svg)
