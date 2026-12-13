#pragma once

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include <core/Scene.h>
#include <graphics/Renderer.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <input/TouchEvent.h>

#include <cstdint>

namespace game {

enum class GameButton : uint8_t {
    Action = 0,
    Up     = 1,
    Down   = 2,
    Left   = 3,
    Right  = 4,
    Alt    = 5
};

enum class MusicTheme : uint8_t {
    None,
    Land,
    Air,
    Sea
};

enum class VolumeSlider : uint8_t {
    None,
    Music,
    Effects
};

class GameShellScene : public pixelroot32::core::Scene {
public:
    void init() override;
    void update(unsigned long deltaTime) override;
    void draw(pixelroot32::graphics::Renderer& renderer) override;
    void onUnconsumedTouchEvent(const pixelroot32::input::TouchEvent& event) override;

    void setHardwareCrouchDown(bool isDown);
    void resetRunner();

private:
    float playerX_ = 30.0f;
    float playerFeetY_ = 0.0f;
    float playerVy_ = 0.0f;
    float jumpHoldMs_ = 0.0f;
    float groundY_ = 0.0f;
    float obstacleX_ = 0.0f;
    float flyerTopY_ = 0.0f;
    float sharkTopY_ = 0.0f;
    float portalX_ = 0.0f;
    float worldDistance_ = 0.0f;
    float aliveTimeSeconds_ = 0.0f;
    int nextPortalScore_ = 321;
    bool onGround_ = true;
    bool onCloud_ = false;
    bool flying_ = false;
    bool swimming_ = false;
    bool started_ = false;
    bool gameOver_ = false;
    bool obstacleIsFlyer_ = false;
    bool portalActive_ = false;
    bool portalIsPuddle_ = false;
    bool portalPending_ = false;
    bool pendingPortalIsPuddle_ = false;
    bool hardwareCrouchDown_ = false;
    bool obstaclePassed_ = false;
    bool crawlStepHigh_ = false;
    bool settingsMenuOpen_ = false;
    uint32_t portalRandomState_ = 0xA341316Cu;
    uint32_t obstacleCount_ = 0;
    uint8_t musicVolumeStep_ = 6;
    uint8_t effectsVolumeStep_ = 6;
    uint8_t appliedMusicVolumeStep_ = 6;
    VolumeSlider activeVolumeSlider_ = VolumeSlider::None;
    float crawlSfxCooldownMs_ = 0.0f;
    MusicTheme musicTheme_ = MusicTheme::None;
    int score_ = 0;
    int highScore_ = 0;
#if defined(PLATFORM_ESP32S3)
    int batteryPercent_ = -1;
    uint32_t batteryRefreshElapsedMs_ = 10000U;
#endif

    void triggerJump();
    void updateMusicTheme();
    void startMusicTheme(MusicTheme theme);
    void applyMusicVolume();
    void saveHighScoreIfNeeded();
    uint32_t nextRandomValue();
    bool nextPortalIsPuddle();
    void spawnPortal(bool isPuddle);
    void playTone(float freqHz, float durationSec, float volume = 0.25f,
                  float sweepEndHz = 0.0f);
};

} // namespace game
