#if !defined(PLATFORM_NATIVE)

#include "drivers/esp32/AmoledDisplaySurface.h"
#include "drivers/esp32/BoardHardware.h"
#include "board/WaveshareAmoled18Pins.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <esp_heap_caps.h>
#include <core/Log.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace drivers::esp32 {

namespace pins = board::waveshare_amoled_18;
namespace logging = pixelroot32::core::logging;

AmoledDisplaySurface::AmoledDisplaySurface() = default;

AmoledDisplaySurface::~AmoledDisplaySurface() {
    freeBuffers();
    delete gfx_;
    gfx_ = nullptr;
    delete bus_;
    bus_ = nullptr;
}

void AmoledDisplaySurface::freeBuffers() {
    if (frameBuffer_) {
        heap_caps_free(frameBuffer_);
        frameBuffer_ = nullptr;
    }
    if (blockBuffer_) {
        heap_caps_free(blockBuffer_);
        blockBuffer_ = nullptr;
    }
    delete[] xLut_;
    xLut_ = nullptr;
    delete[] yLut_;
    yLut_ = nullptr;
}

void AmoledDisplaySurface::allocateBuffers() {
    if (!hardwareReady_) {
        buffersDirty_ = true;
        return;
    }

    freeBuffers();

    const size_t fbBytes = static_cast<size_t>(logicalWidth) * static_cast<size_t>(logicalHeight) * sizeof(uint16_t);
    // Prefer fast internal SRAM for <= 120 KB logical buffers (e.g. 184x224 = 80.5 KB);
    // fall back to PSRAM for full 368x448 (322 KB).
    if (fbBytes <= 128 * 1024) {
        frameBuffer_ = static_cast<uint16_t*>(heap_caps_malloc(fbBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    }
    if (!frameBuffer_) {
        frameBuffer_ = static_cast<uint16_t*>(heap_caps_malloc(fbBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (!frameBuffer_) {
        frameBuffer_ = static_cast<uint16_t*>(heap_caps_malloc(fbBytes, MALLOC_CAP_8BIT));
    }

    if (frameBuffer_) {
        std::memset(frameBuffer_, 0, fbBytes);
    } else {
        logging::log(logging::LogLevel::Error, "[AmoledDisplaySurface] Framebuffer alloc failed (%u bytes)",
                     static_cast<unsigned>(fbBytes));
    }

    const size_t blockBytes = static_cast<size_t>(pins::kPanelWidth) * static_cast<size_t>(kBlockRows) * sizeof(uint16_t);
    blockBuffer_ = static_cast<uint16_t*>(heap_caps_malloc(blockBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (!blockBuffer_) {
        blockBuffer_ = static_cast<uint16_t*>(heap_caps_malloc(blockBytes, MALLOC_CAP_8BIT));
    }

    rebuildScaleLuts();
    buffersDirty_ = false;
}

void AmoledDisplaySurface::rebuildScaleLuts() {
    delete[] xLut_;
    delete[] yLut_;
    xLut_ = nullptr;
    yLut_ = nullptr;

    if (physicalWidth <= 0 || physicalHeight <= 0 || logicalWidth <= 0 || logicalHeight <= 0) {
        return;
    }

    xLut_ = new uint16_t[physicalWidth];
    yLut_ = new uint16_t[physicalHeight];

    for (int px = 0; px < physicalWidth; ++px) {
        int lx = (px * logicalWidth) / physicalWidth;
        if (lx >= logicalWidth) lx = logicalWidth - 1;
        xLut_[px] = static_cast<uint16_t>(lx);
    }
    for (int py = 0; py < physicalHeight; ++py) {
        int ly = (py * logicalHeight) / physicalHeight;
        if (ly >= logicalHeight) ly = logicalHeight - 1;
        yLut_[py] = static_cast<uint16_t>(ly);
    }
}

void AmoledDisplaySurface::init() {
    BoardHardware::init();

    if (!bus_) {
        bus_ = new Arduino_ESP32QSPI(
            pins::kLcdCs,
            pins::kLcdSclk,
            pins::kLcdSdio0,
            pins::kLcdSdio1,
            pins::kLcdSdio2,
            pins::kLcdSdio3
        );
    }

    if (!gfx_) {
#if defined(WAVESHARE_AMOLED_PANEL_CO5300)
        gfx_ = new Arduino_CO5300(
            bus_,
            GFX_NOT_DEFINED, // Reset handled by TCA9554 EXIO0
            0,               // Always native portrait; software rotation applied in sendBuffer()
            pins::kPanelWidth,
            pins::kPanelHeight,
            WAVESHARE_AMOLED_COL_OFFSET,
            WAVESHARE_AMOLED_ROW_OFFSET,
            WAVESHARE_AMOLED_COL_OFFSET,
            WAVESHARE_AMOLED_ROW_OFFSET
        );
#else
        gfx_ = new Arduino_SH8601(
            bus_,
            GFX_NOT_DEFINED, // Reset handled by TCA9554 EXIO0
            0,               // Always native portrait; software rotation applied in sendBuffer()
            pins::kPanelWidth,
            pins::kPanelHeight,
            WAVESHARE_AMOLED_COL_OFFSET,
            WAVESHARE_AMOLED_ROW_OFFSET,
            WAVESHARE_AMOLED_COL_OFFSET,
            WAVESHARE_AMOLED_ROW_OFFSET
        );
#endif
    }

    if (!gfx_->begin(pins::kLcdSpiFreqHz)) {
        logging::log(logging::LogLevel::Error, "[AmoledDisplaySurface] Display begin() failed");
    }

    gfx_->setBrightness(contrast);
    gfx_->fillScreen(RGB565_BLACK);

    hardwareReady_ = true;
    allocateBuffers();

    logging::log("[AmoledDisplaySurface] Ready: Logical=%dx%d Physical=%dx%d Rot=%d",
                 logicalWidth, logicalHeight, physicalWidth, physicalHeight, rotation);
}

void AmoledDisplaySurface::setRotation(uint16_t rot) {
    if (rot == 90) rotation = 1;
    else if (rot == 180) rotation = 2;
    else if (rot == 270) rotation = 3;
    else if (rot >= 360) rotation = (rot / 90) % 4;
    else rotation = rot % 4;
}

void AmoledDisplaySurface::setDisplaySize(int w, int h) {
    BaseDrawSurface::setDisplaySize(w, h);
    if (hardwareReady_) {
        allocateBuffers();
    }
}

void AmoledDisplaySurface::setPhysicalSize(int w, int h) {
    BaseDrawSurface::setPhysicalSize(w, h);
    if (hardwareReady_) {
        rebuildScaleLuts();
    }
}

void AmoledDisplaySurface::setContrast(uint8_t level) {
    BaseDrawSurface::setContrast(level);
    if (hardwareReady_ && gfx_) {
        gfx_->setBrightness(level);
    }
}

void AmoledDisplaySurface::clearBuffer() {
    if (!frameBuffer_) {
        return;
    }
    const size_t fbBytes = static_cast<size_t>(logicalWidth) * static_cast<size_t>(logicalHeight) * sizeof(uint16_t);
    std::memset(frameBuffer_, 0, fbBytes);
}

void AmoledDisplaySurface::sendBuffer() {
    if (!hardwareReady_ || !gfx_ || !frameBuffer_) {
        return;
    }

    const uint16_t panelW = pins::kPanelWidth;
    const uint16_t panelH = pins::kPanelHeight;

    // Fast 1:1 path (native 368x448 portrait, no rotation)
    if (rotation == 0 && logicalWidth == panelW && logicalHeight == panelH &&
        physicalWidth == panelW && physicalHeight == panelH) {
        gfx_->draw16bitRGBBitmap(0, 0, frameBuffer_, panelW, panelH);
        return;
    }

    if (!blockBuffer_ || !xLut_ || !yLut_) {
        return;
    }

    // Fast 2x integer upscale path (184x224 -> 368x448, no rotation)
    if (rotation == 0 && (logicalWidth * 2 == panelW) && (logicalHeight * 2 == panelH) &&
        physicalWidth == panelW && physicalHeight == panelH) {
        for (uint16_t py = 0; py < panelH; py += kBlockRows) {
            const uint16_t rows = std::min<uint16_t>(kBlockRows, panelH - py);
            for (uint16_t r = 0; r < rows; ++r) {
                const uint16_t srcY = (py + r) >> 1;
                const uint16_t* srcRow = frameBuffer_ + srcY * logicalWidth;
                uint16_t* dstRow = blockBuffer_ + r * panelW;
                for (int lx = 0; lx < logicalWidth; ++lx) {
                    const uint16_t px = srcRow[lx];
                    dstRow[lx * 2]     = px;
                    dstRow[lx * 2 + 1] = px;
                }
            }
            gfx_->draw16bitRGBBitmap(0, py, blockBuffer_, panelW, rows);
        }
        return;
    }

    // Generic scaled + rotated path into native 368x448 panel coordinates
    for (uint16_t py = 0; py < panelH; py += kBlockRows) {
        const uint16_t rows = std::min<uint16_t>(kBlockRows, panelH - py);
        for (uint16_t r = 0; r < rows; ++r) {
            const int panelY = py + r;
            uint16_t* dstRow = blockBuffer_ + r * panelW;
            for (int panelX = 0; panelX < panelW; ++panelX) {
                int rx = panelX;
                int ry = panelY;
                switch (rotation) {
                case 1: // 90 deg CW: physicalWidth=448, physicalHeight=368
                    rx = panelY;
                    ry = (panelW - 1) - panelX;
                    break;
                case 2: // 180 deg
                    rx = (panelW - 1) - panelX;
                    ry = (panelH - 1) - panelY;
                    break;
                case 3: // 270 deg CW: physicalWidth=448, physicalHeight=368
                    rx = (panelH - 1) - panelY;
                    ry = panelX;
                    break;
                default:
                    break;
                }

                if (rx >= 0 && rx < physicalWidth && ry >= 0 && ry < physicalHeight) {
                    const uint16_t lx = xLut_[rx];
                    const uint16_t ly = yLut_[ry];
                    dstRow[panelX] = frameBuffer_[ly * logicalWidth + lx];
                } else {
                    dstRow[panelX] = 0;
                }
            }
        }
        gfx_->draw16bitRGBBitmap(0, py, blockBuffer_, panelW, rows);
    }
}

void AmoledDisplaySurface::drawPixel(int x, int y, uint16_t color) {
    if (!frameBuffer_) {
        return;
    }
    setPixelClipped(x, y, color);
}

void AmoledDisplaySurface::drawHLine(int x, int y, int w, uint16_t color) {
    if (!frameBuffer_ || y < 0 || y >= logicalHeight || w <= 0) {
        return;
    }
    int x0 = std::max(0, x);
    int x1 = std::min(logicalWidth, x + w);
    if (x0 >= x1) {
        return;
    }
    uint16_t* row = frameBuffer_ + y * logicalWidth;
    for (int i = x0; i < x1; ++i) {
        row[i] = color;
    }
}

void AmoledDisplaySurface::drawLine(int x1, int y1, int x2, int y2, uint16_t color) {
    if (!frameBuffer_) {
        return;
    }
    if (y1 == y2) {
        int startX = std::min(x1, x2);
        int len = std::abs(x2 - x1) + 1;
        drawHLine(startX, y1, len, color);
        return;
    }

    int dx = std::abs(x2 - x1);
    int sx = (x1 < x2) ? 1 : -1;
    int dy = -std::abs(y2 - y1);
    int sy = (y1 < y2) ? 1 : -1;
    int err = dx + dy;

    while (true) {
        setPixelClipped(x1, y1, color);
        if (x1 == x2 && y1 == y2) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x1 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y1 += sy;
        }
    }
}

void AmoledDisplaySurface::drawRectangle(int x, int y, int width, int height, uint16_t color) {
    if (!frameBuffer_ || width <= 0 || height <= 0) {
        return;
    }
    drawHLine(x, y, width, color);
    if (height > 1) {
        drawHLine(x, y + height - 1, width, color);
    }
    for (int j = 1; j < height - 1; ++j) {
        setPixelClipped(x, y + j, color);
        if (width > 1) {
            setPixelClipped(x + width - 1, y + j, color);
        }
    }
}

void AmoledDisplaySurface::drawFilledRectangle(int x, int y, int width, int height, uint16_t color) {
    if (!frameBuffer_ || width <= 0 || height <= 0) {
        return;
    }
    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(logicalWidth, x + width);
    int y1 = std::min(logicalHeight, y + height);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    for (int j = y0; j < y1; ++j) {
        uint16_t* row = frameBuffer_ + j * logicalWidth;
        for (int i = x0; i < x1; ++i) {
            row[i] = color;
        }
    }
}

void AmoledDisplaySurface::drawCircle(int x, int y, int r, uint16_t color) {
    if (!frameBuffer_ || r < 0) {
        return;
    }
    int f = 1 - r;
    int ddF_x = 1;
    int ddF_y = -2 * r;
    int px = 0;
    int py = r;

    setPixelClipped(x, y + r, color);
    setPixelClipped(x, y - r, color);
    setPixelClipped(x + r, y, color);
    setPixelClipped(x - r, y, color);

    while (px < py) {
        if (f >= 0) {
            py--;
            ddF_y += 2;
            f += ddF_y;
        }
        px++;
        ddF_x += 2;
        f += ddF_x;

        setPixelClipped(x + px, y + py, color);
        setPixelClipped(x - px, y + py, color);
        setPixelClipped(x + px, y - py, color);
        setPixelClipped(x - px, y - py, color);
        setPixelClipped(x + py, y + px, color);
        setPixelClipped(x - py, y + px, color);
        setPixelClipped(x + py, y - px, color);
        setPixelClipped(x - py, y - px, color);
    }
}

void AmoledDisplaySurface::drawFilledCircle(int x, int y, int r, uint16_t color) {
    if (!frameBuffer_ || r < 0) {
        return;
    }
    int f = 1 - r;
    int ddF_x = 1;
    int ddF_y = -2 * r;
    int px = 0;
    int py = r;

    drawHLine(x - r, y, 2 * r + 1, color);

    while (px < py) {
        if (f >= 0) {
            py--;
            ddF_y += 2;
            f += ddF_y;
        }
        px++;
        ddF_x += 2;
        f += ddF_x;

        drawHLine(x - px, y + py, 2 * px + 1, color);
        drawHLine(x - px, y - py, 2 * px + 1, color);
        drawHLine(x - py, y + px, 2 * py + 1, color);
        drawHLine(x - py, y - px, 2 * py + 1, color);
    }
}

void AmoledDisplaySurface::drawBitmap(int x, int y, int width, int height, const uint8_t* bitmap, uint16_t color) {
    if (!frameBuffer_ || !bitmap || width <= 0 || height <= 0) {
        return;
    }
    const int bytesPerRow = (width + 7) / 8;
    for (int j = 0; j < height; ++j) {
        const int py = y + j;
        if (py < 0 || py >= logicalHeight) {
            continue;
        }
        for (int i = 0; i < width; ++i) {
            const int px = x + i;
            if (px < 0 || px >= logicalWidth) {
                continue;
            }
            const int byteIndex = j * bytesPerRow + (i >> 3);
            if (bitmap[byteIndex] & (1 << (i & 7))) {
                setPixelUnchecked(px, py, color);
            }
        }
    }
}

} // namespace drivers::esp32

#endif // !PLATFORM_NATIVE
