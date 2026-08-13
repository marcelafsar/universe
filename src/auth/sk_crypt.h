#pragma once

#include <cstddef>
#include <string>

// Small compile-time string obfuscator with the interface used by the
// KeyAuth examples: skCrypt("text").decrypt(). It keeps configuration strings
// from being emitted as plain string literals in the final executable.
template <std::size_t N>
class SkCryptString
{
public:
    constexpr explicit SkCryptString(const char (&text)[N]) : m_data{}
    {
        for (std::size_t i = 0; i < N; ++i)
            m_data[i] = static_cast<char>(text[i] ^ key(i));
    }

    std::string decrypt() const
    {
        std::string result;
        result.resize(N > 0 ? N - 1 : 0);
        for (std::size_t i = 0; i + 1 < N; ++i)
            result[i] = static_cast<char>(m_data[i] ^ key(i));
        return result;
    }

private:
    static constexpr unsigned char key(std::size_t i)
    {
        return static_cast<unsigned char>(0x5Du + ((i * 29u + N * 11u) & 0x7Fu));
    }

    char m_data[N];
};

#define skCrypt(value) SkCryptString<sizeof(value)>(value)
