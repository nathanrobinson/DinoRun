#if !defined(PLATFORM_NATIVE)

#include "drivers/esp32/WaveshareAudioBackend.h"

#include "board/WaveshareAmoled18Pins.h"

#include <Arduino.h>
#include <Wire.h>
#include <audio/AudioEngine.h>

namespace drivers::esp32
{

    namespace pins = board::waveshare_amoled_18;

    WaveshareAudioBackend::WaveshareAudioBackend()
    {
    }

    WaveshareAudioBackend::~WaveshareAudioBackend()
    {
        if (audioTaskHandle_ != nullptr)
        {
            vTaskDelete(audioTaskHandle_);
            audioTaskHandle_ = nullptr;
        }
        i2s_.end();
        digitalWrite(pins::kAudioPaEn, LOW);
    }

    void WaveshareAudioBackend::init(pixelroot32::audio::AudioEngine *engine,
                                     const pixelroot32::platforms::PlatformCapabilities &caps)
    {
        if (engine == nullptr)
        {
            Serial.println("[Audio] Missing audio engine");
            return;
        }

        blockSize_ = engine->getBlockSize();
        if (blockSize_ <= 0 || blockSize_ > kMaxBlockSize)
        {
            Serial.printf("[Audio] Unsupported render block size: %d\n", blockSize_);
            return;
        }

        pinMode(pins::kAudioPaEn, OUTPUT);
        digitalWrite(pins::kAudioPaEn, LOW);
        i2s_.setPins(pins::kI2sBclk, pins::kI2sWs, pins::kI2sDout,
                     pins::kI2sDin, pins::kI2sMclk);
        if (!i2s_.begin(I2S_MODE_STD, static_cast<uint32_t>(kSampleRate),
                        I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO,
                        I2S_STD_SLOT_BOTH))
        {
            Serial.printf("[Audio] I2S initialization failed: %d\n", i2s_.lastError());
            return;
        }

        if (!configureCodec())
        {
            Serial.println("[Audio] ES8311 initialization failed");
            i2s_.end();
            return;
        }

        engine_ = engine;
        digitalWrite(pins::kAudioPaEn, HIGH);
        const BaseType_t taskCreated = xTaskCreatePinnedToCore(
            taskEntry, "GameAudio", 4096, this, caps.audioPriority,
            &audioTaskHandle_, caps.audioCoreId);
        if (taskCreated != pdPASS)
        {
            audioTaskHandle_ = nullptr;
            engine_ = nullptr;
            digitalWrite(pins::kAudioPaEn, LOW);
            i2s_.end();
            Serial.println("[Audio] Failed to create audio task");
        }
    }

    bool WaveshareAudioBackend::writeCodecRegister(uint8_t reg, uint8_t value)
    {
        Wire.beginTransmission(pins::kCodecEs8311Addr);
        Wire.write(reg);
        Wire.write(value);
        return Wire.endTransmission() == 0;
    }

    bool WaveshareAudioBackend::configureCodec()
    {
        // ES8311 slave-mode setup: 16-bit stereo at 22.05 kHz, with its clock
        // derived from I2S BCLK to match the board's I2S wiring.
        constexpr uint8_t registers[][2] = {
            {0x00, 0x1F}, {0x00, 0x00}, {0x00, 0x80},
            {0x01, 0xBF}, {0x02, 0x18}, {0x03, 0x10},
            {0x04, 0x10}, {0x05, 0x00}, {0x06, 0x03},
            {0x07, 0x00}, {0x08, 0xFF}, {0x09, 0x0C},
            {0x0A, 0x0C}, {0x0D, 0x01}, {0x0E, 0x02},
            {0x12, 0x00}, {0x13, 0x10}, {0x1C, 0x6A},
            {0x37, 0x08}, {0x32, 0xBF}};

        for (const auto &entry : registers)
        {
            if (!writeCodecRegister(entry[0], entry[1]))
            {
                Serial.printf("[Audio] ES8311 register write failed: 0x%02X\n", entry[0]);
                return false;
            }
        }
        return true;
    }

    void WaveshareAudioBackend::taskEntry(void *context)
    {
        static_cast<WaveshareAudioBackend *>(context)->audioTaskLoop();
    }

    void WaveshareAudioBackend::audioTaskLoop()
    {
        uint32_t writeFailures = 0;
        const size_t bytesToWrite =
            static_cast<size_t>(blockSize_) * 2U * sizeof(int16_t);
        while (true)
        {
            engine_->generateSamples(monoBuffer_, blockSize_);
            for (int i = 0; i < blockSize_; ++i)
            {
                stereoBuffer_[i * 2] = monoBuffer_[i];
                stereoBuffer_[i * 2 + 1] = monoBuffer_[i];
            }

            const size_t bytesWritten =
                i2s_.write(reinterpret_cast<const uint8_t *>(stereoBuffer_), bytesToWrite);
            if (bytesWritten != bytesToWrite && ++writeFailures % 100U == 0U)
            {
                Serial.printf("[Audio] Short I2S write (%u/%u bytes)\n",
                              static_cast<unsigned>(bytesWritten),
                              static_cast<unsigned>(bytesToWrite));
            }
        }
    }

} // namespace drivers::esp32

#endif
