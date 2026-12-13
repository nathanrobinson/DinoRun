#pragma once

#include <audio/AudioMusicTypes.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace game::music
{

    using pixelroot32::audio::MusicNote;
    using pixelroot32::audio::MusicTrack;
    using pixelroot32::audio::Note;
    using pixelroot32::audio::WaveType;

    constexpr MusicNote note(Note pitch, uint8_t octave, float beats, float volume)
    {
        return {pitch, octave, beats, volume, nullptr};
    }

    constexpr MusicNote rest(float beats)
    {
        return {Note::Rest, 0, beats, 0.0f, nullptr};
    }

    constexpr MusicNote kLandMelody[] = {
        note(Note::G, 4, 0.5f, 0.24f), note(Note::C, 5, 0.5f, 0.24f),
        note(Note::E, 5, 0.5f, 0.24f), note(Note::G, 5, 0.5f, 0.24f),
        note(Note::E, 5, 0.5f, 0.24f), note(Note::D, 5, 0.5f, 0.24f),
        note(Note::C, 5, 0.5f, 0.24f), rest(0.5f)};
    constexpr MusicNote kLandBass[] = {
        note(Note::C, 3, 1.0f, 0.16f), note(Note::A, 2, 1.0f, 0.16f),
        note(Note::F, 2, 1.0f, 0.16f), note(Note::G, 2, 1.0f, 0.16f)};
    constexpr MusicNote kAirMelody[] = {
        note(Note::G, 5, 0.5f, 0.22f), note(Note::E, 5, 0.5f, 0.22f),
        note(Note::G, 5, 0.5f, 0.22f), note(Note::C, 6, 0.5f, 0.22f),
        note(Note::B, 5, 0.5f, 0.22f), note(Note::G, 5, 0.5f, 0.22f),
        note(Note::E, 5, 0.5f, 0.22f), rest(0.5f)};
    constexpr MusicNote kAirBass[] = {
        note(Note::C, 3, 1.0f, 0.14f), note(Note::G, 2, 1.0f, 0.14f),
        note(Note::A, 2, 1.0f, 0.14f), note(Note::F, 2, 1.0f, 0.14f)};
    constexpr MusicNote kSeaMelody[] = {
        note(Note::C, 5, 1.0f, 0.20f), note(Note::E, 5, 0.5f, 0.20f),
        note(Note::G, 5, 0.5f, 0.20f), note(Note::E, 5, 1.0f, 0.20f),
        note(Note::D, 5, 0.5f, 0.20f), note(Note::C, 5, 0.5f, 0.20f),
        note(Note::A, 4, 1.0f, 0.20f), note(Note::C, 5, 1.0f, 0.20f),
        note(Note::G, 4, 1.0f, 0.20f), rest(1.0f)};
    constexpr MusicNote kSeaBass[] = {
        note(Note::C, 3, 2.0f, 0.13f), note(Note::G, 2, 2.0f, 0.13f),
        note(Note::A, 2, 2.0f, 0.13f), note(Note::F, 2, 2.0f, 0.13f)};
    template <uint8_t VolumeStep, size_t N>
    constexpr std::array<MusicNote, N> scaledNotes(const MusicNote (&source)[N])
    {
        std::array<MusicNote, N> result{};
        const float scale = static_cast<float>(VolumeStep) / 10.0f;
        for (size_t i = 0; i < N; ++i)
        {
            result[i] = source[i];
            result[i].volume *= scale;
        }
        return result;
    }

    template <int Step>
    struct LandTrackVariant
    {
        inline static constexpr auto melody = scaledNotes<Step>(kLandMelody);
        inline static constexpr auto bass = scaledNotes<Step>(kLandBass);
        inline static constexpr MusicTrack bassTrack{
            bass.data(), bass.size(), true, WaveType::TRIANGLE, 0.5f};
        inline static constexpr MusicTrack track{
            melody.data(), melody.size(), true, WaveType::PULSE, 0.25f, &bassTrack};
    };

    template <int Step>
    struct AirTrackVariant
    {
        inline static constexpr auto melody = scaledNotes<Step>(kAirMelody);
        inline static constexpr auto bass = scaledNotes<Step>(kAirBass);
        inline static constexpr MusicTrack bassTrack{
            bass.data(), bass.size(), true, WaveType::TRIANGLE, 0.5f};
        inline static constexpr MusicTrack track{
            melody.data(), melody.size(), true, WaveType::SINE, 0.5f, &bassTrack};
    };

    template <int Step>
    struct SeaTrackVariant
    {
        inline static constexpr auto melody = scaledNotes<Step>(kSeaMelody);
        inline static constexpr auto bass = scaledNotes<Step>(kSeaBass);
        inline static constexpr MusicTrack bassTrack{
            bass.data(), bass.size(), true, WaveType::SINE, 0.5f};
        inline static constexpr MusicTrack track{
            melody.data(), melody.size(), true, WaveType::TRIANGLE, 0.5f, &bassTrack};
    };

    template <template <int> class Variant>
    const MusicTrack &trackAtVolumeStep(uint8_t step)
    {
        static const MusicTrack *const tracks[] = {
            &Variant<1>::track, &Variant<2>::track, &Variant<3>::track,
            &Variant<4>::track, &Variant<5>::track, &Variant<6>::track,
            &Variant<7>::track, &Variant<8>::track, &Variant<9>::track,
            &Variant<10>::track};
        if (step < 1)
        {
            step = 1;
        }
        else if (step > 10)
        {
            step = 10;
        }
        return *tracks[step - 1];
    }

    inline const MusicTrack &landTrack(uint8_t step)
    {
        return trackAtVolumeStep<LandTrackVariant>(step);
    }

    inline const MusicTrack &airTrack(uint8_t step)
    {
        return trackAtVolumeStep<AirTrackVariant>(step);
    }

    inline const MusicTrack &seaTrack(uint8_t step)
    {
        return trackAtVolumeStep<SeaTrackVariant>(step);
    }

} // namespace game::music
