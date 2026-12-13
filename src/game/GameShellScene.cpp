#include "game/GameShellScene.h"
#include "game/DinoSprites.h"
#include "game/EnemySprites.h"
#include "game/GameMusic.h"
#include "game/TrexSprites.h"

#include <audio/AudioEngine.h>
#include <audio/AudioTypes.h>
#include <core/Engine.h>
#include <graphics/Color.h>
#include <input/InputManager.h>
#include <input/TouchEventTypes.h>

#if defined(PLATFORM_ESP32S3)
#include "drivers/esp32/BoardHardware.h"
#include <Preferences.h>
#include <esp_system.h>
#else
#include <chrono>
#endif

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
        constexpr float kMaxJumpHoldMs = 550.0f;
        constexpr float kWalkingHitboxHeight = 36.0f;
        constexpr float kCrawlingHitboxHeight = 16.0f;
        constexpr float kFlyingHitboxHeight = 36.0f;
        constexpr float kSwimmingHitboxHeight = 36.0f;
        constexpr float kCloudPlatformHeight = 34.0f;
        constexpr float kCloudPlatformWidth = 56.0f;
        constexpr float kPuddlePortalWidth = 48.0f;
        constexpr float kPuddlePortalHeight = 6.0f;
        constexpr float kSharkWidth = 46.0f;
        constexpr float kSharkHeight = 22.0f;
        constexpr float kTrexHitboxWidth = 44.0f;
        constexpr float kTrexHitboxHeight = 30.0f;
        constexpr float kPterodactylHitboxWidth = 36.0f;
        constexpr float kPterodactylHitboxHeight = 26.0f;
        constexpr float kGroundFlyerTopOffset = kPterodactylHitboxHeight +
                                                kCrawlingHitboxHeight + 2.0f;
        constexpr float kFlightVerticalSpeed = 100.0f;
        constexpr float kSwimVerticalSpeed = 100.0f;
        constexpr float kTrexSpeedMultiplier = 1.5f;
        constexpr float kFlyerSpeedMultiplier = 2.0f;
        constexpr float kAerialHazardMinTopY = 32.0f;
        constexpr uint32_t kAerialHazardTopRange = 79U;
        constexpr float kAquaticHazardMinTopY = 32.0f;
        constexpr uint32_t kAquaticHazardTopRange = 85U;
        constexpr float kObstacleMinSpacing = 94.0f;
        constexpr uint32_t kObstacleSpacingRange = 45U;
        constexpr int kAudioButtonX = 4;
        constexpr int kAudioButtonY = 4;
        constexpr int kAudioButtonWidth = 44;
        constexpr int kAudioButtonHeight = 16;
        constexpr int kAudioPanelWidth = 180;
        constexpr int kAudioPanelHeight = 132;
        constexpr int kAudioSliderWidth = 72;
        constexpr int kAudioDoneWidth = 50;
        constexpr int kAudioDoneHeight = 18;

        struct AudioMenuLayout
        {
            int panelX;
            int panelY;
            int sliderX;
            int musicTrackY;
            int effectsTrackY;
            int doneX;
            int doneY;
        };

        AudioMenuLayout audioMenuLayout(int screenWidth, int screenHeight)
        {
            const int panelX = (screenWidth - kAudioPanelWidth) / 2;
            const int panelY = (screenHeight - kAudioPanelHeight) / 2;
            return {
                panelX,
                panelY,
                panelX + 70,
                panelY + 45,
                panelY + 73,
                panelX + (kAudioPanelWidth - kAudioDoneWidth) / 2,
                panelY + 103};
        }

        bool containsPoint(int x, int y, int left, int top, int width, int height)
        {
            return x >= left && x < left + width && y >= top && y < top + height;
        }

        uint8_t sliderStepFromX(int x, int sliderX)
        {
            const int clampedX = std::clamp(x, sliderX, sliderX + kAudioSliderWidth);
            return static_cast<uint8_t>(
                ((clampedX - sliderX) * 10 + kAudioSliderWidth / 2) / kAudioSliderWidth);
        }

        bool overlaps(float leftA, float topA, float rightA, float bottomA,
                      float leftB, float topB, float rightB, float bottomB)
        {
            return leftA < rightB && rightA > leftB &&
                   topA < bottomB && bottomA > topB;
        }

        void loadPersistentState(uint8_t &musicVolume, uint8_t &effectsVolume, int &highScore)
        {
#if defined(PLATFORM_ESP32S3)
            Preferences preferences;
            if (!preferences.begin("dino-runner", true))
            {
                Serial.println("[game] Could not open saved settings; using defaults");
                return;
            }

            const uint8_t storedMusicVolume = preferences.getUChar("music", musicVolume);
            const uint8_t storedEffectsVolume = preferences.getUChar("effects", effectsVolume);
            const int storedHighScore = preferences.getInt("best", highScore);
            preferences.end();

            if (storedMusicVolume <= 10)
            {
                musicVolume = storedMusicVolume;
            }
            else
            {
                Serial.println("[game] Ignoring invalid saved music volume");
            }

            if (storedEffectsVolume <= 10)
            {
                effectsVolume = storedEffectsVolume;
            }
            else
            {
                Serial.println("[game] Ignoring invalid saved SFX volume");
            }

            if (storedHighScore >= 0)
            {
                highScore = storedHighScore;
            }
            else
            {
                Serial.println("[game] Ignoring invalid saved high score");
            }
#else
            (void)musicVolume;
            (void)effectsVolume;
            (void)highScore;
#endif
        }

        void savePersistentVolumes(uint8_t musicVolume, uint8_t effectsVolume)
        {
#if defined(PLATFORM_ESP32S3)
            Preferences preferences;
            if (!preferences.begin("dino-runner", false))
            {
                Serial.println("[game] Could not open settings storage");
                return;
            }

            const bool musicSaved =
                preferences.putUChar("music", musicVolume) == sizeof(musicVolume);
            const bool effectsSaved =
                preferences.putUChar("effects", effectsVolume) == sizeof(effectsVolume);
            preferences.end();

            if (!musicSaved || !effectsSaved)
            {
                Serial.println("[game] Failed to save volume settings");
            }
#else
            (void)musicVolume;
            (void)effectsVolume;
#endif
        }

        void savePersistentHighScore(int highScore)
        {
#if defined(PLATFORM_ESP32S3)
            Preferences preferences;
            if (!preferences.begin("dino-runner", false))
            {
                Serial.println("[game] Could not open high-score storage");
                return;
            }

            const bool saved = preferences.putInt("best", highScore) == sizeof(highScore);
            preferences.end();
            if (!saved)
            {
                Serial.println("[game] Failed to save high score");
            }
#else
            (void)highScore;
#endif
        }

    } // namespace

    void GameShellScene::init()
    {
        Scene::init();
        groundY_ = static_cast<float>(engine.getRenderer().getLogicalHeight() - 24);
        gfx::setSpriteCustomPaletteSlot(sprites::kTrexPaletteSlot, sprites::trexRgb565Palette);
#if defined(PLATFORM_ESP32S3)
        portalRandomState_ = esp_random();
#else
        portalRandomState_ = static_cast<uint32_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
#endif
        if (portalRandomState_ == 0)
        {
            portalRandomState_ = 0xA341316CU;
        }
#if PIXELROOT32_ENABLE_AUDIO
        engine.getAudioEngine().setMasterVolume(1.0f);
#endif
        loadPersistentState(musicVolumeStep_, effectsVolumeStep_, highScore_);
        resetRunner();
        started_ = false;
    }

    void GameShellScene::resetRunner()
    {
        saveHighScoreIfNeeded();
        playerX_ = 30.0f;
        playerFeetY_ = groundY_;
        playerVy_ = 0.0f;
        jumpHoldMs_ = 0.0f;
        obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 52);
        flyerTopY_ = groundY_ - kGroundFlyerTopOffset;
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
        obstacleIsFlyer_ = (nextRandomValue() & 1U) != 0;
        portalActive_ = false;
        portalIsPuddle_ = false;
        portalPending_ = false;
        pendingPortalIsPuddle_ = false;
        obstaclePassed_ = false;
        crawlStepHigh_ = false;
        crawlSfxCooldownMs_ = 0.0f;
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
        playTone(360.0f, 0.13f, 0.24f, 680.0f);
    }

    bool GameShellScene::nextPortalIsPuddle()
    {
        return (nextRandomValue() & 0x80000000U) != 0;
    }

    uint32_t GameShellScene::nextRandomValue()
    {
        portalRandomState_ ^= portalRandomState_ << 13;
        portalRandomState_ ^= portalRandomState_ >> 17;
        portalRandomState_ ^= portalRandomState_ << 5;
        return portalRandomState_;
    }

    void GameShellScene::spawnPortal(bool isPuddle)
    {
        portalActive_ = true;
        portalIsPuddle_ = isPuddle;
        portalX_ = std::max(
            static_cast<float>(engine.getRenderer().getLogicalWidth() + 70),
            obstacleX_ + 100.0f);
    }

    void GameShellScene::updateMusicTheme()
    {
#if PIXELROOT32_ENABLE_AUDIO
        const MusicTheme desiredTheme = !started_ || gameOver_ ? MusicTheme::None :
                                        swimming_ ? MusicTheme::Sea :
                                        flying_ ? MusicTheme::Air : MusicTheme::Land;
        if (desiredTheme == musicTheme_)
        {
            return;
        }

        auto &musicPlayer = engine.getMusicPlayer();
        if (desiredTheme == MusicTheme::None)
        {
            musicPlayer.stop();
        }
        else
        {
            startMusicTheme(desiredTheme);
        }
        musicTheme_ = desiredTheme;
#endif
    }

    void GameShellScene::startMusicTheme(MusicTheme theme)
    {
#if PIXELROOT32_ENABLE_AUDIO
        auto &musicPlayer = engine.getMusicPlayer();
        if (musicVolumeStep_ == 0)
        {
            musicPlayer.stop();
            appliedMusicVolumeStep_ = 0;
            return;
        }

        if (theme == MusicTheme::Air)
        {
            musicPlayer.setBPM(116.0f);
            musicPlayer.play(music::airTrack(musicVolumeStep_));
        }
        else if (theme == MusicTheme::Sea)
        {
            musicPlayer.setBPM(88.0f);
            musicPlayer.play(music::seaTrack(musicVolumeStep_));
        }
        else if (theme == MusicTheme::Land)
        {
            musicPlayer.setBPM(132.0f);
            musicPlayer.play(music::landTrack(musicVolumeStep_));
        }
        appliedMusicVolumeStep_ = musicVolumeStep_;
#else
        (void)theme;
#endif
    }

    void GameShellScene::applyMusicVolume()
    {
        if (musicTheme_ != MusicTheme::None &&
            musicVolumeStep_ != appliedMusicVolumeStep_)
        {
            startMusicTheme(musicTheme_);
        }
    }

    void GameShellScene::saveHighScoreIfNeeded()
    {
        if (score_ > highScore_)
        {
            highScore_ = score_;
            savePersistentHighScore(highScore_);
        }
    }

    void GameShellScene::playTone(float freqHz, float durationSec, float volume,
                                  float sweepEndHz)
    {
#if PIXELROOT32_ENABLE_AUDIO
        audio::AudioEvent event{};
        event.type = audio::WaveType::PULSE;
        event.frequency = freqHz;
        event.duration = durationSec;
        event.volume = volume * (static_cast<float>(effectsVolumeStep_) / 10.0f);
        event.duty = 0.5f;
        if (sweepEndHz > 0.0f)
        {
            event.sweepEndHz = sweepEndHz;
            event.sweepDurationSec = durationSec;
        }
        engine.getAudioEngine().playEvent(event);
#else
        (void)freqHz;
        (void)durationSec;
        (void)volume;
        (void)sweepEndHz;
#endif
    }

    void GameShellScene::onUnconsumedTouchEvent(const input::TouchEvent &event)
    {
        if (event.id != 0)
        {
            return;
        }

        const int screenWidth = engine.getRenderer().getLogicalWidth();
        const int screenHeight = engine.getRenderer().getLogicalHeight();
        const AudioMenuLayout layout = audioMenuLayout(screenWidth, screenHeight);
        const auto eventType = event.getType();

        if (settingsMenuOpen_)
        {
            if (eventType == input::TouchEventType::TouchDown)
            {
                if (containsPoint(event.x, event.y, layout.doneX, layout.doneY,
                                  kAudioDoneWidth, kAudioDoneHeight))
                {
                    settingsMenuOpen_ = false;
                    activeVolumeSlider_ = VolumeSlider::None;
                    applyMusicVolume();
                    savePersistentVolumes(musicVolumeStep_, effectsVolumeStep_);
                    return;
                }

                if (containsPoint(event.x, event.y, layout.panelX + 8,
                                  layout.musicTrackY - 9, kAudioPanelWidth - 16, 20))
                {
                    activeVolumeSlider_ = VolumeSlider::Music;
                    musicVolumeStep_ = sliderStepFromX(event.x, layout.sliderX);
                }
                else if (containsPoint(event.x, event.y, layout.panelX + 8,
                                       layout.effectsTrackY - 9, kAudioPanelWidth - 16, 20))
                {
                    activeVolumeSlider_ = VolumeSlider::Effects;
                    effectsVolumeStep_ = sliderStepFromX(event.x, layout.sliderX);
                }
                return;
            }

            if (activeVolumeSlider_ != VolumeSlider::None &&
                (eventType == input::TouchEventType::DragMove ||
                 eventType == input::TouchEventType::DragStart))
            {
                const uint8_t step = sliderStepFromX(event.x, layout.sliderX);
                if (activeVolumeSlider_ == VolumeSlider::Music)
                {
                    musicVolumeStep_ = step;
                }
                else
                {
                    effectsVolumeStep_ = step;
                }
                return;
            }

            if (activeVolumeSlider_ != VolumeSlider::None &&
                (eventType == input::TouchEventType::TouchUp ||
                 eventType == input::TouchEventType::DragEnd))
            {
                const uint8_t step = sliderStepFromX(event.x, layout.sliderX);
                if (activeVolumeSlider_ == VolumeSlider::Music)
                {
                    musicVolumeStep_ = step;
                    applyMusicVolume();
                }
                else
                {
                    effectsVolumeStep_ = step;
                }
                savePersistentVolumes(musicVolumeStep_, effectsVolumeStep_);
                activeVolumeSlider_ = VolumeSlider::None;
            }
            return;
        }

        if (eventType == input::TouchEventType::TouchDown)
        {
            if (containsPoint(event.x, event.y, kAudioButtonX, kAudioButtonY,
                              kAudioButtonWidth, kAudioButtonHeight))
            {
                settingsMenuOpen_ = true;
                activeVolumeSlider_ = VolumeSlider::None;
            }
            else if (!started_ || gameOver_)
            {
                resetRunner();
            }
        }
    }

    void GameShellScene::update(unsigned long deltaTime)
    {
        Scene::update(deltaTime);

        const float dt = static_cast<float>(deltaTime) * 0.001f;
#if defined(PLATFORM_ESP32S3)
        batteryRefreshElapsedMs_ += static_cast<uint32_t>(deltaTime);
        if (batteryRefreshElapsedMs_ >= 10000U)
        {
            batteryRefreshElapsedMs_ = 0;
            const int batteryPercent = drivers::esp32::BoardHardware::getBatteryPercent();
            batteryPercent_ = batteryPercent >= 0 && batteryPercent <= 100 ? batteryPercent : -1;
        }
#endif
        auto &inputMgr = engine.getInputManager();

        if (!settingsMenuOpen_ &&
            inputMgr.isButtonPressed(static_cast<uint8_t>(GameButton::Alt)))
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
        if (!settingsMenuOpen_ && jumpPressed && started_ && !gameOver_ && !flying_ && !swimming_)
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
                flyerTopY_ = kAerialHazardMinTopY +
                             static_cast<float>(nextRandomValue() % kAerialHazardTopRange);
                obstaclePassed_ = false;
                playTone(520.0f, 0.16f, 0.22f, 960.0f);
            }
            else
            {
                triggerJump();
            }
        }

        if (started_ && !gameOver_ && !settingsMenuOpen_)
        {
            aliveTimeSeconds_ += dt;
            const bool crouching = !flying_ && !swimming_ && onGround_ && downHeld;
            const float runSpeed = std::min(500.0f, 50.0f + aliveTimeSeconds_ * 0.5f);
            const float worldSpeed = crouching ? runSpeed * 0.55f : runSpeed;

            const float obstacleSpeedMultiplier = swimming_ ? 1.0f :
                                                  obstacleIsFlyer_ ? kFlyerSpeedMultiplier :
                                                  kTrexSpeedMultiplier;
            obstacleX_ -= worldSpeed * obstacleSpeedMultiplier * dt;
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
                    flyerTopY_ = groundY_ - kGroundFlyerTopOffset;
                    obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 70);
                    obstaclePassed_ = false;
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
                    flyerTopY_ = groundY_ - kGroundFlyerTopOffset;
                    obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth() + 70);
                    obstaclePassed_ = false;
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
                sharkTopY_ = kAquaticHazardMinTopY +
                             static_cast<float>(nextRandomValue() % kAquaticHazardTopRange);
                obstaclePassed_ = false;
            }

            if (isCrouching && !swimming_)
            {
                if (crawlSfxCooldownMs_ <= 0.0f)
                {
                    playTone(crawlStepHigh_ ? 150.0f : 125.0f, 0.045f, 0.12f);
                    crawlStepHigh_ = !crawlStepHigh_;
                    crawlSfxCooldownMs_ = 380.0f;
                }
                crawlSfxCooldownMs_ =
                    std::max(0.0f, crawlSfxCooldownMs_ - static_cast<float>(deltaTime));
            }
            else
            {
                crawlSfxCooldownMs_ = 0.0f;
            }

            const float playerHeight = swimming_ ? kSwimmingHitboxHeight :
                                       flying_ ? kFlyingHitboxHeight :
                                       isCrouching ? kCrawlingHitboxHeight : kWalkingHitboxHeight;
            const float playerTop = playerFeetY_ - playerHeight;
            const bool hitTrex = !flying_ && !swimming_ && !obstacleIsFlyer_ &&
                                   overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                            obstacleX_ + 2.0f, groundY_ - kTrexHitboxHeight,
                                            obstacleX_ + kTrexHitboxWidth, groundY_);
            const bool hitFlyer = !swimming_ && obstacleIsFlyer_ &&
                                  overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                           obstacleX_ + 2.0f, flyerTopY_,
                                           obstacleX_ + kPterodactylHitboxWidth,
                                           flyerTopY_ + kPterodactylHitboxHeight);
            const bool hitShark = swimming_ &&
                                  overlaps(playerX_ + 3.0f, playerTop, playerX_ + 23.0f, playerFeetY_,
                                           obstacleX_ + 2.0f, sharkTopY_,
                                           obstacleX_ + kSharkWidth, sharkTopY_ + kSharkHeight);
            if (hitTrex || hitFlyer || hitShark)
            {
                gameOver_ = true;
                saveHighScoreIfNeeded();
                playTone(210.0f, 0.24f, 0.25f, 70.0f);
            }

            const float obstacleWidth = swimming_ ? kSharkWidth :
                                        obstacleIsFlyer_ ? kPterodactylHitboxWidth :
                                        kTrexHitboxWidth;
            if (!gameOver_ && !obstaclePassed_ &&
                obstacleX_ + obstacleWidth < playerX_)
            {
                obstaclePassed_ = true;
                playTone(680.0f, 0.11f, 0.2f, 980.0f);
            }

            const float obstacleLeftLimit = swimming_ ? -kSharkWidth :
                                            obstacleIsFlyer_ ? -sprites::kPterodactylWidth :
                                            -sprites::kTrexWidth;
            if (obstacleX_ < obstacleLeftLimit)
            {
                ++obstacleCount_;
                if (flying_)
                {
                    obstacleIsFlyer_ = true;
                    flyerTopY_ = kAerialHazardMinTopY +
                                 static_cast<float>(nextRandomValue() % kAerialHazardTopRange);
                }
                else if (swimming_)
                {
                    obstacleIsFlyer_ = false;
                    sharkTopY_ = kAquaticHazardMinTopY +
                                 static_cast<float>(nextRandomValue() % kAquaticHazardTopRange);
                }
                else
                {
                    obstacleIsFlyer_ = (nextRandomValue() & 1U) != 0;
                    flyerTopY_ = groundY_ - kGroundFlyerTopOffset;
                }
                obstacleX_ = static_cast<float>(engine.getRenderer().getLogicalWidth()) +
                             kObstacleMinSpacing +
                             static_cast<float>(nextRandomValue() % kObstacleSpacingRange);
                obstaclePassed_ = false;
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

        updateMusicTheme();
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
            constexpr float kWaveCycle = 6.28318530718f;
            const float waveScroll = worldDistance_ / 3.0f;
            for (int row = 0, y = 24; y < height; ++row, y += 32)
            {
                const float wavelength = 24.0f + static_cast<float>(row) * 7.0f;
                const float rowPhase = static_cast<float>(row) * 1.1f;
                int previousX = 0;
                int previousY = y + static_cast<int>(
                    std::lround(std::sin(rowPhase + waveScroll * kWaveCycle / wavelength) * 3.0f));
                while (previousX < width - 1)
                {
                    const int nextX = std::min(previousX + 8, width - 1);
                    const float phase = rowPhase +
                        (static_cast<float>(nextX) + waveScroll) * kWaveCycle / wavelength;
                    const int nextY = y + static_cast<int>(std::lround(std::sin(phase) * 3.0f));
                    renderer.drawLine(previousX, previousY, nextX, nextY, gfx::Color::Blue);
                    previousX = nextX;
                    previousY = nextY;
                }
            }
            const int waveOffset = static_cast<int>(waveScroll) % 40;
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
#if defined(PLATFORM_ESP32S3)
        if (batteryPercent_ >= 0)
        {
            const int batteryX = width - 112;
            constexpr int batteryY = 6;
            const gfx::Color batteryColor = batteryPercent_ <= 20 ? gfx::Color::Red :
                                            batteryPercent_ <= 50 ? gfx::Color::Yellow :
                                                                    gfx::Color::Green;
            renderer.drawRectangle(batteryX, batteryY, 16, 9, gfx::Color::White);
            renderer.drawFilledRectangle(batteryX + 16, batteryY + 2, 2, 5,
                                         gfx::Color::White);
            renderer.drawFilledRectangle(batteryX + 2, batteryY + 2,
                                         12 * batteryPercent_ / 100, 5, batteryColor);
            char batteryText[5];
            std::snprintf(batteryText, sizeof(batteryText), "%d%%", batteryPercent_);
            renderer.drawText(batteryText, batteryX + 21, batteryY + 1,
                              batteryColor, 1);
        }
#endif
        renderer.drawFilledRectangle(kAudioButtonX, kAudioButtonY, kAudioButtonWidth,
                                     kAudioButtonHeight, gfx::Color::Black);
        renderer.drawRectangle(kAudioButtonX, kAudioButtonY, kAudioButtonWidth,
                               kAudioButtonHeight, gfx::Color::White);
        renderer.drawText("AUDIO", kAudioButtonX + 7, kAudioButtonY + 4,
                          gfx::Color::White, 1);

        const int animationFrame = static_cast<int>(aliveTimeSeconds_ * 8.0f) % 4;
        if (swimming_)
        {
            renderer.drawSprite(sprites::kMegalodonFrames[animationFrame], obstacleX,
                                static_cast<int>(sharkTopY_) - 12, 0, false);
        }
        else if (obstacleIsFlyer_)
        {
            renderer.drawSprite(sprites::kPterodactylFrames[animationFrame], obstacleX - 3,
                                static_cast<int>(flyerTopY_) - 12, 0, false);
        }
        else
        {
            renderer.drawSprite(sprites::kTrexFrames[animationFrame], obstacleX,
                                floorY - sprites::kTrexHeight, sprites::kTrexPaletteSlot, false);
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
            char highScoreText[24];
            std::snprintf(highScoreText, sizeof(highScoreText), "BEST %d", highScore_);
            renderer.drawTextCentered(highScoreText, height / 2 + 11, gfx::Color::Cyan, 1);
        }
        else if (gameOver_)
        {
            renderer.drawFilledRectangle(width / 2 - 72, height / 2 - 26, 144, 54, gfx::Color::Black);
            renderer.drawRectangle(width / 2 - 72, height / 2 - 26, 144, 54, gfx::Color::Yellow);
            renderer.drawTextCentered("GAME OVER", height / 2 - 19, gfx::Color::Yellow, 1);
            renderer.drawTextCentered("TOUCH OR ENTER TO RETRY", height / 2 - 5, gfx::Color::White, 1);
            char highScoreText[24];
            std::snprintf(highScoreText, sizeof(highScoreText), "BEST %d", highScore_);
            renderer.drawTextCentered(highScoreText, height / 2 + 9, gfx::Color::Cyan, 1);
        }

        if (settingsMenuOpen_)
        {
            const AudioMenuLayout layout = audioMenuLayout(width, height);
            renderer.drawFilledRectangle(0, 0, width, height, gfx::Color::Black);
            renderer.drawFilledRectangle(layout.panelX, layout.panelY, kAudioPanelWidth,
                                         kAudioPanelHeight, gfx::Color::DarkGreen);
            renderer.drawRectangle(layout.panelX, layout.panelY, kAudioPanelWidth,
                                   kAudioPanelHeight, gfx::Color::Yellow);
            renderer.drawTextCentered("AUDIO VOLUME", layout.panelY + 9,
                                      gfx::Color::Yellow, 1);

            renderer.drawText("MUSIC", layout.panelX + 12, layout.musicTrackY - 8,
                              gfx::Color::White, 1);
            renderer.drawText("SFX", layout.panelX + 12, layout.effectsTrackY - 8,
                              gfx::Color::White, 1);

            const auto drawSlider = [&](int trackY, uint8_t step)
            {
                renderer.drawFilledRectangle(layout.sliderX, trackY, kAudioSliderWidth,
                                             4, gfx::Color::Gray);
                const int fillWidth = kAudioSliderWidth * step / 10;
                renderer.drawFilledRectangle(layout.sliderX, trackY, fillWidth,
                                             4, gfx::Color::Cyan);
                renderer.drawFilledCircle(layout.sliderX + fillWidth, trackY + 2,
                                          4, gfx::Color::White);
                char valueText[6];
                std::snprintf(valueText, sizeof(valueText), "%u%%",
                              static_cast<unsigned>(step) * 10U);
                renderer.drawText(valueText, layout.sliderX + kAudioSliderWidth + 7,
                                  trackY - 3, gfx::Color::White, 1);
            };
            drawSlider(layout.musicTrackY, musicVolumeStep_);
            drawSlider(layout.effectsTrackY, effectsVolumeStep_);

            renderer.drawFilledRectangle(layout.doneX, layout.doneY, kAudioDoneWidth,
                                         kAudioDoneHeight, gfx::Color::Blue);
            renderer.drawRectangle(layout.doneX, layout.doneY, kAudioDoneWidth,
                                   kAudioDoneHeight, gfx::Color::White);
            renderer.drawTextCentered("DONE", layout.doneY + 5, gfx::Color::White, 1);
        }

        Scene::draw(renderer);
    }

} // namespace game
