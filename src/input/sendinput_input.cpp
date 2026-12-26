#include "input/sendinput_input.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace ua
{

void SendInputInput::moveRelative(int dx, int dy)
{
    if (!m_ready)
        return;
    if (dx == 0 && dy == 0)
        return;

    // Same humanized delivery as the driver path: split into uneven
    // micro-steps with slight magnitude noise so repeated identical deltas
    // don't look stamped. SendInput takes LONG deltas directly, so chunk
    // here for shape, not for overflow.
    thread_local std::mt19937 rng{ std::random_device{}() };

    const int total = std::abs(dx) + std::abs(dy);
    int steps = 1;
    if (total > 28) steps = 3;
    else if (total > 10) steps = 2;
    if (steps > 1)
        steps += std::uniform_int_distribution<int>(0, 1)(rng);
    steps = std::min(steps, 4);

    const float gain = std::uniform_real_distribution<float>(0.95f, 1.05f)(rng);
    double fx = dx * gain;
    double fy = dy * gain;

    int sentX = 0;
    int sentY = 0;
    for (int i = 0; i < steps; ++i)
    {
        int sx, sy;
        if (i == steps - 1)
        {
            sx = dx - sentX; // exact landing: remainder in the final chunk
            sy = dy - sentY;
        }
        else
        {
            const double frac = 1.0 / (steps - i);
            sx = static_cast<int>(std::lround(fx * frac)) + std::uniform_int_distribution<int>(-1, 1)(rng);
            sy = static_cast<int>(std::lround(fy * frac)) + std::uniform_int_distribution<int>(-1, 1)(rng);
            fx -= sx;
            fy -= sy;
        }
        if (sx == 0 && sy == 0)
            continue;

        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        in.mi.dx = sx;
        in.mi.dy = sy;
        SendInput(1, &in, sizeof(in));
        sentX += sx;
        sentY += sy;

        if (i + 1 < steps && total > 10)
            Sleep(static_cast<DWORD>(std::uniform_int_distribution<int>(0, 1)(rng)));
    }
}

void SendInputInput::clickLeft()
{
    if (!m_ready)
        return;

    INPUT downs[2]{};
    downs[0].type = INPUT_MOUSE;
    downs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    downs[1].type = INPUT_MOUSE;
    downs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, downs, sizeof(INPUT));
}

} // namespace ua
