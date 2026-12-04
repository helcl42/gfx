#include "WebSocket.h"

#include "Tcp.h"

#include "common/Logger.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <random>
#include <vector>

// RFC 6455 over another stream; clients mask their frames
namespace gfx::backend::remote::transport {

namespace {

    constexpr const char* ACCEPT_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    constexpr size_t MAX_HEADER_BYTES = 8192;

    enum Opcode : uint8_t {
        Continuation = 0x0,
        Text = 0x1,
        Binary = 0x2,
        Close = 0x8,
        Ping = 0x9,
        Pong = 0xA,
    };

    std::array<uint8_t, 20> sha1(const std::string& message)
    {
        uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
        std::vector<uint8_t> data(message.begin(), message.end());
        const uint64_t bits = uint64_t{ data.size() } * 8;
        data.push_back(0x80);
        while (data.size() % 64 != 56) {
            data.push_back(0);
        }
        for (int shift = 56; shift >= 0; shift -= 8) {
            data.push_back(static_cast<uint8_t>(bits >> shift));
        }
        for (size_t chunk = 0; chunk < data.size(); chunk += 64) {
            uint32_t w[80];
            for (int i = 0; i < 16; ++i) {
                const uint8_t* word = &data[chunk + 4 * i];
                w[i] = uint32_t{ word[0] } << 24 | uint32_t{ word[1] } << 16 | uint32_t{ word[2] } << 8 | word[3];
            }
            for (int i = 16; i < 80; ++i) {
                w[i] = std::rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            }
            uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
            for (int i = 0; i < 80; ++i) {
                uint32_t f = 0;
                uint32_t k = 0;
                if (i < 20) {
                    f = (b & c) | (~b & d);
                    k = 0x5A827999;
                } else if (i < 40) {
                    f = b ^ c ^ d;
                    k = 0x6ED9EBA1;
                } else if (i < 60) {
                    f = (b & c) | (b & d) | (c & d);
                    k = 0x8F1BBCDC;
                } else {
                    f = b ^ c ^ d;
                    k = 0xCA62C1D6;
                }
                const uint32_t next = std::rotl(a, 5) + f + e + k + w[i];
                e = d;
                d = c;
                c = std::rotl(b, 30);
                b = a;
                a = next;
            }
            h[0] += a;
            h[1] += b;
            h[2] += c;
            h[3] += d;
            h[4] += e;
        }
        std::array<uint8_t, 20> digest{};
        for (int i = 0; i < 20; ++i) {
            digest[i] = static_cast<uint8_t>(h[i / 4] >> (24 - 8 * (i % 4)));
        }
        return digest;
    }

    std::string base64(const uint8_t* data, size_t size)
    {
        constexpr const char* ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string text;
        for (size_t i = 0; i < size; i += 3) {
            const uint32_t group = uint32_t{ data[i] } << 16 | (i + 1 < size ? uint32_t{ data[i + 1] } << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
            text += ALPHABET[group >> 18 & 63];
            text += ALPHABET[group >> 12 & 63];
            text += i + 1 < size ? ALPHABET[group >> 6 & 63] : '=';
            text += i + 2 < size ? ALPHABET[group & 63] : '=';
        }
        return text;
    }

    // The HTTP header; empty if the stream ends or it runs too long
    std::string readHeader(Transport& stream)
    {
        std::string header;
        char byte = 0;
        while (header.size() < MAX_HEADER_BYTES && stream.receive(&byte, 1)) {
            header += byte;
            if (header.ends_with("\r\n\r\n")) {
                return header;
            }
        }
        return {};
    }

    std::string headerValue(const std::string& header, const std::string& name)
    {
        std::string lower = header;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::string key = "\r\n" + name + ":";
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const size_t start = lower.find(key);
        if (start == std::string::npos) {
            return {};
        }
        size_t begin = start + key.size();
        const size_t end = header.find("\r\n", begin);
        while (begin < end && header[begin] == ' ') {
            ++begin;
        }
        return header.substr(begin, end - begin);
    }

    enum class Side {
        // Masks its frames; connectWebSocket upgraded the stream
        Client,
        // Answers the client's upgrade request in open()
        Server,
    };

    class WebSocketTransport : public Transport {
    public:
        WebSocketTransport(std::unique_ptr<Transport> stream, Side side)
            : m_stream(std::move(stream))
            , m_side(side)
        {
        }

        bool open() override
        {
            if (m_side == Side::Client) {
                return true;
            }
            const std::string key = headerValue(readHeader(*m_stream), "Sec-WebSocket-Key");
            if (key.empty()) {
                const std::string refusal = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n";
                m_stream->send(refusal.data(), refusal.size());
                m_stream->close();
                return false;
            }
            const std::string response = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
                + webSocketAccept(key) + "\r\n\r\n";
            return m_stream->send(response.data(), response.size());
        }

        bool send(const void* data, size_t size) override
        {
            return sendFrame(Binary, static_cast<const uint8_t*>(data), size);
        }

        bool receive(void* data, size_t size) override
        {
            auto* out = static_cast<uint8_t*>(data);
            while (m_payload.size() < size) {
                if (!receiveFrame()) {
                    return false;
                }
            }
            std::copy_n(m_payload.begin(), size, out);
            m_payload.erase(m_payload.begin(), m_payload.begin() + static_cast<std::ptrdiff_t>(size));
            return true;
        }

        bool readable(std::chrono::milliseconds timeout) override
        {
            return !m_payload.empty() || m_stream->readable(timeout);
        }

        void wake() override
        {
            m_stream->wake();
        }

        // Skips the close frame while a send is under way, as one stuck on a peer that stopped reading holds the lock
        // for minutes; closing the stream ends it
        void close() override
        {
            if (std::unique_lock lock(m_sendMutex, std::try_to_lock); lock) {
                writeFrame(Close, nullptr, 0);
            }
            m_stream->close();
        }

        void setDeadline(Deadline deadline) override
        {
            m_stream->setDeadline(deadline);
        }

    private:
        // Pongs come from the receiving thread, so sends take turns
        bool sendFrame(Opcode opcode, const uint8_t* data, size_t size)
        {
            std::scoped_lock lock(m_sendMutex);
            return writeFrame(opcode, data, size);
        }

        // With m_sendMutex held, which guards m_random too
        bool writeFrame(Opcode opcode, const uint8_t* data, size_t size)
        {
            std::vector<uint8_t> frame;
            frame.reserve(size + 14);
            frame.push_back(static_cast<uint8_t>(0x80 | opcode));
            const bool masking = m_side == Side::Client;
            const uint8_t mask = masking ? 0x80 : 0;
            if (size < 126) {
                frame.push_back(static_cast<uint8_t>(mask | size));
            } else if (size <= 0xFFFF) {
                frame.push_back(mask | 126);
                frame.push_back(static_cast<uint8_t>(size >> 8));
                frame.push_back(static_cast<uint8_t>(size));
            } else {
                frame.push_back(mask | 127);
                for (int shift = 56; shift >= 0; shift -= 8) {
                    frame.push_back(static_cast<uint8_t>(uint64_t{ size } >> shift));
                }
            }
            uint8_t key[4] = {};
            if (masking) {
                const uint32_t random = m_random();
                std::memcpy(key, &random, sizeof(key));
                frame.insert(frame.end(), key, key + 4);
            }
            const size_t start = frame.size();
            frame.insert(frame.end(), data, data + size);
            if (masking) {
                for (size_t i = 0; i < size; ++i) {
                    frame[start + i] ^= key[i % 4];
                }
            }
            return m_stream->send(frame.data(), frame.size());
        }

        // Buffers data frames, answers pings, ends at a close
        bool receiveFrame()
        {
            uint8_t head[2];
            if (!m_stream->receive(head, sizeof(head))) {
                return false;
            }
            const auto opcode = static_cast<Opcode>(head[0] & 0x0F);
            const bool masked = (head[1] & 0x80) != 0;
            uint64_t size = head[1] & 0x7F;
            if (size >= 126) {
                uint8_t length[8];
                const size_t bytes = size == 126 ? 2 : 8;
                if (!m_stream->receive(length, bytes)) {
                    return false;
                }
                size = 0;
                for (size_t i = 0; i < bytes; ++i) {
                    size = size << 8 | length[i];
                }
            }
            uint8_t key[4] = {};
            if (masked && !m_stream->receive(key, sizeof(key))) {
                return false;
            }
            std::vector<uint8_t> payload(size);
            if (size > 0 && !m_stream->receive(payload.data(), size)) {
                return false;
            }
            if (masked) {
                for (size_t i = 0; i < payload.size(); ++i) {
                    payload[i] ^= key[i % 4];
                }
            }
            switch (opcode) {
            case Continuation:
            case Text:
            case Binary:
                m_payload.insert(m_payload.end(), payload.begin(), payload.end());
                return true;
            case Ping:
                return sendFrame(Pong, payload.data(), payload.size());
            case Pong:
                return true;
            default:
                m_stream->close();
                return false;
            }
        }

        std::unique_ptr<Transport> m_stream;
        const Side m_side;
        std::deque<uint8_t> m_payload;
        std::mutex m_sendMutex;
        std::minstd_rand m_random{ std::random_device{}() };
    };

    class WebSocketListener : public Listener {
    public:
        explicit WebSocketListener(std::unique_ptr<Listener> listener)
            : m_listener(std::move(listener))
        {
        }

        std::unique_ptr<Transport> accept(std::chrono::milliseconds timeout) override
        {
            auto stream = m_listener->accept(timeout);
            return stream ? std::make_unique<WebSocketTransport>(std::move(stream), Side::Server) : nullptr;
        }

    private:
        std::unique_ptr<Listener> m_listener;
    };

} // namespace

std::string webSocketAccept(const std::string& key)
{
    const std::array<uint8_t, 20> digest = sha1(key + ACCEPT_GUID);
    return base64(digest.data(), digest.size());
}

std::unique_ptr<Transport> connectWebSocket(const std::string& url, Deadline deadline)
{
    const Address address = parseAddress(url);
    if (address.scheme != "ws") {
        common::Logger::instance().logError("remote: {} needs TLS, which only a browser or a proxy provides", url);
        return nullptr;
    }
    const std::string& location = address.location;
    const size_t slash = location.find('/');
    const std::string hostPort = location.substr(0, slash);
    const std::string path = slash == std::string::npos ? "/" : location.substr(slash);
    auto stream = connectTcp(hostPort, deadline);
    if (!stream) {
        return nullptr;
    }
    std::array<uint8_t, 16> nonce{};
    std::random_device random;
    for (uint8_t& byte : nonce) {
        byte = static_cast<uint8_t>(random());
    }
    const std::string key = base64(nonce.data(), nonce.size());
    const std::string request = "GET " + path + " HTTP/1.1\r\nHost: " + hostPort + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key
        + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (!stream->send(request.data(), request.size())) {
        return nullptr;
    }
    const std::string response = readHeader(*stream);
    if (!response.starts_with("HTTP/1.1 101") || headerValue(response, "Sec-WebSocket-Accept") != webSocketAccept(key)) {
        common::Logger::instance().logError("remote: {} refused the WebSocket upgrade", hostPort);
        return nullptr;
    }
    return std::make_unique<WebSocketTransport>(std::move(stream), Side::Client);
}

std::unique_ptr<Listener> listenWebSocket(const std::string& location)
{
    auto listener = listenTcp(location);
    return listener ? std::make_unique<WebSocketListener>(std::move(listener)) : nullptr;
}

} // namespace gfx::backend::remote::transport
