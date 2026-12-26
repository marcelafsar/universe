#include "auth/keyauth_client.h"
#include "auth/sk_crypt.h"
#include "core/logger.h"

#ifdef UA_USE_KEYAUTH
#include <auth.hpp>

#include <algorithm>
#include <exception>

namespace ua
{

KeyAuthClient::KeyAuthClient()
{
    // API 1.3 intentionally no longer accepts the legacy application secret.
    // These are the five fields supported by KeyAuth's current C++ SDK.
    std::string name = skCrypt("UniverseAi").decrypt();
    std::string ownerid = skCrypt("qNkETjzr0U").decrypt();
    std::string version = skCrypt("1.0").decrypt();
    std::string url = skCrypt("https://keyauth.win/api/1.3/").decrypt();
    std::string path = skCrypt("").decrypt();
    m_api = std::make_unique<KeyAuth::api>(std::move(name), std::move(ownerid),
                                           std::move(version), std::move(url),
                                           std::move(path));
    m_api->enable_secure_strings();
}

KeyAuthClient::~KeyAuthClient()
{
    if (m_worker.joinable())
        m_worker.join();
    if (m_api)
        m_api->stop_ban_monitor();
}

void KeyAuthClient::setState(State state, std::string message)
{
    {
        std::lock_guard<std::mutex> lock(m_messageMutex);
        m_message = std::move(message);
    }
    m_state.store(state, std::memory_order_release);
}

std::string KeyAuthClient::message() const
{
    std::lock_guard<std::mutex> lock(m_messageMutex);
    return m_message;
}

void KeyAuthClient::start()
{
    if (m_worker.joinable() && busy())
        return;
    if (m_worker.joinable())
        m_worker.join();
    setState(State::Starting, "Connecting securely...");
    m_worker = std::thread([this]
    {
        try
        {
            m_api->init();
            if (m_api->response.success)
            {
                Logger::info("KeyAuth initialized; waiting for license");
                setState(State::Ready, "Enter your license key to continue.");
            }
            else
            {
                Logger::error("KeyAuth initialization failed: " + m_api->response.message);
                setState(State::Error, m_api->response.message.empty()
                    ? "Could not reach the license service." : m_api->response.message);
            }
        }
        catch (const std::exception& e)
        {
            setState(State::Error, e.what());
        }
        catch (...)
        {
            setState(State::Error, "Could not reach the license service.");
        }
    });
}

bool KeyAuthClient::submitLicense(std::string license)
{
    license.erase(license.begin(), std::find_if(license.begin(), license.end(),
        [](unsigned char c) { return c > ' '; }));
    license.erase(std::find_if(license.rbegin(), license.rend(),
        [](unsigned char c) { return c > ' '; }).base(), license.end());
    if (license.empty() || state() != State::Ready)
        return false;

    if (m_worker.joinable())
        m_worker.join();
    setState(State::Authenticating, "Checking license...");
    m_worker = std::thread([this, license = std::move(license)]() mutable
    {
        try
        {
            m_api->license(license);
            std::fill(license.begin(), license.end(), '\0');
            if (m_api->response.success)
            {
                Logger::info("KeyAuth license accepted");
                setState(State::Authenticated, "License accepted.");
            }
            else
            {
                Logger::warn("KeyAuth license rejected");
                setState(State::Ready, m_api->response.message.empty()
                    ? "License was not accepted." : m_api->response.message);
            }
        }
        catch (const std::exception& e)
        {
            std::fill(license.begin(), license.end(), '\0');
            setState(State::Ready, e.what());
        }
        catch (...)
        {
            std::fill(license.begin(), license.end(), '\0');
            setState(State::Ready, "License check failed unexpectedly.");
        }
    });
    return true;
}

} // namespace ua

#else // !UA_USE_KEYAUTH — no-auth flavor: local stub, same API.

// The stub keeps the exact public API so App/Ui compile untouched; the
// authentication gate (auth->authenticated()) simply passes through and the
// UI walks straight from Loading to Main with no key prompt.

namespace ua
{

KeyAuthClient::KeyAuthClient()
{
    m_state.store(State::Authenticated, std::memory_order_release);
}

KeyAuthClient::~KeyAuthClient()
{
    if (m_worker.joinable())
        m_worker.join();
}

void KeyAuthClient::setState(State state, std::string message)
{
    {
        std::lock_guard<std::mutex> lock(m_messageMutex);
        m_message = std::move(message);
    }
    m_state.store(state, std::memory_order_release);
}

std::string KeyAuthClient::message() const
{
    std::lock_guard<std::mutex> lock(m_messageMutex);
    return m_message;
}

void KeyAuthClient::start()
{
    Logger::info("KeyAuth disabled in this build; local auth granted");
    setState(State::Authenticated, "Personal build — no license required.");
}

bool KeyAuthClient::submitLicense(std::string)
{
    return false;
}

} // namespace ua

#endif // UA_USE_KEYAUTH
