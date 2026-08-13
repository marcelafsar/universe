#pragma once

#include <chrono>

namespace ua
{

class Timer
{
public:
    void start() { m_last = clock::now(); }

    // Elapsed milliseconds since last start()/mark() and restarts the timer.
    double mark()
    {
        const auto now = clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - m_last).count();
        m_last = now;
        return ms;
    }

    double peek() const
    {
        const auto now = clock::now();
        return std::chrono::duration<double, std::milli>(now - m_last).count();
    }

private:
    using clock = std::chrono::steady_clock;
    clock::time_point m_last = clock::now();
};

} // namespace ua
