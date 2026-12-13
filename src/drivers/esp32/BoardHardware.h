#pragma once

#if !defined(PLATFORM_NATIVE)

#include <cstdint>

namespace drivers::esp32 {

/**
 * @brief Initializes shared I2C bus, AXP2101 PMU, and TCA9554 IO expander,
 *        enabling AMOLED power and releasing display/touch reset lines.
 */
class BoardHardware {
public:
    static bool init();

    // TCA9554 IO expander helpers
    static bool setExpanderPinMode(uint8_t pin, bool isOutput);
    static bool writeExpanderPin(uint8_t pin, bool high);
    static void resetDisplayAndTouch();

    // AXP2101 PMU telemetry
    static bool isPmuAvailable();
    static bool isUsbConnected();
    static bool isCharging();
    static bool isPowerButtonDown();
    static int getBatteryPercent();
    static uint16_t getBatteryVoltageMv();
};

} // namespace drivers::esp32

#endif // !PLATFORM_NATIVE
