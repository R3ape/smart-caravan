<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo-dark.png">
    <img src="docs/logo.png" alt="Smart Caravan" width="460">
  </picture>
</p>

# Smart Caravan

[Deutsch](README.md) · **English**

All the important values of your caravan on one touch screen: battery, solar, water, gas, temperature and the tilt
when you set it up. No cloud, no internet, no account.

> **New: phone app for Android and iPhone (iOS).** The values and settings are now available on your phone too. The **app guide** (with pictures) is in the folder [app](app/ANLEITUNG.md). The Android app is ready to download from the [Releases](https://github.com/R3ape/smart-caravan/releases) under "Handy-App"; for the iPhone the source code is in [app/ios](app/ios) to build yourself with Xcode. More under [Phone app](#phone-app).

---

## What can it do?

- **Everything at a glance:** battery, solar yield, mains power, fresh water, gas bottle with remaining amount and
  range, temperature and humidity inside and outside.
- **Gas, selectable:** in the settings you choose how the level is measured: with a **gas bottle scale** (HX711
  with load cell), a **Mopeka Pro sensor** or a **Senso4s** (both by radio). It shows percent, remaining amount
  in kilograms and the expected range.
- **Power and battery:** battery (JBD battery management), Victron solar charger (by Bluetooth or cable; the panel voltage is only available over the cable) and
  mains power through a Shelly plug.
- **Water and climate:** fresh-water level, two temperature probes (for example inside and awning), humidity
  and air pressure. From the air pressure the display shows a **weather trend** in words ("The weather is likely
  to improve / get worse") and, if you enter your altitude, the pressure at sea level as in the weather report.
  A second climate sensor can be connected directly to the display for "inside".
- **Levelling:** the display shows how much the caravan is tilted and by how many millimetres you have to raise
  which side.
- **Charge control** (optional, pre-release 2.7.2): switches the charger through its own Shelly plug according to the
  state of charge, with profiles, departure planning, emergency charge and cold block. [More](docs/HANDBUCH.en.md#charge-control)
- **Climate automation** (optional, pre-release 2.7.2): keeps your wanted temperature by operating the air conditioner
  over infrared. Not yet tried on a real unit. [More](docs/HANDBUCH.en.md#climate-automation)
- **Warnings:** for example for condensation (dew), low gas level or a weak sensor battery.
- **History:** the values are saved on a microSD card, so you can see the course of the day.
- **On your phone too:** the display creates its own Wi-Fi. Use it to read the values in a browser and to set
  everything up.
- **Convenient:** portrait or landscape, German, English and Dutch, a new look (dark mode on the phone too), the
  display dims at night to match the sun's position. New versions can be installed without a cable.

## How it is built

There are **two devices** that talk to each other over Bluetooth:

```mermaid
flowchart LR
    F["Sensors and devices<br/>water tank, gas, temperature,<br/>tilt, battery, solar"] --> S["<b>Sensor box</b><br/>collects the readings"]
    S -- Bluetooth --> D["<b>Display</b><br/>shows, saves, operates"]
    D -- own Wi-Fi --> H["Phone or laptop"]
```

- The **sensor box** (an ESP32) sits where the sensors are and collects the readings.
- The **display** (Waveshare 7 inch) hangs inside the caravan. It shows everything, saves the history and provides the Wi-Fi.

## What you need

**Always:**

| Part | Note |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-7B | the 7-inch display |
| ESP32 development board (`esp32dev`) | the sensor box |
| 5-volt power supply | for both devices, strong enough for the display |
| 2 USB data cables | for installing. Important: **data cables**, not charge-only cables |
| microSD card | only for the history, everything else runs without it |

**Depending on what you want to measure:** tilt sensor (BNO055 or BNO08x), climate sensor (BME280 or BMP280), two
temperature sensors (DS18B20), ultrasonic sensor for the water tank (A02YYUW), battery management (JBD), Victron solar
charger, Shelly plug for mains power, and for gas either a scale (HX711 with load cell), a Mopeka Pro sensor or a Senso4s.
For charge control a second Shelly plug (Gen2 or newer) for the charger only, for the climate automation an IR receiver
and an IR transmitter ([wiring](ANSCHLUSS.md), German).

The board and the enclosure parts for 3D printing are in the [`hardware/`](hardware/README.en.md) folder.

Which sensor goes to which connection is shown by the [circuit diagram](sensor-esp/schaltplan.svg) and the
[pin assignment](sensor-esp/README.en.md#pin-assignment).

> **Safety:** switch the power off before connecting anything. The ESP32 connections tolerate only **3.3 volts**.
> Work on the gas system and the on-board electrics belongs in competent hands.

## What has been tested?

Most of it runs on the real device. Some parts have not been tried yet or have known weaknesses. The honest status:

| Function | Status |
|---|---|
| Tilt and levelling, temperature and climate (including the DS18B20 temperature probes), battery (JBD), shore power (Shelly), history on the card, Wi-Fi and web interface, wireless update, pairing, languages, portrait and landscape, dimming by sun position | **Tried on the device** |
| Gas with scale (HX711) | **Tried on the device** |
| Fresh water (ultrasonic sensor) | **Tested on the device:** with a foam collar about 40 mm high around the sensor it runs stably and reliably |
| Second climate sensor on the display, weather trend and altitude | **Not tested yet** (the screens work, but no sensor is connected to the display yet; the trend needs hours of readings) |
| Gas with Mopeka sensor | **Tested on the device** (works). The measurement is accurate only to a few percent |
| Gas with Senso4s sensor | **Not tested yet** (the sensor is still missing). The evaluation is checked on a computer, the radio connection not on the device |
| Battery (JBD) with login | **Tried on the device** with a BMS with new firmware (DGJBD 4.4): the display logs in like the JBD app, factory password 123123; a password of your own is entered in the BMS dialog |
| Victron solar charger over Bluetooth | **Tried on the device** (power, current and battery voltage). The charger does not send the panel voltage over Bluetooth, it only comes over the cable |
| Victron solar charger over cable (VE.Direct) | **Not tested yet** |
| Charge control (2.7.2): finding and assigning the Shellys, switch test, switching by state of charge | **Tried on the device** |
| Charge control: emergency charge, full charge, cold block, departure, charging warnings | **Not yet seen in use** (checked on a computer) |
| Climate automation, CO2 sensor | **Not tested yet** |
| Door contact | **Prepared only**, no function |

Anything listed as "not tested yet" is programmed but may show errors or complications. Please report them.

## Guide

### 1. Connect the parts

Connect the sensors to the sensor box (see the circuit diagram), both devices not yet on power.

### 2. Install the firmware

This works directly in the browser, without installing any programs:

1. Open the **[web flasher](https://r3ape.github.io/smart-caravan/)** in **Chrome or Edge** on a computer.
2. Connect **only the sensor box** over USB, click **"Install"** at the sensor, choose the port and wait.
3. Unplug it, connect the **display** and click **"Install"** there. **With a new display**, hold the **BOOT** button while
   plugging it in and release it only when the progress bar is running.
4. For a used device choose **"Erase"** in the dialog, so no old settings are left.

If it does not connect, hold the device's **BOOT** button while plugging it in.

### 3. Switch on and set up

Power both devices. The display shows the boot image and then the **setup wizard**. It guides you through the rest:

- **Pair the sensor box:** in the "BLE devices" step start the search and choose `CaravanSensor`.
- **Connect your phone:** on the phone choose the Wi-Fi `CaravanCockpit`. The display shows the password in the
  "Wi-Fi" step. Then open `http://192.168.4.1` in the browser.
- **Set a password for the settings,** so that not everyone on the Wi-Fi can change something.
- **Set up the sensors:** the wizard asks which sensors are connected and lets you assign the temperature probes
  (outside, inside 2 or awning). You can change the electricity price later under Settings → Energy.

### 4. New versions

The web flasher installs the latest finished version. Install pre-releases such as 2.7.2 by wireless update with the
combined package `CaravanUpdate-….scu` from the releases.

New versions are on the [releases](https://github.com/R3ape/smart-caravan/releases) page. The easiest way is to install
them again with the web flasher. Without a cable use the **wireless update** (Setup → Maintenance → "Release wireless update"); the
display accepts only packages signed by the project's author.

## Phone app

The app shows the display's values in its own views (overview, level, energy, history) and sets every setting of
the display. It runs on Android and on the iPhone and speaks German, English and Dutch, depending on the phone's
language. The **[guide with pictures (German)](app/ANLEITUNG.md)** is in the `app` folder.

**Connection:** The app connects over **Bluetooth** (display with Cockpit 2.2.0 or later) without switching the
phone's Wi-Fi. You pair once with a six-digit code: on the display under Settings → Wi-Fi and phone (or in the setup
wizard), in the app under Setup (pair with Bluetooth). The display's Wi-Fi stays as a fallback, and only the
wireless update still goes over Wi-Fi. The **demo mode** shows every view with made-up values, even without a display.

| Phone | Status |
|---|---|
| Android (10 or later) | Ready to download in the [releases](https://github.com/R3ape/smart-caravan/releases) under "Handy-App"; it reports new versions of the app and the firmware. The Wi-Fi connection with settings and wireless update was **tried on a phone** (up to 1.3). Bluetooth and the settings in the app (from 1.4) are **not yet tried with a real display** |
| iPhone (iOS 17 or later) | The source code is in [app/ios](app/ios): build it yourself with Xcode; connecting automatically needs a paid Apple developer account. The **Bluetooth connection to a real display is tried on an iPhone** (version 1.5); the settings of version 1.6 are **not yet tried on the device** |

**Your own app or integration:** The protocol the app uses to talk to the display is described
([HANDY-PROTOKOLL.md](docs/HANDY-PROTOKOLL.md), German). Over Bluetooth everything the web interface can do is
adjustable, except the wireless update and the password.

## Something does not work?

| Problem | Solution |
|---|---|
| The web flasher shows no port | Try another **data cable**, hold **BOOT** while plugging in, use Chrome or Edge. A **new display** only shows up on the computer when **BOOT** is held while plugging in; use the connector marked "USB", not the one for power |
| Sensor: "Failed to initialize" in the web flasher | Hold **BOOT**, tap **EN** briefly and release it, keep holding **BOOT**, then click "Connect", pick the port and confirm "Install". Release **BOOT** only when the progress bar is running |
| The display does not find the sensor box | Does it have power? Not further than about 10 metres away? If it is already paired with another display, press the **BOOT** button on the sensor box (opens pairing for 5 minutes) |
| Forgot the Wi-Fi password | Look it up on the display under Setup → Wi-Fi and phone, or install again with "Erase" |
| The page does not load in the browser | Connected to the Wi-Fi `CaravanCockpit`? Type the address with `http://` (not `https://`) |

More help is in the [manual](docs/HANDBUCH.en.md#troubleshooting).

## Learn more

- **[Manual](docs/HANDBUCH.en.md):** all details, sensors, measurements, security, building it yourself and releases
- [Display in detail](display-esp-next/README.en.md) · [Sensor box in detail](sensor-esp/README.en.md)
- **Build it yourself** or make your own changes: [manual, section "Build it yourself"](docs/HANDBUCH.en.md#build-it-yourself-for-developers-and-rebuilds)

**License:** The software is under the MIT license, see [LICENSE](LICENSE). The board and enclosure in the [`hardware/`](hardware/README.en.md) folder are under CC BY-SA 4.0. Use is at your own risk; notes on this are in the
[manual](docs/HANDBUCH.en.md#notes-on-use).
