#pragma once

#if !defined(PLATFORM_NATIVE)

#include <audio/AudioBackend.h>
#include <audio/AudioConfig.h>

#include <ESP_I2S.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdint>

namespace pixelroot32::audio
{
    class AudioEngine;
}

namespace drivers::esp32
{

    class WaveshareAudioBackend final : public pixelroot32::audio::AudioBackend
    {
    public:
        WaveshareAudioBackend();
        ~WaveshareAudioBackend() override;

        void init(pixelroot32::audio::AudioEngine *engine,
                  const pixelroot32::platforms::PlatformCapabilities &caps) override;
        int getSampleRate() const override { return kSampleRate; }

    private:
        static constexpr int kMaxBlockSize = pixelroot32::audio::PR32_AUDIO_MAX_BLOCK_SAMPLES;
        static constexpr int kSampleRate = 22050;

        static void taskEntry(void *context);
        void audioTaskLoop();
        bool configureCodec();
        bool writeCodecRegister(uint8_t reg, uint8_t value);

        I2SClass i2s_;
        pixelroot32::audio::AudioEngine *engine_ = nullptr;
        TaskHandle_t audioTaskHandle_ = nullptr;
        int blockSize_ = 0;
        int16_t monoBuffer_[kMaxBlockSize]{};
        int16_t stereoBuffer_[kMaxBlockSize * 2]{};
    };

} // namespace drivers::esp32

#endif
