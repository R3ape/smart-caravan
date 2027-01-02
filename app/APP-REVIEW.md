# Hinweise für die Prüfung bei Apple

Den englischen Text beim Hochladen in App Store Connect unter *App Review Information → Notes* einfügen.
Adresse der Datenschutzerklärung (nach dem Push):
`https://github.com/R3ape/smart-caravan/blob/main/app/DATENSCHUTZ.md`

## Notes

Caravan Cockpit is the companion app for a self-built caravan display (ESP32) that shows water, gas, battery,
temperatures and warnings. Without that hardware the app cannot show real values.

**Please use the demo mode:** on the first screen tap "View demo" (German: "Demo ansehen"), below
the connection buttons. All tabs, settings and warnings then work with sample data. No account is needed.

**Background mode "bluetooth-central":** optional and off by default (Setup → background warnings). When the
user turns it on, the app stays connected to the paired caravan display to report warnings such as frost, high
CO2 or a charger that stopped charging.

**Local network:** used only to talk to the display on its own Wi-Fi.
