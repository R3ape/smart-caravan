# Host tests

[Deutsch](README.md) · **English**

These tests run on the development computer, not on the ESP32. Wherever possible they
compile **the real project source** (or functions extracted verbatim from it) against a small
Arduino shim. That way they check what actually runs on the device, not a replica.

    ./tests/run.sh

## What is covered

| Test | Finding | Checks |
|---|---|---|
| `test_a03` / `test_a03_healthy` | A03 | Stale telemetry: a silent sensor goes offline; a healthy sensor does not flap |
| `test_a07` / `test_pos` | A07 | Scan-report limits (ASan) and the normal case |
| `test_a14` | A14 | JBD receive buffer (ASan) |
| `test_xss` | 1.3 | `sanitizeDeviceName`: control characters, UTF-8, length |
| `test_mac` | 2.3 | Strict MAC parser, 16 cases |
| `test_access` | 1.1 | Access rule against the route list extracted from `main.cpp` |
| `test_origin` | — | Origin check of the login and of writing requests: AP address and the fixed captive-portal names (captive.apple.com and others) allowed; foreign names, prefix/suffix tricks, https and `null` rejected |
| `test_cal` | 3.3 | Atomic acceptance of the calibration |
| `test_csv` | 8 | CSV backward compatibility (11, 13 and 15 columns). Also checks the LAST field, otherwise a column inserted in the middle goes unnoticed |
| `test_scan` | 4.4 | BMS/Victron decoupling, 7 module combinations |
| `test_feuchte` | — | Dew point, absolute humidity and condensation levels against table values; also checks that MISSING humidity does not warn |
| `test_mopeka` | — | Mopeka decoding against a hand-calculated packet, ESPHome formula with raw temperature, hardware IDs, quality filter, median, timeout, sensor selection |
| `test_lagerechnung` | — | Pitch and roll decoupled (including proof that the old `asin` formula deviates at 45° pitch), zero point as reference orientation, tripod orthogonal |
| `test_pairing` | — | Pairing rule of the sensor: always without a bond, with a bond only the known display or while the BOOT window is open; window expiry, millisecond overflow, button debouncing |
| `test_drehung` | — | Rotation arithmetic for portrait: points, regions, touch, pixel copy for all four orientations |
| `test_sonnenstand` | — | Sunrise and sunset from date and place against almanac values (Berlin, Munich, equator), polar day and night, night window across midnight |
| `test_historyparse` | — | Fast line parser of the measurement log against the earlier sscanf evaluation (20,000 random lines, broken, truncated, invalid lines, time-window boundaries) |
| `test_ota_transfer` | — | Sensor transfer in windows against a simulated sensor: packet loss up to 15 %, read errors, full send queue, connection drop, sensor error, implausible state; offset check of the sensor |
| `test_i18n` | — | Translation tables: sorted, same placeholders and line count in all languages, only characters the display font knows, fallback to German |
| `test_gasverbrauch` | — | Remaining gas range from the level history: window, blending below 24 h, refilling, counter overflow, long-term value |
| `gen2.py` + VE.Direct | A06 | Protocol-conformant blocks including checksum bytes 0x0A/0x0D |

Several tests extract their test candidates freshly from the source at run time
(`needsAuth`, `sanitizeDeviceName`, `parseMac`, the validators,
the route list). If the code changes, the test changes automatically with it.
