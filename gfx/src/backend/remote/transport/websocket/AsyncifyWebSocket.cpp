#include "AsyncifyWebSocket.h"

#include "common/Logger.h"

#include <emscripten/emscripten.h>
#include <emscripten/websocket.h>

#include <algorithm>
#include <chrono>
#include <deque>

// Yields until any socket's event or the timeout, -1 for none
EM_ASYNC_JS(void, waitForSocketEvent, (int milliseconds), {
    await new Promise(function(resolve) {
        Module.socketEventWaiter = resolve;
        if (milliseconds >= 0) {
            setTimeout(resolve, milliseconds);
        }
    });
});

EM_JS(void, signalSocketEvent, (), {
    if (Module.socketEventWaiter) {
        Module.socketEventWaiter();
    }
});

namespace gfx::backend::remote::transport::websocket {

namespace {

    class AsyncifyWebSocket : public ITransport {
    public:
        explicit AsyncifyWebSocket(EMSCRIPTEN_WEBSOCKET_T socket)
            : m_socket(socket)
        {
            emscripten_websocket_set_onopen_callback(m_socket, this, onOpen);
            emscripten_websocket_set_onmessage_callback(m_socket, this, onMessage);
            emscripten_websocket_set_onerror_callback(m_socket, this, onError);
            emscripten_websocket_set_onclose_callback(m_socket, this, onClose);
        }

        ~AsyncifyWebSocket() override
        {
            close();
            emscripten_websocket_delete(m_socket);
        }

        // Yields until the socket opens or fails, or the deadline passes
        bool open() override
        {
            while (!m_open && !m_closed && std::chrono::steady_clock::now() < m_deadline) {
                waitForSocketEvent(millisecondsUntil(m_deadline));
            }
            return m_open && !m_closed;
        }

        bool send(const void* data, size_t size) override
        {
            return !m_closed && emscripten_websocket_send_binary(m_socket, const_cast<void*>(data), static_cast<uint32_t>(size)) == EMSCRIPTEN_RESULT_SUCCESS;
        }

        bool receive(void* data, size_t size) override
        {
            while (m_bytes.size() < size && !m_closed && std::chrono::steady_clock::now() < m_deadline) {
                waitForSocketEvent(millisecondsUntil(m_deadline));
            }
            if (m_bytes.size() < size) {
                return false;
            }
            std::copy_n(m_bytes.begin(), size, static_cast<uint8_t*>(data));
            m_bytes.erase(m_bytes.begin(), m_bytes.begin() + static_cast<std::ptrdiff_t>(size));
            return true;
        }

        bool readable(std::chrono::milliseconds timeout) override
        {
            Deadline deadline = NO_DEADLINE;
            if (timeout != NO_TIMEOUT) {
                deadline = std::chrono::steady_clock::now() + timeout;
            }
            while (m_bytes.empty() && !m_closed && !m_woken && std::chrono::steady_clock::now() < deadline) {
                waitForSocketEvent(millisecondsUntil(deadline));
            }
            m_woken = false;
            return !m_bytes.empty() || m_closed;
        }

        void wake() override
        {
            m_woken = true;
            signalSocketEvent();
        }

        void close() override
        {
            if (!m_closed) {
                emscripten_websocket_close(m_socket, 1000, "");
                m_closed = true;
            }
        }

        void setDeadline(Deadline deadline) override
        {
            m_deadline = deadline;
        }

    private:
        static EM_BOOL onOpen(int, const EmscriptenWebSocketOpenEvent*, void* userData)
        {
            static_cast<AsyncifyWebSocket*>(userData)->m_open = true;
            signalSocketEvent();
            return EM_TRUE;
        }

        static EM_BOOL onMessage(int, const EmscriptenWebSocketMessageEvent* event, void* userData)
        {
            auto* socket = static_cast<AsyncifyWebSocket*>(userData);
            if (!event->isText) {
                socket->m_bytes.insert(socket->m_bytes.end(), event->data, event->data + event->numBytes);
            }
            signalSocketEvent();
            return EM_TRUE;
        }

        static EM_BOOL onError(int, const EmscriptenWebSocketErrorEvent*, void* userData)
        {
            static_cast<AsyncifyWebSocket*>(userData)->m_closed = true;
            signalSocketEvent();
            return EM_TRUE;
        }

        static EM_BOOL onClose(int, const EmscriptenWebSocketCloseEvent*, void* userData)
        {
            static_cast<AsyncifyWebSocket*>(userData)->m_closed = true;
            signalSocketEvent();
            return EM_TRUE;
        }

        EMSCRIPTEN_WEBSOCKET_T m_socket;
        std::deque<uint8_t> m_bytes;
        Deadline m_deadline = NO_DEADLINE;
        bool m_open{};
        bool m_closed{};
        bool m_woken{};
    };

} // namespace

std::unique_ptr<ITransport> connectAsyncify(const std::string& url, Deadline deadline)
{
    EmscriptenWebSocketCreateAttributes attributes;
    emscripten_websocket_init_create_attributes(&attributes);
    attributes.url = url.c_str();
    const EMSCRIPTEN_WEBSOCKET_T socket = emscripten_websocket_new(&attributes);
    if (socket <= 0) {
        common::Logger::instance().logError("remote: the browser cannot open {}", url);
        return nullptr;
    }
    auto transport = std::make_unique<AsyncifyWebSocket>(socket);
    transport->setDeadline(deadline);
    if (!transport->open()) {
        common::Logger::instance().logError("remote: cannot connect to {}", url);
        return nullptr;
    }
    return transport;
}

} // namespace gfx::backend::remote::transport::websocket
