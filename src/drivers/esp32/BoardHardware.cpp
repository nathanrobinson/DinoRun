#if !defined(PLATFORM_NATIVE)

#include "drivers/esp32/BoardHardware.h"
#include "board/WaveshareAmoled18Pins.h"

#include <Arduino.h>
#include <Wire.h>
#include <core/Log.h>

#define XPOWERS_CHIP_AXP2101
#include <XPowersLib.h>

namespace drivers::esp32 {

namespace pins = board::waveshare_amoled_18;
namespace logging = pixelroot32::core::logging;

namespace {

constexpr uint8_t kTcaRegInput  = 0x00;
constexpr uint8_t kTcaRegOutput = 0x01;
constexpr uint8_t kTcaRegConfig = 0x03;

bool gInitialized = false;
bool gTcaPresent  = false;
bool gPmuPresent  = false;
bool gPowerButtonIrqReady = false;
bool gPowerButtonDown = false;

uint8_t gTcaOutputShadow = 0x00;
uint8_t gTcaConfigShadow = 0xFF; // 1 = input, 0 = output

XPowersPMU gPmu;

bool writeTcaRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(pins::kTca9554I2cAddr);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool readTcaRegister(uint8_t reg, uint8_t& outValue) {
    Wire.beginTransmission(pins::kTca9554I2cAddr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom(pins::kTca9554I2cAddr, static_cast<uint8_t>(1)) != 1) {
        return false;
    }
    outValue = static_cast<uint8_t>(Wire.read());
    return true;
}

} // namespace

bool BoardHardware::init() {
    if (gInitialized) {
        return true;
    }

    Wire.begin(pins::kI2cSda, pins::kI2cScl, pins::kI2cFreqHz);

    // Probe and initialize AXP2101 PMU (preserve factory OTP rail voltages).
    gPmuPresent = gPmu.begin(Wire, pins::kAxp2101I2cAddr, pins::kI2cSda, pins::kI2cScl);
    if (gPmuPresent) {
        gPmu.disableTSPinMeasure();
        gPmu.enableBattDetection();
        gPmu.enableVbusVoltageMeasure();
        gPmu.enableBattVoltageMeasure();
        gPmu.enableSystemVoltageMeasure();
        gPmu.clearIrqStatus();
        gPowerButtonIrqReady = gPmu.enableIRQ(
            XPOWERS_AXP2101_PKEY_NEGATIVE_IRQ | XPOWERS_AXP2101_PKEY_POSITIVE_IRQ
        );
        if (!gPowerButtonIrqReady) {
            logging::log(logging::LogLevel::Warning, "[BoardHardware] PWR button IRQ setup failed");
        }
    }

    // Probe TCA9554 IO expander and configure display/touch control lines.
    uint8_t currentConfig = 0xFF;
    gTcaPresent = readTcaRegister(kTcaRegConfig, currentConfig);
    if (gTcaPresent) {
        gTcaConfigShadow = currentConfig;
        uint8_t currentOut = 0x00;
        if (readTcaRegister(kTcaRegOutput, currentOut)) {
            gTcaOutputShadow = currentOut;
        }
        resetDisplayAndTouch();
    }

    gInitialized = true;
    return true;
}

bool BoardHardware::setExpanderPinMode(uint8_t pin, bool isOutput) {
    if (!gTcaPresent || pin >= 8) {
        return false;
    }
    if (isOutput) {
        gTcaConfigShadow &= static_cast<uint8_t>(~(1U << pin));
    } else {
        gTcaConfigShadow |= static_cast<uint8_t>(1U << pin);
    }
    return writeTcaRegister(kTcaRegConfig, gTcaConfigShadow);
}

bool BoardHardware::writeExpanderPin(uint8_t pin, bool high) {
    if (!gTcaPresent || pin >= 8) {
        return false;
    }
    if (high) {
        gTcaOutputShadow |= static_cast<uint8_t>(1U << pin);
    } else {
        gTcaOutputShadow &= static_cast<uint8_t>(~(1U << pin));
    }
    return writeTcaRegister(kTcaRegOutput, gTcaOutputShadow);
}

void BoardHardware::resetDisplayAndTouch() {
    if (!gTcaPresent) {
        return;
    }

    // Configure EXIO0 (LCD_RST), EXIO1 (LCD_PWR_EN), EXIO2 (TP_RST) as outputs.
    setExpanderPinMode(pins::kExioLcdReset, true);
    setExpanderPinMode(pins::kExioLcdPwrEn, true);
    setExpanderPinMode(pins::kExioTouchReset, true);

    // Enable AMOLED panel power and assert active-low resets.
    writeExpanderPin(pins::kExioLcdPwrEn, true);
    writeExpanderPin(pins::kExioLcdReset, false);
    writeExpanderPin(pins::kExioTouchReset, false);
    delay(20);

    // Release resets and wait for SH8601/CO5300 & touch IC startup.
    writeExpanderPin(pins::kExioLcdReset, true);
    writeExpanderPin(pins::kExioTouchReset, true);
    delay(120);
}

bool BoardHardware::isPmuAvailable() {
    return gPmuPresent;
}

bool BoardHardware::isUsbConnected() {
    return gPmuPresent ? gPmu.isVbusIn() : true;
}

bool BoardHardware::isCharging() {
    return gPmuPresent ? gPmu.isCharging() : false;
}

bool BoardHardware::isPowerButtonDown() {
    if (!gPowerButtonIrqReady) {
        return false;
    }

    gPmu.getIrqStatus();
    const bool pressed = gPmu.isPekeyNegativeIrq();
    const bool released = gPmu.isPekeyPositiveIrq();
    if (pressed || released) {
        gPowerButtonDown = pressed && !released;
        gPmu.clearIrqStatus();
    }
    return gPowerButtonDown;
}

int BoardHardware::getBatteryPercent() {
    return gPmuPresent ? gPmu.getBatteryPercent() : -1;
}

uint16_t BoardHardware::getBatteryVoltageMv() {
    return gPmuPresent ? gPmu.getBattVoltage() : 0;
}

} // namespace drivers::esp32

#endif // !PLATFORM_NATIVE
