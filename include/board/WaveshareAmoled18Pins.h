/*
 * Hardware pin definitions and I2C addresses for the
 * Waveshare ESP32-S3-Touch-AMOLED-1.8 (V1: SH8601 + FT3168, V2: CO5300 + CST820).
 */
#pragma once

#include <cstdint>

namespace board::waveshare_amoled_18 {

// Physical panel dimensions (portrait orientation)
inline constexpr uint16_t kPanelWidth  = 368;
inline constexpr uint16_t kPanelHeight = 448;

// QSPI AMOLED display bus (SH8601 / CO5300)
inline constexpr int8_t kLcdCs    = 12;
inline constexpr int8_t kLcdSclk  = 11;
inline constexpr int8_t kLcdSdio0 = 4;
inline constexpr int8_t kLcdSdio1 = 5;
inline constexpr int8_t kLcdSdio2 = 6;
inline constexpr int8_t kLcdSdio3 = 7;
inline constexpr int32_t kLcdSpiFreqHz = 40000000;

#ifndef WAVESHARE_AMOLED_COL_OFFSET
#define WAVESHARE_AMOLED_COL_OFFSET 0
#endif

#ifndef WAVESHARE_AMOLED_ROW_OFFSET
#define WAVESHARE_AMOLED_ROW_OFFSET 0
#endif

// Shared I2C bus (TCA9554, AXP2101, Touch, RTC, IMU, Audio Codec)
inline constexpr int8_t kI2cSda = 15;
inline constexpr int8_t kI2cScl = 14;
inline constexpr uint32_t kI2cFreqHz = 400000;

// Capacitive touch controller
inline constexpr int8_t kTouchInt = 21;
inline constexpr uint8_t kFt3168I2cAddr = 0x38; // V1 hardware
inline constexpr uint8_t kCst820I2cAddr = 0x15; // V2 hardware

// TCA9554 I2C IO Expander
inline constexpr uint8_t kTca9554I2cAddr = 0x20;
inline constexpr uint8_t kExioLcdReset   = 0; // EXIO0: Display Reset (active low)
inline constexpr uint8_t kExioLcdPwrEn   = 1; // EXIO1: AMOLED Power Enable (active high)
inline constexpr uint8_t kExioTouchReset = 2; // EXIO2: Touch Reset (active low)

// AXP2101 PMU
inline constexpr uint8_t kAxp2101I2cAddr = 0x34;

// Auxiliary I2C devices
inline constexpr uint8_t kRtcPcf85063Addr = 0x51;
inline constexpr uint8_t kImuQmi8658Addr  = 0x6B;
inline constexpr uint8_t kCodecEs8311Addr = 0x18;

// ES8311 I2S audio codec pins (reserved for future ES8311 driver integration)
inline constexpr int8_t kI2sMclk = 16;
inline constexpr int8_t kI2sBclk = 9;
inline constexpr int8_t kI2sWs   = 45;
inline constexpr int8_t kI2sDout = 8;
inline constexpr int8_t kI2sDin  = 10;
inline constexpr int8_t kAudioPaEn = 46;

// MicroSD card (SDMMC 1-bit mode)
inline constexpr int8_t kSdClk = 2;
inline constexpr int8_t kSdCmd = 1;
inline constexpr int8_t kSdD0  = 3;

// On-board physical button (BOOT / GPIO0, active low)
inline constexpr int kBtnBoot = 0;

} // namespace board::waveshare_amoled_18
