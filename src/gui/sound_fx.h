#pragma once

namespace ua
{

// Tiny synthesized UI sounds. No audio files to ship: both effects are
// generated once as in-memory WAVs and played with PlaySound (winmm).
class SoundFX
{
public:
    static void click(); // button activation blip
    static void hover(); // quiet tick on hover edge
};

} // namespace ua
