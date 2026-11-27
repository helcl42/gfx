#include "Transport.h"

#include "Tcp.h"

#include "common/Logger.h"

#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace gfx::backend::remote {

namespace {

    class Pipe {
    public:
        bool write(const void* data, size_t size)
        {
            {
                std::scoped_lock lock(m_mutex);
                if (m_closed) {
                    return false;
                }
                const auto* begin = static_cast<const uint8_t*>(data);
                m_bytes.insert(m_bytes.end(), begin, begin + size);
            }
            m_ready.notify_one();
            return true;
        }

        bool read(void* data, size_t size)
        {
            std::unique_lock lock(m_mutex);
            m_ready.wait(lock, [&] { return m_closed || m_bytes.size() - m_offset >= size; });
            if (m_bytes.size() - m_offset < size) {
                return false;
            }
            std::memcpy(data, m_bytes.data() + m_offset, size);
            m_offset += size;
            if (m_offset == m_bytes.size()) {
                m_bytes.clear();
                m_offset = 0;
            }
            return true;
        }

        bool readable(std::chrono::milliseconds timeout)
        {
            std::unique_lock lock(m_mutex);
            return m_ready.wait_for(lock, timeout, [&] { return m_closed || m_bytes.size() > m_offset; });
        }

        void close()
        {
            {
                std::scoped_lock lock(m_mutex);
                m_closed = true;
            }
            m_ready.notify_all();
        }

    private:
        std::mutex m_mutex;
        std::condition_variable m_ready;
        std::vector<uint8_t> m_bytes;
        size_t m_offset{};
        bool m_closed{};
    };

    class LoopbackTransport : public Transport {
    public:
        LoopbackTransport(std::shared_ptr<Pipe> incoming, std::shared_ptr<Pipe> outgoing)
            : m_incoming(std::move(incoming))
            , m_outgoing(std::move(outgoing))
        {
        }

        ~LoopbackTransport() override
        {
            close();
        }

        bool send(const void* data, size_t size) override
        {
            return m_outgoing->write(data, size);
        }

        bool receive(void* data, size_t size) override
        {
            return m_incoming->read(data, size);
        }

        bool readable(std::chrono::milliseconds timeout) override
        {
            return m_incoming->readable(timeout);
        }

        void close() override
        {
            m_incoming->close();
            m_outgoing->close();
        }

    private:
        std::shared_ptr<Pipe> m_incoming;
        std::shared_ptr<Pipe> m_outgoing;
    };

} // namespace

Address parseAddress(const std::string& address)
{
    const size_t separator = address.find("://");
    if (separator == std::string::npos) {
        return { "tcp", address };
    }
    return { address.substr(0, separator), address.substr(separator + 3) };
}

std::unique_ptr<Transport> openTransport(const std::string& address)
{
    const Address parsed = parseAddress(address);
    if (parsed.scheme == "tcp") {
        return connectTcp(parsed.location);
    }
    common::Logger::instance().logError("remote: no transport for {}", address);
    return nullptr;
}

std::unique_ptr<Listener> openListener(const std::string& address)
{
    const Address parsed = parseAddress(address);
    if (parsed.scheme == "tcp") {
        return listenTcp(parsed.location);
    }
    common::Logger::instance().logError("remote server: no transport for {}", address);
    return nullptr;
}

std::pair<std::unique_ptr<Transport>, std::unique_ptr<Transport>> createLoopback()
{
    auto toServer = std::make_shared<Pipe>();
    auto toClient = std::make_shared<Pipe>();
    return { std::make_unique<LoopbackTransport>(toClient, toServer), std::make_unique<LoopbackTransport>(toServer, toClient) };
}

} // namespace gfx::backend::remote
