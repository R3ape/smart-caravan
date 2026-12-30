# Smart Caravan Cockpit – Display firmware 1.50.0

[Deutsch](README.md) · **English**

Operating and display firmware for the **Waveshare ESP32-S3-Touch-LCD-7B**, landscape or portrait. The sensor must match
version **1.17.x**: the BLE protocol is **10**, so after a change **both** devices have to be flashed. How the
devices work together is described in the [manual](../docs/HANDBUCH.en.md); hardware, pins and interfaces in the
[device documentation](docs/GERAET.en.md).

## Features

- **Selectable gas source (1.42.0):** *Off*, *Scale* (HX711) or *Mopeka Pro* (radio). You choose under
  Settings → Sensors → Gas; the choice is kept. With *Off* the gas tile disappears. The tile shows percent and
  kilograms; the sub-line says "Gas – Scale" or "Gas – Mopeka" and turns red at a low level and yellow when the sensor
  battery is weak. Tapping it opens the measurements (fill height, temperature, battery, quality, reception, age).
  The Mopeka settings offer the list of sensors in range, bottle types 5 and 11 kg, fill weight, height empty/full
  including "Set as EMPTY/FULL now", and the warning thresholds (level, sensor battery). **The display remembers the empty/full heights per bottle size** (5 and 11 kg):
  after a cylinder change, tapping "5 kg" or "11 kg" brings back the values last saved for that cylinder. Until something is
  learned, rough calculated starting values are shown (11 kg full measured on one cylinder, 5 kg only calculated; see
  `GasProfil.h`) – adjust them with "Set as FULL/EMPTY now". The web interface and
  `/api/telemetry` (`gas.source`, `gas.mopeka`, including `profiles`) carry the same values; new are `PUT /api/gas/source`,
  `PUT /api/gas/mopeka` and `POST /api/gas/mark`. Technical details are in the [sensor README](../sensor-esp/README.en.md).
- **Web interface in the new look (1.55.0):** The three pages (configuration, level, login) share one design layer: light and dark colours through `prefers-color-scheme` (follows the phone), a header bar with a light blur, round switches instead of checkboxes, fields and buttons at least 48 pixels tall, press feedback with `transform: scale(.97)`, and `prefers-reduced-motion` is respected. No external files, system fonts only. The blur is only on the header bar, not on the cards.
- **Interface in the new look (1.54.0):** All colours are named values in one block at the top of `KnausUi.cpp` (neutral greys, clear accent colours (green, blue, orange, red)). Cards and windows use radius 22, buttons 12, with fine 1-pixel borders. Every button is at least 48 pixels tall; cards, buttons and the navigation give way visibly within 150 ms through `pressFeedback()` (colour change only, no blur and no scaling, so the RGB display is not strained). Static surfaces are pre-blended and opaque; transparency is used only for the dimming behind windows.
- **Wizard with a temperature-probe step, electricity price in the settings (1.54.0):** The wizard has 12 steps; step 10 opens the probe assignment and shows live how many probes are found and whether "Outside" and "Inside 2"/"Awning" are assigned. Under Settings → Energy, "Change electricity price" sets the price (0.01 to 10.00 EUR/kWh) with a number field.
- **Reader selectable for Mopeka and Senso4s (1.53.0):** In the "Assign gas sensor" dialog (and in the web UI under Gas →
  "Read by") you choose whether the **sensor box** (default) or the **display** listens to the wireless gas sensors, depending on
  where reception is better. Both always broadcast their values; the display listens in short windows (2 s every 6 s) and uses the
  same decoders (`MopekaDecode.h` and `Senso4sDecode.h` are identical in both projects, checked by `tests/run.sh`). While the
  display reads, the sensor box no longer listens for the gas sensors. Empty/full heights, bottle size and the chosen sensor are
  kept on the display, so switching needs no new teaching. Senso4s configuration (read/write, zeroing) needs a connection and
  only works with the sensor box as reader. New: command `0x13` (`BLE_CMD_GAS_READER`), `PUT /api/gas/reader`, field
  `gas.reader` in `/api/telemetry`. **Not yet tried on the device.**
- **Fourth gas source *Senso4s* (1.51.0):** radio gas bottle scale whose level, battery and status the
  sensor ESP reads passively from the advertisement. It is chosen like the other sources; the selection list,
  empty weight, gas capacity, usage, "Read from sensor", "Write to sensor", "Zeroing" and the warning thresholds
  are in the "Gas: Senso4s" dialog (zeroing needs two taps within 8 seconds). The card warns on a low
  level, a weak or empty sensor battery and the warnings of the PLUS version. New in the web interface: the source
  *Senso4s (radio)* with the same values and buttons and `PUT /api/gas/senso4s` (`action` = `read`, `write`
  with `empty_kg`, `capacity_kg`, `usage`, or `zero`); `/api/telemetry` carries `gas.senso4s` with battery,
  status, warnings, configuration and the result of the last connection. **Not yet tried with a real sensor.**
- **Gas bottle on "Water & Gas" (from 1.42.1):** Next to the fresh-water tank the page shows a gas bottle
  with its level (red when low), kilograms, percent and the **remaining range in days**. The range is
  remaining gas divided by the **actual consumption**: the drop in the remaining amount over a sliding window of the
  last 24 hours (from 1.42.4; the time base is the uptime, the clock is not needed). Gas is used in bursts, so the
  window counts only gradually: below 6 hours the stored long-term mean applies (or the assumption of 0.4 kg/day),
  after that the two are blended, from 24 hours on only the window applies. The display names the basis: "(assumption)",
  "(long-term)", "(learning)" or "(last 24 h)". From every full day the consumption is taken into the long-term mean
  (it survives a restart, the history itself does not). Refilling or changing the bottle (level rises by more than
  0.5 kg) starts the window afresh. With *Gas off* the bottle disappears. The gas popup sits next to the
  navigation. Logic: [`GasVerbrauch.h`](include/GasVerbrauch.h), host test `test_gasverbrauch`.
- **Orientation landscape / portrait (from 1.43.0, complete from 1.44.0):** Under Setup → Display & brightness there are four
  buttons: Landscape, Portrait 90°, Landscape 180°, Portrait 270°. The choice applies after a restart (the driver fixes
  buffer and resolution at start; the restart happens by itself). Landscape remains the unchanged, proven path.
  In portrait (600 × 1024) LVGL renders into a buffer of its own, the driver rotates the changed regions into
  the two panel buffers, and the touch is rotated along (`Drehung.h`, host test `test_drehung`). All pages, all dialogs
  and the setup wizard are also usable in portrait. The pages take over the panels of the
  landscape UI and arrange them anew; wide dialogs (944 px) are wrapped group by group to 568 px,
  the wizard joins its hard-wrapped text lines back into paragraphs (`wizReflowHochkant`).
- **Reception bars (1.44.0):** In the lists of Wi-Fi networks, BLE devices and peripherals a four-bar display like on a
  phone replaces the dBm number (four from −55 dBm, three from −67, two from −78, one from −88;
  yellow at one bar). The gas detail shows four bars as well; in the other texts (system status, gas dialogs) a word (very good, good, medium, weak, no signal) replaces the dBm number. The web interface shows the same bars as characters.
- **Dimming by sun position (from 1.45.0):** Under Setup → Display & brightness, "Dim automatically" chooses between
  *Fixed times* (start, end) and *Sun position*. The sun position is calculated from date and place
  ([`Sonnenstand.h`](include/Sonnenstand.h), simplified NOAA formulas, one to two minutes of deviation), **without internet**.
  Instead of coordinates you pick a **region** from a list (from 1.45.1; 20 entries from northern Germany to southern Spain,
  default central Germany) and a lead time of 0 to 60 minutes: it dims from sunset plus lead time until
  sunrise minus lead time. The time zone alone is not enough, because it fixes only the longitude roughly, not the latitude
  and thus the day length. The hint line names today's times, or polar day or night accordingly. The
  offset to UTC comes from the configured time zone (Central Europe with daylight saving), so the list contains only
  regions within it. **A valid clock is required** (NTP or "Take time from phone"); without it the
  display stays bright and the line says so. Host test `test_sonnenstand`. Stored in the preferences (`dimSun`,
  `dimOrt` as list index, `dimOff`), and included in the backup excerpt `/api/backup`.
- **Boot image in portrait (1.45.0):** The boot screen has two images, `bootlogo.rgb565` (landscape) and
  `bootlogo_h.rgb565` (portrait: drawing on top, lettering below, common scale). Which one appears
  is decided by the orientation active at start. `tools/make_bootlogo.py` generates both, `tools/bootlogo_vorschau.py`
  turns them into a PNG for viewing; flashing is done with `uploadfs`. If the matching file is missing, the lettering appears.
- **Overview card "Water & Gas" (1.42.3):** Two identically built halves. At the top water (litres) and gas
  (kilograms) stand large side by side, below each the level in percent and the range in days. The sub-line of the
  gas half changes to "Gas - almost empty" (red) at a low level and to
  "Gas - battery" (yellow) when the sensor battery is weak. Tapping the gas half opens the measurements.
- **Orientation (sensor from 1.16.1):** Roll is calculated decoupled, the zero point resets the vertical.
  After the update set the zero point once more.

- The display overview follows the approved values concept: the fixed navigation on the left,
  date, time and system status at the top, below them a narrow connection line and four large cards for battery,
  water & gas, indoor climate and energy. The cards show real measurements and open their detail pages.
  With missing data dashes appear instead of seemingly valid zero values.
- The narrow value columns use short labels and a compact remaining time, so that text on the
  1024 × 600 panel does not run over card edges.
- The level has its own display page **Leveling** and is in the foreground on the
  web start page. Longitudinal and transverse axes, bubble level and correction direction show real
  sensor data; when there is no measurement dashes appear instead of invented values.
  A positive longitudinal value means "drawbar too high", a positive transverse value "right
  side too high"; the correction texts take this sensor convention into account.
- The vehicle top view in Leveling shows the drawbar at the bottom. The theme
  uses neutral anthracite and a few mint accents.
- The former awning temperature channel is called **Inside 2** in the interface.
  The BLE data structure stays unchanged.
- Energy shows solar, battery, shore power, Shelly current where available,
  daily consumption and a holiday consumption with start and stop buttons. The
  start date is shown only if the clock was valid at the start.
- The history offers **24 hours or 7 days** for temperature (Inside 1 and 2),
  water, solar, shore power and battery. The basis is CSV measurements on the
  microSD card and a valid clock. Earlier CSV files have no
  battery SoC column yet; that history starts only with this firmware.
  The evaluation runs **in the background** (own task, buffer for 24 h and 7 days, fresh for 90 s)
  and blocks neither display nor web interface; on first opening "Loading history …" is shown briefly,
  and the web interface then polls every 3 s. The lines are read with a fast parser instead of `sscanf`
  (`include/HistoryParse.h`, tested against the earlier evaluation); lines outside the window
  cost almost nothing. Before that, with seven days of log the device stood still for half a minute to a minute.
- The CSV logging writes type-safely and checks for complete
  writes. The SD start tries 8 MHz if needed and repeats failed
  mounts automatically.
- With no sensor connection, level, tank, battery and solar show
  no seemingly valid zero values; the leveling display reports missing data.
- Existing setup, sensor, network, security and OTA functions
  remain reachable through the display and `/konfig`. The web level is
  at `/` and `/waage`.
- **Sensor OTA (protocol 10):** The image is sent in windows of 12 packets **without individual acknowledgement**;
  every packet carries its offset in the image. Afterwards the display reads the sensor's state. If something is missing, the
  sensor does not accept later packets but reports its state, and the display resumes right there: a
  lost packet costs one window instead of the whole transfer (`include/OtaTransfer.h`, tested with a
  simulated sensor under packet loss, read errors and a full send queue). During the transfer
  the display requests a short connection interval and large packets, the sensor keeps its radio free
  (no scan, no BMS polling), and the display pauses Wi-Fi reconnection attempts. `/api/ota/status`
  shows `ble_sent`, `sensor_received` and `sensor_error`; the result (duration, repeated bytes) is in the
  serial log. An upload that is rejected names the **reason** (not approved, another update running,
  login, wrong path into the Wi-Fi, …) in the response and in the system log.

- **Wireless update in full screen (from 1.47.0):** As soon as "Allow wireless update" is pressed on the display, a
  full-screen page covers the interface: *ready* with instructions and the remaining time of the approval, then *receiving file*,
  *preparing update*, *updating sensor* or *updating display* with bar, percent and
  kilobytes, at the end *completed* (green, disappears after 8 seconds) or *failed* (red, with the reason,
  stays until "Close"). During upload and writing the interface also serves the display. "Cancel"
  withdraws the approval.
- **Login by form (from 1.47.0):** The browser dialog of HTTP Basic does not appear in the phone's captive-portal window.
  `/konfig` therefore shows a password page without login; after `POST /api/login` a
  session cookie applies (`HttpOnly`, `SameSite=Strict`, 30 minutes without activity, at most four sessions). A new
  password or "protection off" ends all sessions. Besides the AP address the origin check (CSRF) allows the fixed
  names of the captive-portal reachability probes (e.g. `captive.apple.com`), because the portal window loads the page
  under that name (from 1.47.2; before that "foreign origin" appeared there). HTTP Basic remains valid for scripts; the
  brute-force limit applies to both paths.
- **Per-device Wi-Fi password (since 1.49.0):** there is no fixed default password any more. On the first start without a stored
  password and without `CARAVAN_AP_PASSWORD` in `Secrets.h`, the display generates ten characters from `esp_random()`
  (lowercase letters and digits without `0 o 1 l`, 50 bits), stores them in NVS (`apPass`) and shows them in the setup wizard
  ("Wi-Fi" step) and in the "Change AP name / password" dialog. A password set by the user and the value from `Secrets.h`
  stay valid unchanged. The generation is a pure function in `include/ApPassword.h` (test: `tests/host/test_appassword.cpp`).
- **Languages German, English, Dutch (from 1.47.0):** You choose in the setup wizard (basic settings)
  or under Setup → Display & brightness → Language and in the web interface (card "Display"). The choice applies after
  a restart of the display, which follows automatically. The German text in the source is the key; the
  translations are in `i18n/*.py` and are turned into `src/I18nData.inc` and
  `src/WebI18nData.inc` by `tools/make_i18n.py` (the generated files are checked in, the build needs no Python). If a
  translation is missing, the German text stays. The interface font only knows umlauts and ß, so
  the translations must not contain ë, é or ï (`tests/host/test_i18n.cpp` checks that). The web interface loads
  `/i18n.js` with the dictionary of the chosen language; a translator replaces texts, placeholders and messages set
  later by scripts in the browser.

## Build and flash

In VS Code open the folder `display-esp-next` as a PlatformIO project of its own (environment `waveshare_7`;
`waveshare_7_knaus` is an alias and builds the same). The local package environment `.pio-core` belongs to this
project alone.

```bash
cd display-esp-next
pio run -e waveshare_7
pio run -e waveshare_7 -t upload --upload-port /dev/cu.usbmodemXXXX
```

The upload port depends on the computer (`ls /dev/cu.usbmodem*`) and can change after flashing. With a
USB flash of the four components NVS and LittleFS are kept; still, note down settings and calibration
beforehand.

The boot image lives in LittleFS and is generated and flashed once:

```bash
python3 tools/make_bootlogo.py
pio run -e waveshare_7 -t uploadfs
```

For wireless updates, allow an update for 15 minutes on the display under **Setup → Maintenance** and upload the signed
package (private key under `.ota-private/`, not in the repository) under `/konfig`.
Building never flashes display or sensor firmware automatically.

## Scope of verification

Version **2.2.4** builds for `waveshare_7` and `waveshare_7_knaus`; sensor 1.20.8 builds too. All host tests pass
(`./tests/run.sh`).

**Confirmed on the device:** all pages, dialogs and the wizard in portrait, gas bottle and range in demo mode,
reception bars, the boot image in portrait, the settings row for dimming by sun position, the history without
freezing, **wireless update of display and sensor** (protocol 10), the sensor connection after flashing and the **languages
English and Dutch**.

**Built and tested on the computer, not explicitly confirmed on the device:** pairing without a passkey (protocol 11, rule in
`test_pairing`: only at the first pairing or after the BOOT button on the sensor), re-pairing after a display replacement and, new in 2.1.0, the pressure tab in the history, the water and gas use in vacation mode (`test_verbrauch`) and the combined package for the wireless update (`test_otabundle`, layout in `OtaBundle.h`).

**Not verified:** the Senso4s with a real sensor and the gas range over several days in the caravan.
