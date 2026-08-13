#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace KeyAuth { class api; }

namespace ua
{

class KeyAuthClient
{
public:
    enum class State
    {
        Starting,
        Ready,
        Authenticating,
        Authenticated,
        Error
    };

    KeyAuthClient();
    ~KeyAuthClient();

    KeyAuthClient(const KeyAuthClient&) = delete;
    KeyAuthClient& operator=(const KeyAuthClient&) = delete;

    void start();
    bool submitLicense(std::string license);

    State state() const { return m_state.load(std::memory_order_acquire); }
    bool authenticated() const { return state() == State::Authenticated; }
    bool busy() const
    {
        const State current = state();
        return current == State::Starting || current == State::Authenticating;
    }
    std::string message() const;

private:
    void setState(State state, std::string message);

    std::unique_ptr<KeyAuth::api> m_api;
    std::thread m_worker;
    std::atomic<State> m_state{ State::Starting };
    mutable std::mutex m_messageMutex;
    std::string m_message{ "Connecting securely..." };
};

} // namespace ua
