#include "gui/sound_fx.h"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ua
{
namespace
{

// Builds a mono 16-bit WAV (header + samples) in memory.
std::vector<uint8_t> makeWav(float freqStart, float freqEnd, float seconds, float gain)
{
    constexpr int rate = 22050;
    const int frames = static_cast<int>(rate * seconds);
    std::vector<uint8_t> wav;
    wav.resize(44 + static_cast<size_t>(frames) * 2);

    auto writeU32 = [&](size_t at, uint32_t v) {
        wav[at] = static_cast<uint8_t>(v);
        wav[at + 1] = static_cast<uint8_t>(v >> 8);
        wav[at + 2] = static_cast<uint8_t>(v >> 16);
        wav[at + 3] = static_cast<uint8_t>(v >> 24);
    };
    auto writeU16 = [&](size_t at, uint16_t v) {
        wav[at] = static_cast<uint8_t>(v);
        wav[at + 1] = static_cast<uint8_t>(v >> 8);
    };

    wav[0] = 'R'; wav[1] = 'I'; wav[2] = 'F'; wav[3] = 'F';
    writeU32(4, static_cast<uint32_t>(wav.size() - 8));
    wav[8] = 'W'; wav[9] = 'A'; wav[10] = 'V'; wav[11] = 'E';
    wav[12] = 'f'; wav[13] = 'm'; wav[14] = 't'; wav[15] = ' ';
    writeU32(16, 16);
    writeU16(20, 1);                    // PCM
    writeU16(22, 1);                    // mono
    writeU32(24, rate);
    writeU32(28, rate * 2);             // byte rate
    writeU16(32, 2);                    // block align
    writeU16(34, 16);                   // bits
    wav[36] = 'd'; wav[37] = 'a'; wav[38] = 't'; wav[39] = 'a';
    writeU32(40, static_cast<uint32_t>(frames * 2));

    float phase = 0.0f;
    for (int i = 0; i < frames; ++i)
    {
        const float t = static_cast<float>(i) / frames;
        const float freq = freqStart + (freqEnd - freqStart) * t;
        phase += 2.0f * 3.14159265f * freq / rate;
        const float envelope = std::exp(-5.0f * t) * (1.0f - t);
        const float sample = std::sin(phase) * envelope * gain;
        const int16_t pcm = static_cast<int16_t>(
            std::clamp(sample, -1.0f, 1.0f) * 32767.0f);
        writeU16(44 + static_cast<size_t>(i) * 2, static_cast<uint16_t>(pcm));
    }
    return wav;
}

void play(const std::vector<uint8_t>& wav)
{
    PlaySoundA(reinterpret_cast<LPCSTR>(wav.data()), nullptr,
               SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

} // namespace

void SoundFX::click()
{
    static const std::vector<uint8_t> wav = makeWav(1500.0f, 750.0f, 0.045f, 0.35f);
    play(wav);
}

void SoundFX::hover()
{
    static const std::vector<uint8_t> wav = makeWav(2600.0f, 2400.0f, 0.018f, 0.12f);
    play(wav);
}

} // namespace ua
