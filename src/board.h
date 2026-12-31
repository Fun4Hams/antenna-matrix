// SPDX-License-Identifier: GPL-3.0-or-later
// The pins. For another board or a PCB of your own, change them here.
// -1 is "not connected".
#pragma once

#if defined(BOARD_WAVESHARE_8DI_8DO)
// Waveshare ESP32-S3-ETH-8DI-8DO, with or without PoE. DI1 to DI8 are the PTT
// inputs. The outputs DO1 to DO8 are on an I2C expander (TCA9554); they are
// the TX inhibits.
#define INHIBIT_EXPANDER
constexpr int RS485_TX = 17, RS485_RX = 18, RS485_DE = 21;
constexpr int PTT_PIN[] = {4, 5, 6, 7, 8, 9, 10, 11};
constexpr int EXPANDER_SDA = 42, EXPANDER_SCL = 41, EXPANDER_ADDRESS = 0x20;
constexpr int ETH_CS = 16, ETH_MOSI = 13, ETH_SCK = 15, ETH_MISO = 14, ETH_INT = 12, ETH_RST = 39;

#elif CONFIG_IDF_TARGET_ESP32S3
// ESP32-S3-DevKitC-1 and the like. Not used: 0, 3, 45, 46 (start mode), 19, 20
// (USB), 26 to 37 (flash and PSRAM), 43, 44 (serial port), 38 and 48 (LED).
constexpr int RS485_TX = 17, RS485_RX = 18, RS485_DE = 21;
constexpr int PTT_PIN[] = {4, 5, 6, 7, 8, 9, 15, 16};
constexpr int ETH_CS = 10, ETH_MOSI = 11, ETH_SCK = 12, ETH_MISO = 13, ETH_INT = 14, ETH_RST = -1;
#ifdef USE_ETHERNET
constexpr int INHIBIT_PIN[] = {1, 2, 39, 40, 41, 42, 47, -1};
#else
constexpr int INHIBIT_PIN[] = {1, 2, 39, 40, 41, 42, 47, 14};
#endif

#elif CONFIG_IDF_TARGET_ESP32
// ESP32 DevKitC and the like, with a WROOM module (on a WROVER, 16 and 17
// belong to the PSRAM). Not used: 0, 2, 5, 12, 15 (start mode; 5 only for
// Ethernet), 6 to 11 (flash), 1, 3 (serial port).
constexpr int RS485_TX = 17, RS485_RX = 16, RS485_DE = 22;
constexpr int PTT_PIN[] = {32, 33, 25, 26, 27, 14, 13, 4};
constexpr int ETH_CS = 5, ETH_MOSI = 23, ETH_SCK = 18, ETH_MISO = 19, ETH_INT = 34, ETH_RST = -1;
#ifdef USE_ETHERNET
constexpr int INHIBIT_PIN[] = {21, -1, -1, -1, -1, -1, -1, -1};
#else
constexpr int INHIBIT_PIN[] = {21, 19, 18, 23, -1, -1, -1, -1};
#endif

#else
#error "No pins for this chip yet, add them here"
#endif

constexpr int BOOT_BUTTON = 0;
