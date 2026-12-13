#include "game/GameShellScene.h"
#include "game/DinoSprites.h"

#include <audio/AudioEngine.h>
#include <audio/AudioTypes.h>
#include <core/Engine.h>
#include <graphics/Color.h>
#include <input/InputManager.h>
#include <input/TouchEventTypes.h>

#include <algorithm>
#include <cmath>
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
        constexpr float kFlyingHitboxHeight = 36.0f;
        constexpr float kSwimmingHitboxHeight = 36.0f;
        constexpr float kCloudPlatformHeight = 34.0f;
        constexpr float kCloudPlatformWidth = 56.0f;
        constexpr float kPuddlePortalWidth = 48.0f;
        constexpr float kPuddlePortalHeight = 6.0f;
        constexpr float kSharkWidth = 44.0f;
        constexpr float kSharkHeight = 18.0f;
        constexpr float kFlightVerticalSpeed = 100.0f;
        constexpr float kSwimVerticalSpeed = 100.0f;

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
        flyerTopY_ = groundY_ - 33.0f;
        sharkTopY_ = 48.0f;
        portalX_ = 0.0f;
        worldDistance_ = 0.0f;
        aliveTimeSeconds_ = 0.0f;
        nextPortalScore_ = 321;
        onGround_ = true;
        onCloud_ = false;
        flying_ = false;
        swimming_ = false;
        started_ = true;
        gameOver_ = false;
        obstacleIsFlyer_ = false;
        portalActive_ = false;
        portalIsPuddle_ = false;
        portalPending_ = false;
        pendingPortalIsPuddle_ = false;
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
        onCloud_ = false;
        playTone(440.0f, 0.08f);
    }

    bool GameShellScene::nextPortalIsPuddle()
    {
        portalRandomState_ ^= portalRandomState_ << 13;
        portalRandomState_ ^= portalRandomState_ >> 17;
        portalRandomState_ ^= portalRandomState_ << 5;
        return (portalRandomState_ & 0x80000000U) != 0;
    }

    void GameShellScene::spawnPortal(bool isPuddle)
    {
        portalActive_ = true;
        portalIsPuddle_ = isPuddle;
        portalX_ = std::max(
            static_cast<float>(engine.getRenderer().getLogicalWidth() + 70),
            obstacleX_ + 100.0f);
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
        const bool downHeld = hardwareCrouchDown_ ||
                              inputMgr.isButtonDown(static_cast<uint8_t>(GameButton::Down));
        if (jumpPressed && started_ && !gameOver_ && !flying_ && !swimming_)
        {
            if (onGround_ && onCloud_)
            {
                flying_ = true;
                onGround_ = false;
                onCloud_ = false;
                playerVy_ = 0.0f;
                playerFeetY_ -= 20.0f;
                portalActive_ = false;
                obstacleIsFlyer_ = true;
                obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 70);
                flyerTopY_ = 32.0f + static_cast<float>((obstacleCount_ % 4U) * 26U);
            }
            else
            {
                triggerJump();
            }
        }

        if (started_ && !gameOver_)
        {
            aliveTimeSeconds_ += dt;
            const bool crouching = !flying_ && !swimming_ && onGround_ && downHeld;
            const float runSpeed = std::min(500.0f, 50.0f + aliveTimeSeconds_ * 0.5f);
            const float worldSpeed = crouching ? runSpeed * 0.55f : runSpeed;

            obstacleX_ -= worldSpeed * dt;
            if (portalActive_ && !onCloud_)
            {
                portalX_ -= worldSpeed * dt;
            }
            worldDistance_ += worldSpeed * dt;
            score_ = static_cast<int>(worldDistance_ / 8.0f);

            if (flying_)
            {
                const float verticalInput = (jumpHeld ? -1.0f : 0.0f) + (downHeld ? 1.0f : 0.0f);
                const float minFeetY = static_cast<float>(sprites::kFlyingHeight + 4);
                playerFeetY_ = std::max(minFeetY,
                                         playerFeetY_ + verticalInput * kFlightVerticalSpeed * dt);
                if (playerFeetY_ - sprites::kFlyingHeight > engine.getRenderer().getLogicalHeight())
                {
                    flying_ = false;
                    onGround_ = true;
                    onCloud_ = false;
                    playerFeetY_ = groundY_;
                    playerVy_ = 0.0f;
                    jumpHoldMs_ = 0.0f;
                    obstacleIsFlyer_ = false;
                    flyerTopY_ = groundY_ - 33.0f;
                    obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 70);
                }
            }
            else if (swimming_)
            {
                const float verticalInput = (jumpHeld ? -1.0f : 0.0f) + (downHeld ? 1.0f : 0.0f);
                const float maxFeetY = static_cast<float>(engine.getRenderer().getLogicalHeight() - 6);
                playerFeetY_ = std::min(maxFeetY,
                                         playerFeetY_ + verticalInput * kSwimVerticalSpeed * dt);
                if (playerFeetY_ < 0.0f)
                {
                    swimming_ = false;
                    onGround_ = true;
                    onCloud_ = false;
                    playerFeetY_ = groundY_;
                    playerVy_ = 0.0f;
                    jumpHoldMs_ = 0.0f;
                    obstacleIsFlyer_ = false;
                    flyerTopY_ = groundY_ - 33.0f;
                    obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 70);
                }
            }
            else if (!onGround_)
            {
                const float previousFeetY = playerFeetY_;
                float gravity = kGravity;
                if (playerVy_ < 0.0f && jumpHeld && jumpHoldMs_ < kMaxJumpHoldMs)
                {
                    gravity = kJumpHoldGravity;
                    jumpHoldMs_ = std::min(kMaxJumpHoldMs, jumpHoldMs_ + static_cast<float>(deltaTime));
                }
                playerVy_ += gravity * dt;
                playerFeetY_ += playerVy_ * dt;

                const float cloudTopY = groundY_ - kCloudPlatformHeight;
                const float cloudSupport = std::min(playerX_ + 23.0f, portalX_ + kCloudPlatformWidth) -
                                           std::max(playerX_ + 3.0f, portalX_);
                if (portalActive_ && !portalIsPuddle_ && playerVy_ > 0.0f && cloudSupport >= 10.0f &&
                    previousFeetY <= cloudTopY && playerFeetY_ >= cloudTopY)
                {
                    playerFeetY_ = cloudTopY;
                    playerVy_ = 0.0f;
                    jumpHoldMs_ = 0.0f;
                    onGround_ = true;
                    onCloud_ = true;
                }

                if (!onGround_ && playerFeetY_ >= groundY_)
                {
                    playerFeetY_ = groundY_;
                    playerVy_ = 0.0f;
                    jumpHoldMs_ = 0.0f;
                    onGround_ = true;
                    onCloud_ = false;
                }
            }

            const bool isCrouching = !flying_ && !swimming_ && onGround_ && downHeld;
            if (portalActive_ && portalIsPuddle_ && onGround_ && isCrouching &&
                playerX_ + 23.0f > portalX_ &&
                playerX_ + 3.0f < portalX_ + kPuddlePortalWidth)
            {
                portalActive_ = false;
                swimming_ = true;
                onGround_ = false;
                onCloud_ = false;
                playerFeetY_ = static_cast<float>(engine.getRenderer().getLogicalHeight()) * 0.58f;
                playerVy_ = 0.0f;
                obstacleIsFlyer_ = false;
                obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 70);
                sharkTopY_ = 32.0f + static_cast<float>((obstacleCount_ % 4U) * 28U);
            }

            const float playerHeight = swimming_ ? kSwimmingHitboxHeight :
                                       flying_ ? kFlyingHitboxHeight :
                                       isCrouching ? kCrawlingHitboxHeight : kWalkingHitboxHeight;
            const float playerTop = playerFeetY_ - playerHeight;
            const bool hitCactus = !flying_ && !swimming_ && !obstacleIsFlyer_ &&
                                   overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                            obstacleX_ + 2.0f, groundY_ - 22.0f, obstacleX_ + 13.0f, groundY_);
            const bool hitFlyer = !swimming_ && obstacleIsFlyer_ &&
                                  overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                           obstacleX_ + 2.0f, flyerTopY_, obstacleX_ + 20.0f, flyerTopY_ + 12.0f);
            const bool hitShark = swimming_ &&
                                  overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                           obstacleX_ + 2.0f, sharkTopY_,
                                           obstacleX_ + kSharkWidth, sharkTopY_ + kSharkHeight);
            if (hitCactus || hitFlyer || hitShark)
            {
                gameOver_ = true;
                playTone(170.0f, 0.18f);
            }

            const float obstacleLeftLimit = swimming_ ? -kSharkWidth : -24.0f;
            if (obstacleX_ < obstacleLeftLimit)
            {
                ++obstacleCount_;
                if (flying_)
                {
                    obstacleIsFlyer_ = true;
                    flyerTopY_ = 32.0f + static_cast<float>((obstacleCount_ % 4U) * 26U);
                }
                else if (swimming_)
                {
                    obstacleIsFlyer_ = false;
                    sharkTopY_ = 32.0f + static_cast<float>((obstacleCount_ % 4U) * 28U);
                }
                else
                {
                    obstacleIsFlyer_ = (obstacleCount_ % 2U) == 1U;
                    flyerTopY_ = groundY_ - 33.0f;
                }
                obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth()) +
                             94.0f + static_cast<float>((obstacleCount_ % 3U) * 22U);
            }

            const float portalWidth = portalIsPuddle_ ? kPuddlePortalWidth : kCloudPlatformWidth;
            if (portalActive_ && portalX_ < -portalWidth)
            {
                portalActive_ = false;
            }

            if (!portalActive_ && portalPending_ && !flying_ && !swimming_)
            {
                spawnPortal(pendingPortalIsPuddle_);
                portalPending_ = false;
            }

            while (score_ >= nextPortalScore_)
            {
                nextPortalScore_ += 321;
                const bool isPuddle = nextPortalIsPuddle();
                if (portalActive_ || flying_ || swimming_ || portalPending_)
                {
                    portalPending_ = true;
                    pendingPortalIsPuddle_ = isPuddle;
                }
                else
                {
                    spawnPortal(isPuddle);
                }
            }
        }
    }

    void GameShellScene::draw(gfx::Renderer &renderer)
    {
        const int width = renderer.getLogicalWidth();
        const int height = renderer.getLogicalHeight();
        const int floorY = static_cast<int>(groundY_);
        const int playerFeet = static_cast<int>(playerFeetY_);
        const bool crouching = !flying_ && !swimming_ && onGround_ &&
                               (hardwareCrouchDown_ ||
                                engine.getInputManager().isButtonDown(static_cast<uint8_t>(GameButton::Down)));
        const int playerX = static_cast<int>(playerX_);
        const int obstacleX = static_cast<int>(obstacleX_);

        renderer.drawFilledRectangle(0, 0, width, height, gfx::Color::Navy);
        if (!swimming_)
        {
            renderer.drawFilledCircle(width - 26, 28, 10, gfx::Color::Yellow);
        }

        if (swimming_)
        {
            const int waveOffset = static_cast<int>(worldDistance_ / 3.0f) % 40;
            for (int y = 24; y < height; y += 32)
            {
                renderer.drawLine(0, y, width - 1, y, gfx::Color::Blue);
            }
            for (int x = -waveOffset; x < width; x += 40)
            {
                renderer.drawLine(x, 20, x + 17, 20, gfx::Color::Cyan);
            }

            const int bubbleRise = static_cast<int>(aliveTimeSeconds_ * 18.0f);
            const int bubbleScroll = static_cast<int>(worldDistance_ / 9.0f) % width;
            for (int i = 0; i < 8; ++i)
            {
                const int bubbleX = (i * 37 - bubbleScroll + width) % width;
                const int bubbleY = height - ((bubbleRise + i * 27) % (height + 12));
                renderer.drawCircle(bubbleX, bubbleY, 2, gfx::Color::Cyan);
            }

            for (int x = 20; x < width; x += 54)
            {
                renderer.drawLine(x, height - 4, x, height - 22, gfx::Color::Orange);
                renderer.drawLine(x, height - 16, x - 8, height - 22, gfx::Color::Red);
                renderer.drawLine(x, height - 13, x + 7, height - 20, gfx::Color::Red);
                renderer.drawLine(x, height - 19, x + 6, height - 25, gfx::Color::Orange);
            }

            for (int i = 0; i < 5; ++i)
            {
                const int baseX = 12 + i * 49;
                const float phase = aliveTimeSeconds_ * 3.0f + static_cast<float>(i) * 1.7f;
                const int midX = baseX + static_cast<int>(std::sin(phase) * 5.0f);
                const int tipX = baseX + static_cast<int>(std::sin(phase + 1.2f) * 8.0f);
                renderer.drawLine(baseX, height - 5, midX, height - 32, gfx::Color::Green);
                renderer.drawLine(midX, height - 32, tipX, height - 57, gfx::Color::LightGreen);
                renderer.drawLine(midX, height - 28, midX - 8, height - 36, gfx::Color::Green);
                renderer.drawLine(midX, height - 21, midX + 8, height - 29, gfx::Color::LightGreen);
            }
        }
        else if (flying_)
        {
            const int cloudTravel = static_cast<int>(worldDistance_ / 4.0f);
            for (int row = 0; row < 4; ++row)
            {
                const int cloudOffset = (cloudTravel + row * 21) % 64;
                const int cloudY = 18 + row * 40;
                for (int x = -cloudOffset; x < width; x += 64)
                {
                    renderer.drawFilledRectangle(x, cloudY + 5, 36, 8, gfx::Color::White);
                    renderer.drawFilledRectangle(x + 4, cloudY + 2, 11, 7, gfx::Color::White);
                    renderer.drawFilledRectangle(x + 13, cloudY, 14, 11, gfx::Color::White);
                    renderer.drawFilledRectangle(x + 25, cloudY + 3, 9, 6, gfx::Color::White);
                }
            }
        }
        else
        {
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
        }

        char scoreText[20];
        std::snprintf(scoreText, sizeof(scoreText), "SCORE %d", score_);
        renderer.drawText(scoreText, width - 66, 5, gfx::Color::Yellow, 1);

        if (swimming_)
        {
            const int sharkY = static_cast<int>(sharkTopY_);
            renderer.drawFilledRectangle(obstacleX + 8, sharkY + 6, 27, 9, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 8, sharkY + 6, obstacleX + 1, sharkY + 10, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 1, sharkY + 10, obstacleX + 8, sharkY + 15, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 18, sharkY + 6, obstacleX + 23, sharkY, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 23, sharkY, obstacleX + 29, sharkY + 6, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 20, sharkY + 14, obstacleX + 26, sharkY + 19, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 26, sharkY + 19, obstacleX + 31, sharkY + 14, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 34, sharkY + 10, obstacleX + 43, sharkY + 3, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 43, sharkY + 3, obstacleX + 41, sharkY + 10, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 41, sharkY + 10, obstacleX + 43, sharkY + 17, gfx::Color::Gray);
            renderer.drawLine(obstacleX + 43, sharkY + 17, obstacleX + 34, sharkY + 13, gfx::Color::Gray);
            renderer.drawFilledCircle(obstacleX + 8, sharkY + 8, 1, gfx::Color::Black);
            renderer.drawLine(obstacleX + 4, sharkY + 12, obstacleX + 10, sharkY + 13, gfx::Color::White);
        }
        else if (obstacleIsFlyer_)
        {
            const int flyerTop = static_cast<int>(flyerTopY_);
            renderer.drawLine(obstacleX + 10, flyerTop + 7, obstacleX + 3, flyerTop, gfx::Color::Orange);
            renderer.drawLine(obstacleX + 3, flyerTop, obstacleX + 6, flyerTop + 9, gfx::Color::Orange);
            renderer.drawLine(obstacleX + 11, flyerTop + 7, obstacleX + 18, flyerTop, gfx::Color::Orange);
            renderer.drawLine(obstacleX + 18, flyerTop, obstacleX + 16, flyerTop + 9, gfx::Color::Orange);
            renderer.drawFilledRectangle(obstacleX + 5, flyerTop + 6, 12, 4, gfx::Color::Orange);
            renderer.drawFilledRectangle(obstacleX + 15, flyerTop + 5, 5, 3, gfx::Color::Yellow);
        }
        else
        {
            renderer.drawFilledRectangle(obstacleX + 5, floorY - 22, 7, 22, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX, floorY - 15, 6, 4, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX, floorY - 19, 4, 8, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX + 11, floorY - 12, 6, 4, gfx::Color::LightGreen);
            renderer.drawFilledRectangle(obstacleX + 13, floorY - 16, 4, 7, gfx::Color::LightGreen);
        }

        if (portalActive_ && !flying_ && !swimming_)
        {
            const int portalX = static_cast<int>(portalX_);
            if (portalIsPuddle_)
            {
                renderer.drawFilledRectangle(portalX, floorY - static_cast<int>(kPuddlePortalHeight),
                                             static_cast<int>(kPuddlePortalWidth),
                                             static_cast<int>(kPuddlePortalHeight), gfx::Color::Blue);
                renderer.drawLine(portalX + 5, floorY - 6, portalX + 20, floorY - 7, gfx::Color::Cyan);
                renderer.drawLine(portalX + 27, floorY - 7, portalX + 43, floorY - 6, gfx::Color::Cyan);
            }
            else
            {
                const int cloudTop = floorY - static_cast<int>(kCloudPlatformHeight);
                renderer.drawFilledRectangle(portalX, cloudTop, static_cast<int>(kCloudPlatformWidth), 9,
                                             gfx::Color::White);
                renderer.drawFilledRectangle(portalX + 4, cloudTop - 5, 14, 7, gfx::Color::White);
                renderer.drawFilledRectangle(portalX + 17, cloudTop - 10, 20, 12, gfx::Color::White);
                renderer.drawFilledRectangle(portalX + 38, cloudTop - 4, 14, 7, gfx::Color::White);
            }
        }

        const int animationFrame = static_cast<int>(aliveTimeSeconds_ * 8.0f) % 4;
        if (swimming_)
        {
            renderer.drawSprite(sprites::kDinoSwimmingFrames[animationFrame], playerX,
                                playerFeet - sprites::kSwimmingHeight, 0, false);
        }
        else if (flying_)
        {
            renderer.drawSprite(sprites::kDinoFlyingFrames[animationFrame], playerX,
                                playerFeet - sprites::kFlyingHeight, 0, false);
        }
        else if (crouching)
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
