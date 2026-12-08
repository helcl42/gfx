#include "WebSocket.h"

#include "../Address.h"
#include "../tcp/Tcp.h"
#include "Sha1.h"

#include "common/Logger.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <random>
#include <vector>

// RFC 6455 over another stream
namespace gfx::backend::remote::transport::websocket {

namespace {

    constexpr const char* ACCEPT_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    constexpr size_t MAX_HTTP_HEADER_SIZE = 8192;
    constexpr size_t MAX_FRAME_HEADER_SIZE = 14;
    constexpr size_t MAX_CONTROL_PAYLOAD_SIZE = 125;

    enum Opcode : uint8_t {
        Continuation = 0x0,
        Text = 0x1,
        Binary = 0x2,
        Close = 0x8,
        Ping = 0x9,
        Pong = 0xA,
    };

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

    // The upgrade's HTTP header; empty if the stream ends or it runs too long
    std::string readHttpHeader(ITransport& stream)
    {
        std::string header;
        char byte = 0;
        while (header.size() < MAX_HTTP_HEADER_SIZE && stream.receive(&byte, 1)) {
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

    using MaskKey = std::array<uint8_t, 4>;

    // XORs a frame's payload with its key, across however many reads take it; without a key it does nothing
    class Mask {
    public:
        Mask() = default;

        explicit Mask(const MaskKey& key)
            : m_key(key)
        {
        }

        const std::optional<MaskKey>& key() const
        {
            return m_key;
        }

        void apply(uint8_t* bytes, size_t size)
        {
            if (!m_key) {
                return;
            }
            for (size_t i = 0; i < size; ++i, ++m_offset) {
                bytes[i] ^= (*m_key)[m_offset % m_key->size()];
            }
        }

    private:
        std::optional<MaskKey> m_key;
        size_t m_offset{};
    };

    struct FrameHeader {
        Opcode opcode{};
        uint64_t size{};
        Mask mask;
    };

    bool receiveFrameHeader(ITransport& stream, FrameHeader& header)
    {
        uint8_t head[2];
        if (!stream.receive(head, sizeof(head))) {
            return false;
        }
        header.opcode = static_cast<Opcode>(head[0] & 0x0F);
        header.size = head[1] & 0x7F;
        if (header.size >= 126) {
            uint8_t length[8];
            const size_t bytes = header.size == 126 ? 2 : 8;
            if (!stream.receive(length, bytes)) {
                return false;
            }
            header.size = 0;
            for (size_t i = 0; i < bytes; ++i) {
                header.size = header.size << 8 | length[i];
            }
        }
        header.mask = {};
        if ((head[1] & 0x80) == 0) {
            return true;
        }
        MaskKey key{};
        if (!stream.receive(key.data(), key.size())) {
            return false;
        }
        header.mask = Mask(key);
        return true;
    }

    // The final-fragment bit, the opcode, the size in the smallest length field it fits and the mask's key, if any
    void appendFrameHeader(std::vector<uint8_t>& frame, const FrameHeader& header)
    {
        frame.push_back(static_cast<uint8_t>(0x80 | header.opcode));
        const uint8_t masked = header.mask.key() ? 0x80 : 0;
        if (header.size < 126) {
            frame.push_back(static_cast<uint8_t>(masked | header.size));
        } else if (header.size <= 0xFFFF) {
            frame.push_back(masked | 126);
            frame.push_back(static_cast<uint8_t>(header.size >> 8));
            frame.push_back(static_cast<uint8_t>(header.size));
        } else {
            frame.push_back(masked | 127);
            for (int shift = 56; shift >= 0; shift -= 8) {
                frame.push_back(static_cast<uint8_t>(header.size >> shift));
            }
        }
        if (const auto& key = header.mask.key()) {
            frame.insert(frame.end(), key->begin(), key->end());
        }
    }

    // Frames over an upgraded stream; a client masks the frames it sends
    class WebSocketTransport : public ITransport {
    public:
        WebSocketTransport(std::unique_ptr<ITransport> stream, bool masking)
            : m_stream(std::move(stream))
            , m_masking(masking)
        {
        }

        bool send(const void* data, size_t size) override
        {
            return sendFrame(Binary, static_cast<const uint8_t*>(data), size);
        }

        // Reads a data frame's payload as it is asked for, so the size a frame claims allocates nothing
        bool receive(void* data, size_t size) override
        {
            auto* out = static_cast<uint8_t*>(data);
            while (size > 0) {
                if (m_frame.size == 0 && !receiveDataFrameHeader()) {
                    return false;
                }
                const auto part = static_cast<size_t>(std::min<uint64_t>(size, m_frame.size));
                if (!m_stream->receive(out, part)) {
                    return false;
                }
                m_frame.mask.apply(out, part);
                m_frame.size -= part;
                out += part;
                size -= part;
            }
            return true;
        }

        bool readable(std::chrono::milliseconds timeout) override
        {
            return m_stream->readable(timeout);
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

        // A client's upgrade already ran in connect()
        bool open() override
        {
            return true;
        }

    protected:
        ITransport& stream()
        {
            return *m_stream;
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
            FrameHeader header{ opcode, size, m_masking ? Mask(randomKey()) : Mask() };
            std::vector<uint8_t> frame;
            frame.reserve(MAX_FRAME_HEADER_SIZE + size);
            appendFrameHeader(frame, header);
            const size_t payload = frame.size();
            frame.insert(frame.end(), data, data + size);
            header.mask.apply(frame.data() + payload, size);
            return m_stream->send(frame.data(), frame.size());
        }

        MaskKey randomKey()
        {
            const uint32_t random = m_random();
            MaskKey key{};
            std::memcpy(key.data(), &random, key.size());
            return key;
        }

        // Reads the control frames before it; a close ends the stream
        bool receiveDataFrameHeader()
        {
            FrameHeader header;
            while (receiveFrameHeader(*m_stream, header)) {
                switch (header.opcode) {
                case Continuation:
                case Text:
                case Binary:
                    m_frame = header;
                    return true;
                case Ping:
                case Pong:
                    if (!receiveControlFrame(header)) {
                        return false;
                    }
                    break;
                default:
                    m_stream->close();
                    return false;
                }
            }
            return false;
        }

        // Answers a ping; an oversized one ends the stream
        bool receiveControlFrame(FrameHeader& header)
        {
            uint8_t payload[MAX_CONTROL_PAYLOAD_SIZE];
            if (header.size > sizeof(payload)) {
                m_stream->close();
                return false;
            }
            if (header.size > 0 && !m_stream->receive(payload, header.size)) {
                return false;
            }
            header.mask.apply(payload, header.size);
            return header.opcode == Pong || sendFrame(Pong, payload, header.size);
        }

        std::unique_ptr<ITransport> m_stream;
        const bool m_masking;
        // The data frame being received: its size counts down as receive reads its payload
        FrameHeader m_frame;
        std::mutex m_sendMutex;
        std::minstd_rand m_random{ std::random_device{}() };
    };

    // A listener's end, which answers the client's upgrade request in open(), on the client's own thread
    class AcceptedWebSocket : public WebSocketTransport {
    public:
        explicit AcceptedWebSocket(std::unique_ptr<ITransport> stream)
            : WebSocketTransport(std::move(stream), false)
        {
        }

        bool open() override
        {
            const std::string key = headerValue(readHttpHeader(stream()), "Sec-WebSocket-Key");
            if (key.empty()) {
                const std::string refusal = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n";
                stream().send(refusal.data(), refusal.size());
                stream().close();
                return false;
            }
            const std::string response = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
                + acceptKey(key) + "\r\n\r\n";
            return stream().send(response.data(), response.size());
        }
    };

    class WebSocketListener : public IListener {
    public:
        explicit WebSocketListener(std::unique_ptr<IListener> listener)
            : m_listener(std::move(listener))
        {
        }

        std::unique_ptr<ITransport> accept(std::chrono::milliseconds timeout) override
        {
            auto stream = m_listener->accept(timeout);
            return stream ? std::make_unique<AcceptedWebSocket>(std::move(stream)) : nullptr;
        }

        void wake() override
        {
            m_listener->wake();
        }

    private:
        std::unique_ptr<IListener> m_listener;
    };

} // namespace

std::string acceptKey(const std::string& key)
{
    const std::array<uint8_t, 20> digest = sha1(key + ACCEPT_GUID);
    return base64(digest.data(), digest.size());
}

std::unique_ptr<ITransport> connect(const std::string& url, Deadline deadline)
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
    auto stream = tcp::connect(hostPort, deadline);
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
    const std::string response = readHttpHeader(*stream);
    if (!response.starts_with("HTTP/1.1 101") || headerValue(response, "Sec-WebSocket-Accept") != acceptKey(key)) {
        common::Logger::instance().logError("remote: {} refused the WebSocket upgrade", hostPort);
        return nullptr;
    }
    // A client masks the frames it sends
    return std::make_unique<WebSocketTransport>(std::move(stream), true);
}

std::unique_ptr<IListener> listen(const std::string& location)
{
    auto listener = tcp::listen(location);
    return listener ? std::make_unique<WebSocketListener>(std::move(listener)) : nullptr;
}

} // namespace gfx::backend::remote::transport::websocket
