#pragma once

#if defined(PLATFORM_NATIVE)

#include <SDL2/SDL.h>

#include <audio/AudioConfig.h>
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include <core/Engine.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <drivers/native/SDL2_AudioBackend.h>
#include <drivers/native/SDL2_Drawer.h>
#include <platforms/EngineConfig.h>

#include "game/GameShellScene.h"

namespace pr32 = pixelroot32;

// SDL rotates within the destination rectangle, so pass effective landscape
// dimensions directly instead of rotating the already-landscape framebuffer.
pr32::graphics::DisplayConfig displayConfig(
    pr32::graphics::DisplayType::NONE,
    0,
    PHYSICAL_DISPLAY_WIDTH,
    PHYSICAL_DISPLAY_HEIGHT,
    LOGICAL_HEIGHT,
    LOGICAL_WIDTH,
    Y_OFF_SET,
    X_OFF_SET
);

// Matches game::GameButton enum order:
//   0: Action (Space), 1: Up, 2: Down (Right Shift), 3: Left, 4: Right, 5: Alt (Return)
pr32::input::InputConfig inputConfig(
    SDL_SCANCODE_SPACE,
    SDL_SCANCODE_UP,
    SDL_SCANCODE_RSHIFT,
    SDL_SCANCODE_LEFT,
    SDL_SCANCODE_RIGHT,
    SDL_SCANCODE_RETURN
);

pr32::drivers::native::SDL2_AudioBackend audioBackend(22050, 1024);
pr32::audio::AudioConfig audioConfig(&audioBackend, 22050);

pr32::core::Engine engine(std::move(displayConfig), inputConfig, audioConfig);

game::GameShellScene mainScene;

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    engine.init();
    engine.setScene(&mainScene);
    engine.run();

    return 0;
}

#endif // PLATFORM_NATIVE
