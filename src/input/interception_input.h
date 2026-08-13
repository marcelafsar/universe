#pragma once

#include "input/iinput.h"

#include <windows.h>

namespace ua
{

// Wraps the Interception driver (interception.dll) behind IInput.
//
// The DLL is loaded at runtime via LoadLibrary so the app still starts when
// the driver isn't installed (initialize() then returns false). Requires the
// Interception driver to be installed first (run install-interception.exe as
// administrator) and interception.dll next to the exe.
class InterceptionInput : public IInput
{
public:
    InterceptionInput() = default;
    ~InterceptionInput() override;

    bool initialize() override;
    void moveRelative(int dx, int dy) override;
    void clickLeft() override;
    bool isReady() const override { return m_context != nullptr; }

private:
    void* m_context = nullptr; // InterceptionContext
    HMODULE m_dll = nullptr;
    int m_mouseDevice = 0;     // INTERCEPTION_MOUSE(0) = 11

    // Function pointers resolved from the dll.
    void* (__cdecl* m_createContext)() = nullptr;
    void (__cdecl* m_destroyContext)(void*) = nullptr;
    void (__cdecl* m_setFilter)(void*, int (*predicate)(int), unsigned short) = nullptr;
    int (__cdecl* m_send)(void*, int, const void*, unsigned int) = nullptr;
    int (__cdecl* m_isInvalid)(int) = nullptr;
};

} // namespace ua
