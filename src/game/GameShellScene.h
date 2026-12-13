#pragma once

#include <core/Scene.h>
#include <graphics/Renderer.h>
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
    uint32_t portalRandomState_ = 0xA341316Cu;
    uint32_t obstacleCount_ = 0;
    int score_ = 0;

    void triggerJump();
    bool nextPortalIsPuddle();
    void spawnPortal(bool isPuddle);
    void playTone(float freqHz, float durationSec);
};

} // namespace game
