#include "input/pimouse_input.h"

#include "core/logger.h"

#include <ws2tcpip.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

namespace ua
{

namespace
{

constexpr int kDefaultPort = 7331;

struct WinsockScope
{
    WinsockScope()
    {
        WSADATA d{};
        ok = WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }
    ~WinsockScope()
    {
        if (ok)
            WSACleanup();
    }
    bool ok = false;
};

bool recvAll(SOCKET s, char* buf, int len, int timeoutMs)
{
    DWORD to = static_cast<DWORD>(timeoutMs);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char*>(&to), sizeof(to));
    int got = 0;
    while (got < len)
    {
        const int n = recv(s, buf + got, len - got, 0);
        if (n <= 0)
            return false;
        got += n;
    }
    return true;
}

} // namespace

PiMouseInput::~PiMouseInput()
{
    if (m_sock != INVALID_SOCKET)
    {
        // Release any held button so the game never sees a stuck click.
        if (m_buttons & 0x01)
            sendPacket(0, 0, 0);
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
    }
}

bool PiMouseInput::connectHost(const std::string& host, int port)
{
    static WinsockScope ws;
    if (!ws.ok)
        return false;

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* list = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &list) != 0)
        return false;

    SOCKET s = INVALID_SOCKET;
    for (addrinfo* ai = list; ai; ai = ai->ai_next)
    {
        s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == INVALID_SOCKET)
            continue;
        DWORD to = 1500;
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&to), sizeof(to));
        int flag = 1; // no Nagle: aim packets go out immediately
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY,
                   reinterpret_cast<const char*>(&flag), sizeof(flag));
        if (connect(s, ai->ai_addr, static_cast<int>(ai->ai_addrlen)) == 0)
            break;
        closesocket(s);
        s = INVALID_SOCKET;
    }
    freeaddrinfo(list);
    if (s == INVALID_SOCKET)
        return false;

    m_sock = s;
    return true;
}

bool PiMouseInput::handshake()
{
    if (m_sock == INVALID_SOCKET)
        return false;
    const unsigned char ping = 0x55;
    if (send(m_sock, reinterpret_cast<const char*>(&ping), 1, 0) != 1)
        return false;
    char reply[4]{};
    if (!recvAll(m_sock, reply, sizeof(reply), 1500))
        return false;
    return reply[0] == 'U' && reply[1] == 'A' && reply[2] == 'O' && reply[3] == 'K';
}

bool PiMouseInput::initialize()
{
    if (m_sock != INVALID_SOCKET)
        return true;

    // Host candidates: explicit config first, then LAN conventions.
    std::vector<std::string> hosts;
    if (!m_hostHint.empty())
        hosts.push_back(m_hostHint);
    hosts.push_back("raspberrypi.local");
    hosts.push_back("uamouse.local");
    const int port = m_portHint > 0 ? m_portHint : kDefaultPort;

    for (const auto& h : hosts)
    {
        if (connectHost(h, port) && handshake())
        {
            m_host = h + ":" + std::to_string(port);
            m_detail.clear();
            Logger::info("PiMouseInput ready (" + m_host + ")");
            return true;
        }
        if (m_sock != INVALID_SOCKET)
        {
            closesocket(m_sock);
            m_sock = INVALID_SOCKET;
        }
    }

    m_detail = "Pi not reachable. Join it to WiFi, run pi/uamouse setup, "
               "set the host in config if not raspberrypi.local.";
    Logger::warn("Pi mouse unavailable: " + m_detail);
    return false;
}

bool PiMouseInput::sendPacket(int dx, int dy, unsigned char buttons)
{
    unsigned char pkt[7]{};
    pkt[0] = 0xAA;
    pkt[1] = static_cast<unsigned char>(dx & 0xFF);
    pkt[2] = static_cast<unsigned char>((dx >> 8) & 0xFF);
    pkt[3] = static_cast<unsigned char>(dy & 0xFF);
    pkt[4] = static_cast<unsigned char>((dy >> 8) & 0xFF);
    pkt[5] = buttons;
    unsigned sum = 0;
    for (int i = 1; i <= 5; ++i)
        sum += pkt[i];
    pkt[6] = static_cast<unsigned char>(sum & 0xFF);
    return send(m_sock, reinterpret_cast<const char*>(pkt), sizeof(pkt), 0) == sizeof(pkt);
}

void PiMouseInput::moveRelative(int dx, int dy)
{
    if (m_sock == INVALID_SOCKET)
        return;
    if (dx == 0 && dy == 0)
        return;

    // Humanized delivery, same shaping as the other back ends: uneven
    // micro-steps, magnitude noise, exact landing on the final chunk. The
    // daemon splits to HID-sized reports itself.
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

        if (!sendPacket(std::clamp(sx, -32768, 32767), std::clamp(sy, -32768, 32767), m_buttons))
        {
            // Link dead mid-session: drop it so the factory can rebuild.
            closesocket(m_sock);
            m_sock = INVALID_SOCKET;
            m_detail = "Pi link lost.";
            return;
        }
        sentX += sx;
        sentY += sy;

        if (i + 1 < steps && total > 10)
            Sleep(static_cast<DWORD>(std::uniform_int_distribution<int>(0, 2)(rng)));
    }
}

void PiMouseInput::clickLeft()
{
    if (m_sock == INVALID_SOCKET)
        return;
    sendPacket(0, 0, 0x01); // left down
    Sleep(15);
    sendPacket(0, 0, 0x00); // left up
}

} // namespace ua
