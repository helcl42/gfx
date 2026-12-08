#include "Loopback.h"

#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

namespace gfx::backend::remote::transport::loopback {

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

    class LoopbackTransport : public ITransport {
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

        // Connected once created
        bool open() override
        {
            return true;
        }

    private:
        std::shared_ptr<Pipe> m_incoming;
        std::shared_ptr<Pipe> m_outgoing;
    };

    class LoopbackListener;

    // The listener holding each name, which a connect looks up as the system does a port's
    struct Names {
        std::mutex mutex;
        std::map<std::string, LoopbackListener*> listeners;
    };

    Names& names()
    {
        static Names instance;
        return instance;
    }

    class LoopbackListener : public IListener {
    public:
        explicit LoopbackListener(std::string name)
            : m_name(std::move(name))
        {
        }

        ~LoopbackListener() override
        {
            Names& held = names();
            std::scoped_lock lock(held.mutex);
            held.listeners.erase(m_name);
        }

        std::unique_ptr<ITransport> accept(std::chrono::milliseconds timeout) override
        {
            std::unique_lock lock(m_mutex);
            const auto arrived = [&] { return !m_waiting.empty(); };
            const auto ended = [&] { return m_woken || arrived(); };
            if (timeout == NO_TIMEOUT) {
                m_ready.wait(lock, ended);
            } else {
                m_ready.wait_for(lock, timeout, ended);
            }
            m_woken = false;
            if (!arrived()) {
                return nullptr;
            }
            auto stream = std::move(m_waiting.front());
            m_waiting.pop_front();
            return stream;
        }

        void wake() override
        {
            {
                std::scoped_lock lock(m_mutex);
                m_woken = true;
            }
            m_ready.notify_all();
        }

        // Holds the server's end of a new connection for the next accept
        void queue(std::unique_ptr<ITransport> stream)
        {
            {
                std::scoped_lock lock(m_mutex);
                m_waiting.push_back(std::move(stream));
            }
            m_ready.notify_one();
        }

    private:
        const std::string m_name;
        std::mutex m_mutex;
        std::condition_variable m_ready;
        std::deque<std::unique_ptr<ITransport>> m_waiting;
        bool m_woken{};
    };

} // namespace

std::unique_ptr<ITransport> connect(const std::string& name)
{
    Names& held = names();
    // Held until the listener has the stream, so the listener cannot go away in between
    std::scoped_lock lock(held.mutex);
    const auto found = held.listeners.find(name);
    if (found == held.listeners.end()) {
        return nullptr;
    }
    auto toServer = std::make_shared<Pipe>();
    auto toClient = std::make_shared<Pipe>();
    found->second->queue(std::make_unique<LoopbackTransport>(toServer, toClient));
    return std::make_unique<LoopbackTransport>(toClient, toServer);
}

std::unique_ptr<IListener> listen(const std::string& name)
{
    Names& held = names();
    std::scoped_lock lock(held.mutex);
    if (held.listeners.contains(name)) {
        return nullptr;
    }
    auto listener = std::make_unique<LoopbackListener>(name);
    held.listeners.emplace(name, listener.get());
    return listener;
}

} // namespace gfx::backend::remote::transport::loopback
