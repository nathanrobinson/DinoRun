#pragma once

#if !defined(PLATFORM_NATIVE)

#include <cstdint>

namespace drivers::esp32 {

/**
 * @class AmoledTouchDriver
 * @brief Auto-detecting I2C capacitive touch reader for Waveshare ESP32-S3-Touch-AMOLED-1.8.
 *
 * Supports both hardware revisions:
 *   - V1: FocalTech FT3168 (I2C 0x38)
 *   - V2: Hynitron CST820 (I2C 0x15)
 *
 * Maps physical panel coordinates (368x448) into logical engine coordinates
 * accounting for display rotation and logical-to-physical scaling.
 */
class AmoledTouchDriver {
public:
    enum class ControllerType : uint8_t {
        None = 0,
        FT3168,
        CST820
    };

    bool init(uint16_t logicalW, uint16_t logicalH,
              uint16_t physicalW, uint16_t physicalH,
              int rotation);

    /**
     * @brief Poll touch hardware and return current state in logical coordinates.
     * @return true if a finger is currently touching the screen.
     */
    bool read(int16_t& outLogicalX, int16_t& outLogicalY);

    ControllerType getControllerType() const { return controller_; }

private:
    ControllerType controller_ = ControllerType::None;
    uint16_t logicalW_  = 184;
    uint16_t logicalH_  = 224;
    uint16_t physicalW_ = 368;
    uint16_t physicalH_ = 448;
    int rotation_       = 0;

    bool readFt3168(uint16_t& rawX, uint16_t& rawY);
    bool readCst820(uint16_t& rawX, uint16_t& rawY);
    void mapToLogical(uint16_t rawX, uint16_t rawY, int16_t& outX, int16_t& outY) const;
};

} // namespace drivers::esp32

#endif // !PLATFORM_NATIVE
