#include "game/GameShellScene.h"
#include "game/DinoSprites.h"

#include <audio/AudioEngine.h>
#include <audio/AudioTypes.h>
#include <core/Engine.h>
#include <graphics/Color.h>
#include <input/InputManager.h>
#include <input/TouchEventTypes.h>

#include <algorithm>
#include <cstdio>

extern pixelroot32::core::Engine engine;

namespace game
{

    namespace gfx = pixelroot32::graphics;
    namespace input = pixelroot32::input;
    namespace audio = pixelroot32::audio;

    namespace
    {

        constexpr float kGravity = 500.0f;
        constexpr float kJumpHoldGravity = 0.0f;
        constexpr float kJumpVelocity = -125.0f;
        constexpr float kMaxJumpHoldMs = 450.0f;
        constexpr float kWalkingHitboxHeight = 36.0f;
        constexpr float kCrawlingHitboxHeight = 16.0f;

        bool overlaps(float leftA, float topA, float rightA, float bottomA,
                      float leftB, float topB, float rightB, float bottomB)
        {
            return leftA < rightB && rightA > leftB &&
                   topA < bottomB && bottomA > topB;
        }

    } // namespace

    void GameShellScene::init()
    {
        Scene::init();
        groundY_ = static_cast<float>(engine.getRenderer().getLogicalHeight() - 24);
        resetRunner();
        started_ = false;
    }

    void GameShellScene::resetRunner()
    {
        playerX_ = 30.0f;
        playerFeetY_ = groundY_;
        playerVy_ = 0.0f;
        jumpHoldMs_ = 0.0f;
        obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 52);
        worldDistance_ = 0.0f;
        aliveTimeSeconds_ = 0.0f;
        onGround_ = true;
        started_ = true;
        gameOver_ = false;
        obstacleIsFlyer_ = false;
        obstacleCount_ = 0;
        score_ = 0;
    }

    void GameShellScene::setHardwareCrouchDown(bool isDown)
    {
        hardwareCrouchDown_ = isDown;
    }

    void GameShellScene::triggerJump()
    {
        if (!onGround_ || gameOver_)
        {
            return;
        }

        playerVy_ = kJumpVelocity;
        jumpHoldMs_ = 0.0f;
        onGround_ = false;
        playTone(440.0f, 0.08f);
    }

    void GameShellScene::playTone(float freqHz, float durationSec)
    {
#if PIXELROOT32_ENABLE_AUDIO
        audio::AudioEvent event{};
        event.type = audio::WaveType::PULSE;
        event.frequency = freqHz;
        event.duration = durationSec;
        event.volume = 0.25f;
        event.duty = 0.5f;
        engine.getAudioEngine().playEvent(event);
#else
        (void)freqHz;
        (void)durationSec;
#endif
    }

    void GameShellScene::onUnconsumedTouchEvent(const input::TouchEvent &event)
    {
        if (event.id == 0 &&
            event.getType() == input::TouchEventType::TouchDown &&
            (!started_ || gameOver_))
        {
            resetRunner();
        }
    }

    void GameShellScene::update(unsigned long deltaTime)
    {
        Scene::update(deltaTime);

        const float dt = static_cast<float>(deltaTime) * 0.001f;
        auto &inputMgr = engine.getInputManager();

        if (inputMgr.isButtonPressed(static_cast<uint8_t>(GameButton::Alt)))
        {
            resetRunner();
        }

        const bool jumpPressed =
            inputMgr.isButtonPressed(static_cast<uint8_t>(GameButton::Action)) ||
            inputMgr.isButtonPressed(static_cast<uint8_t>(GameButton::Up));
        const bool jumpHeld =
            inputMgr.isButtonDown(static_cast<uint8_t>(GameButton::Action)) ||
            inputMgr.isButtonDown(static_cast<uint8_t>(GameButton::Up));
        if (jumpPressed && started_ && !gameOver_)
        {
            triggerJump();
        }

        if (started_ && !gameOver_)
        {
            aliveTimeSeconds_ += dt;
            const bool crouching = onGround_ &&
                                   (hardwareCrouchDown_ ||
                                    inputMgr.isButtonDown(static_cast<uint8_t>(GameButton::Down)));
            const float runSpeed = std::min(200.0f, 50.0f + aliveTimeSeconds_ * 0.5f);
            const float worldSpeed = crouching ? runSpeed * 0.55f : runSpeed;

            obstacleX_ -= worldSpeed * dt;
            worldDistance_ += worldSpeed * dt;
            score_ = static_cast<int>(worldDistance_ / 8.0f);

            if (!onGround_)
            {
                float gravity = kGravity;
                if (playerVy_ < 0.0f && jumpHeld && jumpHoldMs_ < kMaxJumpHoldMs)
                {
                    gravity = kJumpHoldGravity;
                    jumpHoldMs_ = std::min(kMaxJumpHoldMs, jumpHoldMs_ + static_cast<float>(deltaTime));
                }
                playerVy_ += gravity * dt;
                playerFeetY_ += playerVy_ * dt;
                if (playerFeetY_ >= groundY_)
                {
                    playerFeetY_ = groundY_;
                    playerVy_ = 0.0f;
                    jumpHoldMs_ = 0.0f;
                    onGround_ = true;
                }
            }

            const bool isCrouching = onGround_ &&
                                     (hardwareCrouchDown_ ||
                                      inputMgr.isButtonDown(static_cast<uint8_t>(GameButton::Down)));
            const float playerHeight = isCrouching ? kCrawlingHitboxHeight : kWalkingHitboxHeight;
            const float playerTop = playerFeetY_ - playerHeight;
            const bool hitCactus = !obstacleIsFlyer_ &&
                                   overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                            obstacleX_ + 2.0f, groundY_ - 22.0f, obstacleX_ + 13.0f, groundY_);
            const bool hitFlyer = obstacleIsFlyer_ &&
                                  overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                           obstacleX_ + 2.0f, groundY_ - 33.0f, obstacleX_ + 20.0f, groundY_ - 21.0f);
            if (hitCactus || hitFlyer)
            {
                gameOver_ = true;
                playTone(170.0f, 0.18f);
            }

            if (obstacleX_ < -24.0f)
            {
                ++obstacleCount_;
                obstacleIsFlyer_ = (obstacleCount_ % 2U) == 1U;
                obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth()) +
                             94.0f + static_cast<float>((obstacleCount_ % 3U) * 22U);
            }
        }
    }

    void GameShellScene::draw(gfx::Renderer &renderer)
    {
        const int width = renderer.getLogicalWidth();
        const int height = renderer.getLogicalHeight();
        const int floorY = static_cast<int>(groundY_);
        const int playerFeet = static_cast<int>(playerFeetY_);
        const bool crouching = onGround_ &&
                               (hardwareCrouchDown_ ||
                                engine.getInputManager().isButtonDown(static_cast<uint8_t>(GameButton::Down)));
        const int playerX = static_cast<int>(playerX_);
        const int obstacleX = static_cast<int>(obstacleX_);

        renderer.drawFilledRectangle(0, 0, width, height, gfx::Color::Navy);
        renderer.drawFilledCircle(width - 26, 28, 10, gfx::Color::Yellow);

        const int cloudOffset = static_cast<int>(worldDistance_ / 5.0f) % (width + 36);
        for (int i = 0; i < 2; ++i)
        {
            const int cloudX = (width + 18 + i * (width / 2)) - cloudOffset;
            renderer.drawFilledRectangle(cloudX, 32 + i * 13, 17, 3, gfx::Color::White);
            renderer.drawFilledRectangle(cloudX + 4, 29 + i * 13, 9, 3, gfx::Color::White);
        }

        constexpr int mountainPeriod = 128;
        const int mountainOffset = static_cast<int>(worldDistance_ / 12.0f) % mountainPeriod;
        for (int x = -mountainOffset; x < width; x += mountainPeriod)
        {
            renderer.drawLine(x, floorY - 17, x + 32, floorY - 43, gfx::Color::Blue);
            renderer.drawLine(x + 32, floorY - 43, x + 64, floorY - 17, gfx::Color::Blue);
            renderer.drawLine(x + 64, floorY - 17, x + 96, floorY - 37, gfx::Color::Blue);
            renderer.drawLine(x + 96, floorY - 37, x + mountainPeriod, floorY - 17, gfx::Color::Blue);
        }

        renderer.drawFilledRectangle(0, floorY, width, height - floorY, gfx::Color::DarkGreen);
        renderer.drawLine(0, floorY, width - 1, floorY, gfx::Color::LightGreen);
        const int groundOffset = static_cast<int>(worldDistance_) % 24;
        for (int x = -groundOffset; x < width; x += 24)
        {
            renderer.drawFilledRectangle(x, floorY + 8, 8, 2, gfx::Color::Green);
            renderer.drawFilledRectangle(x + 13, floorY + 15, 3, 2, gfx::Color::LightGreen);
        }

        char scoreText[20];
        std::snprintf(scoreText, sizeof(scoreText), "SCORE %d", score_);
        renderer.drawText(scoreText, width - 66, 5, gfx::Color::Yellow, 1);

        if (obstacleIsFlyer_)
        {
            renderer.drawLine(obstacleX + 10, floorY - 26, obstacleX + 3, floorY - 33, gfx::Color::Orange);
            renderer.drawLine(obstacleX + 3, floorY - 33, obstacleX + 6, floorY - 24, gfx::Color::Orange);
            renderer.drawLine(obstacleX + 11, floorY - 26, obstacleX + 18, floorY - 33, gfx::Color::Orange);
            renderer.drawLine(obstacleX + 18, floorY - 33, obstacleX + 16, floorY - 24, gfx::Color::Orange);
            renderer.drawFilledRectangle(obstacleX + 5, floorY - 27, 12, 4, gfx::Color::Orange);
            renderer.drawFilledRectangle(obstacleX + 15, floorY - 28, 5, 3, gfx::Color::Yellow);
        }
        else
        {
            renderer.drawFilledRectangle(obstacleX + 5, floorY - 22, 7, 22, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX, floorY - 15, 6, 4, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX, floorY - 19, 4, 8, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX + 11, floorY - 12, 6, 4, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX + 13, floorY - 16, 4, 7, gfx::Color::LightGreen);
        }

        const int animationFrame = static_cast<int>(aliveTimeSeconds_ * 8.0f) % 4;
        if (crouching)
        {
            renderer.drawSprite(sprites::kDinoCrawlingFrames[animationFrame], playerX - 1,
                                playerFeet - sprites::kCrawlingHeight, 0, false);
        }
        else
        {
            const int walkingFrame = onGround_ ? animationFrame : 1;
            renderer.drawSprite(sprites::kDinoWalkingFrames[walkingFrame], playerX,
                                playerFeet - sprites::kWalkingHeight, 0, false);
        }

        if (!started_)
        {
            renderer.drawFilledRectangle(width / 2 - 72, height / 2 - 26, 144, 54, gfx::Color::Black);
            renderer.drawRectangle(width / 2 - 72, height / 2 - 26, 144, 54, gfx::Color::Yellow);
            renderer.drawTextCentered("TOUCH TO START", height / 2 - 4, gfx::Color::White, 1);
        }
        else if (gameOver_)
        {
            renderer.drawFilledRectangle(width / 2 - 72, height / 2 - 26, 144, 54, gfx::Color::Black);
            renderer.drawRectangle(width / 2 - 72, height / 2 - 26, 144, 54, gfx::Color::Yellow);
            renderer.drawTextCentered("GAME OVER", height / 2 - 19, gfx::Color::Yellow, 1);
            renderer.drawTextCentered("TOUCH OR ENTER TO RETRY", height / 2 - 5, gfx::Color::White, 1);
        }

        Scene::draw(renderer);
    }

} // namespace game
