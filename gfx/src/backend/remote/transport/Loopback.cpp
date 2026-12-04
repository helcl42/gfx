#include "Loopback.h"

#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace gfx::backend::remote::transport {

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
            const auto arrived = [&] { return m_closed || m_bytes.size() > m_offset; };
            const auto ended = [&] { return m_woken || arrived(); };
            if (timeout == NO_TIMEOUT) {
                m_ready.wait(lock, ended);
            } else {
                m_ready.wait_for(lock, timeout, ended);
            }
            m_woken = false;
            return arrived();
        }

        void wake()
        {
            {
                std::scoped_lock lock(m_mutex);
                m_woken = true;
            }
            m_ready.notify_all();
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
        bool m_woken{};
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

        void wake() override
        {
            m_incoming->wake();
        }

        void close() override
        {
            m_incoming->close();
            m_outgoing->close();
        }

        // Both ends live in this process, so neither falls silent
        void setDeadline(Deadline) override
        {
        }

    private:
        std::shared_ptr<Pipe> m_incoming;
        std::shared_ptr<Pipe> m_outgoing;
    };

} // namespace

std::pair<std::unique_ptr<Transport>, std::unique_ptr<Transport>> createLoopback()
{
    auto toServer = std::make_shared<Pipe>();
    auto toClient = std::make_shared<Pipe>();
    return { std::make_unique<LoopbackTransport>(toClient, toServer), std::make_unique<LoopbackTransport>(toServer, toClient) };
}

} // namespace gfx::backend::remote::transport
