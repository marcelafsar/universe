#include "input/interception_input.h"

#include "core/logger.h"

#include <interception.h>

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

    InterceptionMouseStroke stroke{};
    stroke.state = 0;
    stroke.flags = INTERCEPTION_MOUSE_MOVE_RELATIVE;
    stroke.x = static_cast<short>(dx);
    stroke.y = static_cast<short>(dy);

    m_send(m_context, m_mouseDevice, &stroke, 1);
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
