#if !defined(PLATFORM_NATIVE)

#include "drivers/esp32/AmoledTouchDriver.h"
#include "drivers/esp32/BoardHardware.h"
#include "board/WaveshareAmoled18Pins.h"

#include <Arduino.h>
#include <Wire.h>
#include <core/Log.h>

namespace drivers::esp32 {

namespace pins = board::waveshare_amoled_18;
namespace logging = pixelroot32::core::logging;

namespace {

volatile bool gTouchIrqFlag = false;

void IRAM_ATTR onTouchInterrupt() {
    gTouchIrqFlag = true;
}

bool i2cProbe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

bool i2cReadBytes(uint8_t addr, uint8_t reg, uint8_t* dst, uint8_t len) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    const uint8_t received = Wire.requestFrom(addr, len);
    if (received != len) {
        while (Wire.available()) {
            Wire.read();
        }
        return false;
    }
    for (uint8_t i = 0; i < len; ++i) {
        dst[i] = static_cast<uint8_t>(Wire.read());
    }
    return true;
}

} // namespace

bool AmoledTouchDriver::init(uint16_t logicalW, uint16_t logicalH,
                             uint16_t physicalW, uint16_t physicalH,
                             int rotation) {
    logicalW_  = logicalW;
    logicalH_  = logicalH;
    physicalW_ = physicalW;
    physicalH_ = physicalH;
    rotation_  = ((rotation % 4) + 4) % 4;

    BoardHardware::init();

    pinMode(pins::kTouchInt, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(pins::kTouchInt), onTouchInterrupt, FALLING);

    if (i2cProbe(pins::kFt3168I2cAddr)) {
        controller_ = ControllerType::FT3168;
        logging::log("[AmoledTouchDriver] Detected FT3168 (0x38)");
        return true;
    }

    if (i2cProbe(pins::kCst820I2cAddr)) {
        controller_ = ControllerType::CST820;
        logging::log("[AmoledTouchDriver] Detected CST820 (0x15)");
        return true;
    }

    controller_ = ControllerType::None;
    logging::log(logging::LogLevel::Warning, "[AmoledTouchDriver] No touch controller detected on I2C");
    return false;
}

bool AmoledTouchDriver::readFt3168(uint16_t& rawX, uint16_t& rawY) {
    uint8_t buf[5] = {0};
    // Registers 0x02..0x06: TD_STATUS, TOUCH1_XH, TOUCH1_XL, TOUCH1_YH, TOUCH1_YL
    if (!i2cReadBytes(pins::kFt3168I2cAddr, 0x02, buf, sizeof(buf))) {
        return false;
    }
    const uint8_t points = buf[0] & 0x0F;
    if (points == 0 || points > 5) {
        return false;
    }
    rawX = static_cast<uint16_t>(((buf[1] & 0x0F) << 8) | buf[2]);
    rawY = static_cast<uint16_t>(((buf[3] & 0x0F) << 8) | buf[4]);
    return true;
}

bool AmoledTouchDriver::readCst820(uint16_t& rawX, uint16_t& rawY) {
    uint8_t buf[7] = {0};
    // Registers 0x00..0x06: Reserved, Gesture, FingerNum, XposH, XposL, YposH, YposL
    if (!i2cReadBytes(pins::kCst820I2cAddr, 0x00, buf, sizeof(buf))) {
        return false;
    }
    const uint8_t fingerNum = buf[2] & 0x0F;
    if (fingerNum == 0 || buf[2] == 0xFF) {
        return false;
    }
    rawX = static_cast<uint16_t>(((buf[3] & 0x0F) << 8) | buf[4]);
    rawY = static_cast<uint16_t>(((buf[5] & 0x0F) << 8) | buf[6]);
    return true;
}

void AmoledTouchDriver::mapToLogical(uint16_t rawX, uint16_t rawY, int16_t& outX, int16_t& outY) const {
    const int panelW = static_cast<int>(pins::kPanelWidth);
    const int panelH = static_cast<int>(pins::kPanelHeight);

    int rx = static_cast<int>(rawX);
    int ry = static_cast<int>(rawY);

    switch (rotation_) {
    case 1: // 90 deg CW (matches AmoledDisplaySurface rotation 1)
        rx = static_cast<int>(rawY);
        ry = (panelW - 1) - static_cast<int>(rawX);
        break;
    case 2: // 180 deg
        rx = (panelW - 1) - static_cast<int>(rawX);
        ry = (panelH - 1) - static_cast<int>(rawY);
        break;
    case 3: // 270 deg CW
        rx = (panelH - 1) - static_cast<int>(rawY);
        ry = static_cast<int>(rawX);
        break;
    default:
        break;
    }

    if (rx < 0) rx = 0;
    if (ry < 0) ry = 0;
    if (rx >= physicalW_) rx = physicalW_ - 1;
    if (ry >= physicalH_) ry = physicalH_ - 1;

    int lx = (rx * logicalW_) / physicalW_;
    int ly = (ry * logicalH_) / physicalH_;

    if (lx < 0) lx = 0;
    if (ly < 0) ly = 0;
    if (lx >= logicalW_) lx = logicalW_ - 1;
    if (ly >= logicalH_) ly = logicalH_ - 1;

    outX = static_cast<int16_t>(lx);
    outY = static_cast<int16_t>(ly);
}

bool AmoledTouchDriver::read(int16_t& outLogicalX, int16_t& outLogicalY) {
    if (controller_ == ControllerType::None) {
        return false;
    }

    uint16_t rawX = 0;
    uint16_t rawY = 0;
    bool pressed = false;

    if (controller_ == ControllerType::FT3168) {
        pressed = readFt3168(rawX, rawY);
    } else if (controller_ == ControllerType::CST820) {
        pressed = readCst820(rawX, rawY);
    }

    if (!pressed) {
        return false;
    }

    gTouchIrqFlag = false;
    mapToLogical(rawX, rawY, outLogicalX, outLogicalY);
    return true;
}

} // namespace drivers::esp32

#endif // !PLATFORM_NATIVE
