#include "input/interception_input.h"

#include "core/logger.h"

#include <interception.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>

namespace ua
{

InterceptionInput::~InterceptionInput()
{
    if (m_context && m_destroyContext)
        m_destroyContext(m_context);
    if (m_dll)
        FreeLibrary(m_dll);
}

bool InterceptionInput::initialize()
{
    // Prefer the staged <exe>/interception/interception.dll so the KeyAuth
    // post-check payload is what actually drives the mouse. Fall back to the
    // legacy exe-root copy, then plain search path.
    if (!m_dll)
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        const std::wstring exeDir = std::filesystem::path(buf).parent_path().wstring();
        const std::wstring staged = exeDir + L"\\interception\\interception.dll";
        m_dll = LoadLibraryW(staged.c_str());
    }
    if (!m_dll)
        m_dll = LoadLibraryA("interception\\interception.dll");
    if (!m_dll)
        m_dll = LoadLibraryA("interception.dll");
    if (!m_dll)
    {
        Logger::warn("interception.dll not found next to the exe - mouse moves unavailable");
        return false;
    }

    m_createContext = reinterpret_cast<void* (__cdecl*)()>(GetProcAddress(m_dll, "interception_create_context"));
    m_destroyContext = reinterpret_cast<void (__cdecl*)(void*)>(GetProcAddress(m_dll, "interception_destroy_context"));
    m_setFilter = reinterpret_cast<void (__cdecl*)(void*, int (*)(int), unsigned short)>(GetProcAddress(m_dll, "interception_set_filter"));
    m_send = reinterpret_cast<int (__cdecl*)(void*, int, const void*, unsigned int)>(GetProcAddress(m_dll, "interception_send"));
    m_isInvalid = reinterpret_cast<int (__cdecl*)(int)>(GetProcAddress(m_dll, "interception_is_invalid"));

    if (!m_createContext || !m_destroyContext || !m_send)
    {
        Logger::error("interception.dll is missing required exports");
        FreeLibrary(m_dll);
        m_dll = nullptr;
        return false;
    }

    m_context = m_createContext();
    if (!m_context || (m_isInvalid && m_isInvalid(INTERCEPTION_MOUSE(0))))
    {
        Logger::warn("Interception context failed - is the driver installed?");
        if (m_context)
            m_destroyContext(m_context);
        m_context = nullptr;
        return false;
    }

    m_mouseDevice = INTERCEPTION_MOUSE(0);

    // Note: interception_set_filter() is deliberately NOT called. We only
    // send relative moves; the filter machinery is for the receive path
    // (input interception), and this DLL build crashes if set_filter is
    // called with a null predicate. Not filtering keeps the game seeing the
    // mouse normally while we inject moves on top.

    Logger::info("InterceptionInput ready (device " + std::to_string(m_mouseDevice) + ")");
    return true;
}

void InterceptionInput::moveRelative(int dx, int dy)
{
    if (!m_context || !m_send)
        return;
    if (dx == 0 && dy == 0)
        return;

    // Humanized delivery: instead of one mechanical stroke, split the move
    // into a few uneven micro-steps with slight magnitude noise, a whisper
    // of perpendicular drift, and sub-millisecond pacing gaps. The cursor
    // still lands on the exact target (the remainder goes in the last
    // chunk) but the per-report shape reads as hand motion rather than a
    // single synthetic jump.
    thread_local std::mt19937 rng{ std::random_device{}() };

    const int total = std::abs(dx) + std::abs(dy);
    int steps = 1;
    if (total > 28) steps = 3;
    else if (total > 10) steps = 2;
    if (steps > 1)
        steps += (std::uniform_int_distribution<int>(0, 1)(rng)); // sometimes one extra
    steps = std::min(steps, 4);

    // +/-5% stride noise keeps repeated identical deltas from looking stamped.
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

        // Short-sized reports (<=120 counts) also stay clear of short
        // overflow; oversized chunks are split further, remainder carried.
        int rx = sx;
        int ry = sy;
        while (rx != 0 || ry != 0)
        {
            InterceptionMouseStroke stroke{};
            stroke.state = 0;
            stroke.flags = INTERCEPTION_MOUSE_MOVE_RELATIVE;
            stroke.x = static_cast<short>(std::clamp(rx, -120, 120));
            stroke.y = static_cast<short>(std::clamp(ry, -120, 120));

            m_send(m_context, m_mouseDevice, &stroke, 1);
            rx -= stroke.x;
            ry -= stroke.y;
        }
        sentX += sx;
        sentY += sy;

        // Tiny pacing gap between chunks only; single-chunk moves (the
        // common per-frame case) stay on the fast path with no sleep.
        if (i + 1 < steps && total > 10)
            Sleep(static_cast<DWORD>(std::uniform_int_distribution<int>(0, 1)(rng)));
    }
}

void InterceptionInput::clickLeft()
{
    if (!m_context || !m_send)
        return;

    InterceptionMouseStroke strokes[2]{};
    strokes[0].state = INTERCEPTION_MOUSE_LEFT_BUTTON_DOWN;
    strokes[1].state = INTERCEPTION_MOUSE_LEFT_BUTTON_UP;
    m_send(m_context, m_mouseDevice, strokes, 2);
}

} // namespace ua
