#pragma once

#if !defined(PLATFORM_NATIVE)

#include <graphics/BaseDrawSurface.h>
#include <cstdint>

class Arduino_DataBus;
class Arduino_OLED;

namespace drivers::esp32 {

/**
 * @class AmoledDisplaySurface
 * @brief PixelRoot32 DrawSurface implementation for the Waveshare ESP32-S3-Touch-AMOLED-1.8
 *        (368x448 QSPI SH8601 / CO5300 AMOLED panel) using Arduino_GFX.
 *
 * Maintains a fast RGB565 logical framebuffer (getPixelBuffer() supported for
 * engine transitions) and presents scaled/rotated 16-row strips over QSPI DMA.
 */
class AmoledDisplaySurface : public pixelroot32::graphics::BaseDrawSurface {
public:
    AmoledDisplaySurface();
    ~AmoledDisplaySurface() override;

    void init() override;
    void setRotation(uint16_t rot) override;
    void setDisplaySize(int w, int h) override;
    void setPhysicalSize(int w, int h) override;
    void clearBuffer() override;
    void sendBuffer() override;
    void setContrast(uint8_t level) override;

    uint16_t* getPixelBuffer() override { return frameBuffer_; }

    void drawPixel(int x, int y, uint16_t color) override;
    void drawLine(int x1, int y1, int x2, int y2, uint16_t color) override;
    void drawRectangle(int x, int y, int width, int height, uint16_t color) override;
    void drawFilledRectangle(int x, int y, int width, int height, uint16_t color) override;
    void drawCircle(int x, int y, int radius, uint16_t color) override;
    void drawFilledCircle(int x, int y, int radius, uint16_t color) override;
    void drawBitmap(int x, int y, int width, int height, const uint8_t* bitmap, uint16_t color) override;

private:
    static constexpr int kBlockRows = 16; // Even height for SH8601/CO5300 PASET alignment

    Arduino_DataBus* bus_  = nullptr;
    Arduino_OLED*    gfx_  = nullptr;

    uint16_t* frameBuffer_ = nullptr;
    uint16_t* blockBuffer_ = nullptr;
    uint16_t* xLut_        = nullptr;
    uint16_t* yLut_        = nullptr;

    bool hardwareReady_ = false;
    bool buffersDirty_  = true;

    void allocateBuffers();
    void freeBuffers();
    void rebuildScaleLuts();
    void drawHLine(int x, int y, int w, uint16_t color);

    inline void setPixelUnchecked(int x, int y, uint16_t color) {
        frameBuffer_[y * logicalWidth + x] = color;
    }

    inline void setPixelClipped(int x, int y, uint16_t color) {
        if (x < 0 || y < 0 || x >= logicalWidth || y >= logicalHeight) {
            return;
        }
        frameBuffer_[y * logicalWidth + x] = color;
    }
};

} // namespace drivers::esp32

#endif // !PLATFORM_NATIVE
