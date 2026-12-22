#pragma once

#include <Arduino.h>

#if __has_include("Secrets.h")
#include "Secrets.h"
#else
#define CARAVAN_AP_SSID "CaravanCockpit"
// Kein festes Standardpasswort: leer = das Display erzeugt beim ersten Start ein
// eigenes (siehe ApPassword.h, deviceApPassword() in main.cpp).
#define CARAVAN_AP_PASSWORD ""
#define EXTERNAL_WIFI_SSID ""
#define EXTERNAL_WIFI_PASSWORD ""
#define SHELLY_HOST ""
#endif

namespace config {
// Waveshare ESP32-S3-Touch-LCD-7B: 1024x600 (Ersatz fuer das defekte 800x480-7").
constexpr uint16_t LCD_WIDTH = 1024;
constexpr uint16_t LCD_HEIGHT = 600;
constexpr uint8_t I2C_SDA = 8;
constexpr uint8_t I2C_SCL = 9;
constexpr uint8_t TOUCH_INT = 4;
constexpr uint8_t GT911_ADDRESS = 0x5D;
// IO-Erweiterung des 7B (CH32V003-basiert, NICHT der CH422G des alten 7"): I2C 0x24
// mit Register-Protokoll. Register 0x02=Modus (Bitmaske Ein/Ausgang), 0x03=Ausgang
// (Bitmaske Pegel), 0x05=PWM (Backlight-Dimmen moeglich), 0x04=Eingang, 0x06=ADC.
constexpr uint8_t IO_EXT_ADDRESS = 0x24;
constexpr uint8_t IO_EXT_REG_MODE = 0x02;
constexpr uint8_t IO_EXT_REG_OUTPUT = 0x03;
constexpr uint8_t IO_EXT_REG_INPUT = 0x04;
constexpr uint8_t IO_EXT_REG_PWM = 0x05;
// Logische Pin-Belegung an der IO-Erweiterung (identisch zum alten 7").
constexpr uint8_t EXIO_TOUCH_RESET = 1;
constexpr uint8_t EXIO_BACKLIGHT = 2;
constexpr uint8_t EXIO_LCD_RESET = 3;
constexpr uint8_t EXIO_SD_CS = 4;
constexpr uint8_t EXIO_USB_SELECT = 5;
// microSD ueber FSPI. CS liegt an der IO-Erweiterung (EXIO_SD_CS), nicht an einem GPIO.
// Die SD-Bibliothek bekommt daher einen unbenutzten Dummy-CS-Pin; der echte
// CS wird ueber board.setSdSelected() am Expander gehalten.
constexpr uint8_t SD_MOSI = 11;
constexpr uint8_t SD_SCK = 12;
constexpr uint8_t SD_MISO = 13;
constexpr int8_t SD_CS_DUMMY = 15;  // nicht verdrahtet; nur fuer die SD-Lib
constexpr uint32_t SD_SPI_HZ = 20000000;
}
