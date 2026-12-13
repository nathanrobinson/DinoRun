#pragma once

#if !defined(PLATFORM_NATIVE)

#include <Arduino.h>
#include <audio/AudioConfig.h>
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include <core/Engine.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <platforms/EngineConfig.h>

#include "board/WaveshareAmoled18Pins.h"
#include "drivers/esp32/AmoledDisplaySurface.h"
#include "drivers/esp32/AmoledTouchDriver.h"
#include "drivers/esp32/BoardHardware.h"
#include "drivers/esp32/WaveshareAudioBackend.h"
#include "game/GameShellScene.h"

namespace pr32 = pixelroot32;

pr32::graphics::DisplayConfig displayConfig(
    pr32::graphics::DisplayType::CUSTOM,
    DISPLAY_ROTATION,
    PHYSICAL_DISPLAY_WIDTH,
    PHYSICAL_DISPLAY_HEIGHT,
    LOGICAL_WIDTH,
    LOGICAL_HEIGHT,
    X_OFF_SET,
    Y_OFF_SET,
    new drivers::esp32::AmoledDisplaySurface()
);

// Index 0 maps to game::GameButton::Action (on-board BOOT button, GPIO 0)
pr32::input::InputConfig inputConfig(board::waveshare_amoled_18::kBtnBoot);

drivers::esp32::WaveshareAudioBackend audioBackend;
pr32::audio::AudioConfig audioConfig(&audioBackend, audioBackend.getSampleRate());
pr32::core::Engine engine(std::move(displayConfig), inputConfig, audioConfig);

drivers::esp32::AmoledTouchDriver touchDriver;
game::GameShellScene mainScene;

namespace {
bool gWasTouchPressed = false;
int16_t gLastTouchX = 0;
int16_t gLastTouchY = 0;
} // namespace

void setup() {
    engine.init();

    const auto& renderer = engine.getRenderer();
    touchDriver.init(
        static_cast<uint16_t>(renderer.getLogicalWidth()),
        static_cast<uint16_t>(renderer.getLogicalHeight()),
        static_cast<uint16_t>(displayConfig.physicalWidth),
        static_cast<uint16_t>(displayConfig.physicalHeight),
        displayConfig.rotation
    );

    engine.setScene(&mainScene);
}

void loop() {
    mainScene.setHardwareCrouchDown(drivers::esp32::BoardHardware::isPowerButtonDown());

    int16_t tx = 0;
    int16_t ty = 0;
    const bool pressed = touchDriver.read(tx, ty);

    if (pressed) {
        engine.getTouchDispatcher().processTouch(0, true, tx, ty, millis());
        gWasTouchPressed = true;
        gLastTouchX = tx;
        gLastTouchY = ty;
    } else if (gWasTouchPressed) {
        engine.getTouchDispatcher().processTouch(0, false, gLastTouchX, gLastTouchY, millis());
        gWasTouchPressed = false;
    }

    engine.run();
}

#endif // !PLATFORM_NATIVE
