#include "BlockingWebSocket.h"

#include "common/Logger.h"

#include <emscripten/emscripten.h>

#include <utility>

EM_JS_DEPS(socketWorker, "$UTF8ToString");

EM_JS(int, isCrossOriginIsolated, (), {
    return typeof SharedArrayBuffer != "undefined" && globalThis.crossOriginIsolated ? 1 : 0;
});

// A worker holds the socket, as the page's thread takes no events while a call waits. The worker appends to a shared
// ring and counts it in written; the page spins until enough is there and counts it in read, on which the worker waits
// while the ring is full, since only a worker may block
EM_JS(int, createSocketWorker, (const char* url), {
    function run()
    {
        let shared;
        let socket;
        function append(bytes)
        {
            let offset = 0;
            while (offset < bytes.length) {
                const written = Atomics.load(shared.written, 0);
                const read = Atomics.load(shared.read, 0);
                const free = shared.ring.length - ((written - read) | 0);
                if (free == 0) {
                    Atomics.wait(shared.read, 0, read);
                    continue;
                }
                const at = written & (shared.ring.length - 1);
                const count = Math.min(free, bytes.length - offset, shared.ring.length - at);
                shared.ring.set(bytes.subarray(offset, offset + count), at);
                offset += count;
                Atomics.store(shared.written, 0, written + count);
            }
        }
        function end()
        {
            Atomics.store(shared.closed, 0, 1);
            self.postMessage("closed");
        }
        self.onmessage = function(event)
        {
            if (event.data instanceof ArrayBuffer) {
                socket.send(event.data);
                return;
            }
            if (event.data == "close") {
                socket.close(1000);
                return;
            }
            shared = event.data.shared;
            socket = new WebSocket(event.data.url);
            socket.binaryType = "arraybuffer";
            socket.onopen = function()
            {
                Atomics.store(shared.opened, 0, 1);
                self.postMessage("opened");
            };
            socket.onmessage = function(message)
            {
                if (message.data instanceof ArrayBuffer) {
                    append(new Uint8Array(message.data));
                }
            };
            socket.onerror = end;
            socket.onclose = end;
        };
    }
    const integer = function()
    {
        return new Int32Array(new SharedArrayBuffer(4));
    };
    // A power of two: a position masks the wrapping 32-bit counts
    const shared = { opened : integer(), closed : integer(), written : integer(), read : integer(), ring : new Uint8Array(new SharedArrayBuffer(1 << 24)) };
    const worker = new Worker(URL.createObjectURL(new Blob(["(" + run.toString() + ")()"], { type : "text/javascript" })));
    worker.postMessage({ url : UTF8ToString(url), shared : shared });
    Module.socketWorkers = Module.socketWorkers || [];
    return Module.socketWorkers.push({ worker : worker, shared : shared });
});

// Yields to the event loop, which starts the worker, until the socket opens or fails, or the timeout, -1 for none
EM_ASYNC_JS(int, openSocketWorker, (int id, int milliseconds), {
    const socket = Module.socketWorkers[id - 1];
    if (!Atomics.load(socket.shared.opened, 0) && !Atomics.load(socket.shared.closed, 0)) {
        await new Promise(function(resolve) {
            socket.worker.onmessage = resolve;
            if (milliseconds >= 0) {
                setTimeout(resolve, milliseconds);
            }
        });
        socket.worker.onmessage = null;
    }
    return Atomics.load(socket.shared.opened, 0) && !Atomics.load(socket.shared.closed, 0) ? 1 : 0;
});

EM_JS(int, sendThroughSocketWorker, (int id, const uint8_t* data, size_t size), {
    const socket = Module.socketWorkers[id - 1];
    if (Atomics.load(socket.shared.closed, 0)) {
        return 0;
    }
    const bytes = HEAPU8.slice(data, data + size);
    socket.worker.postMessage(bytes.buffer, [bytes.buffer]);
    return 1;
});

// Spins until all of size has arrived; 0 once the socket has closed short of it, or at the timeout, -1 for none
EM_JS(int, receiveFromSocketWorker, (int id, uint8_t* data, size_t size, int milliseconds), {
    const shared = Module.socketWorkers[id - 1].shared;
    const end = milliseconds < 0 ? Infinity : performance.now() + milliseconds;
    let offset = 0;
    while (offset < size) {
        const read = Atomics.load(shared.read, 0);
        const available = (Atomics.load(shared.written, 0) - read) | 0;
        if (available == 0) {
            if (Atomics.load(shared.closed, 0) || performance.now() >= end) {
                return 0;
            }
            continue;
        }
        const at = read & (shared.ring.length - 1);
        const count = Math.min(available, size - offset, shared.ring.length - at);
        HEAPU8.set(shared.ring.subarray(at, at + count), data + offset);
        offset += count;
        Atomics.store(shared.read, 0, read + count);
        Atomics.notify(shared.read, 0);
    }
    return 1;
});

// Spins until bytes or the end of the stream come, or the timeout, -1 for none; 1 for either
EM_JS(int, awaitSocketWorker, (int id, int milliseconds), {
    const shared = Module.socketWorkers[id - 1].shared;
    const end = milliseconds < 0 ? Infinity : performance.now() + milliseconds;
    while (Atomics.load(shared.written, 0) == Atomics.load(shared.read, 0) && !Atomics.load(shared.closed, 0)) {
        if (performance.now() >= end) {
            return 0;
        }
    }
    return 1;
});

EM_JS(void, closeSocketWorker, (int id), {
    const socket = Module.socketWorkers[id - 1];
    if (!Atomics.exchange(socket.shared.closed, 0, 1)) {
        socket.worker.postMessage("close");
    }
});

EM_JS(void, deleteSocketWorker, (int id), {
    Module.socketWorkers[id - 1].worker.terminate();
    delete Module.socketWorkers[id - 1];
});

namespace gfx::backend::remote::transport::websocket {

namespace {

    class BlockingWebSocket : public ITransport {
    public:
        explicit BlockingWebSocket(int socket)
            : m_socket(socket)
        {
        }

        ~BlockingWebSocket() override
        {
            close();
            deleteSocketWorker(m_socket);
        }

        bool open() override
        {
            return openSocketWorker(m_socket, millisecondsUntil(m_deadline)) != 0;
        }

        bool send(const void* data, size_t size) override
        {
            return sendThroughSocketWorker(m_socket, static_cast<const uint8_t*>(data), size) != 0;
        }

        bool receive(void* data, size_t size) override
        {
            return receiveFromSocketWorker(m_socket, static_cast<uint8_t*>(data), size, millisecondsUntil(m_deadline)) != 0;
        }

        // Without another thread, a wake can only end the next one
        bool readable(std::chrono::milliseconds timeout) override
        {
            const bool woken = std::exchange(m_woken, false);
            return awaitSocketWorker(m_socket, woken ? 0 : static_cast<int>(timeout.count())) != 0;
        }

        void wake() override
        {
            m_woken = true;
        }

        void close() override
        {
            closeSocketWorker(m_socket);
        }

        void setDeadline(Deadline deadline) override
        {
            m_deadline = deadline;
        }

    private:
        const int m_socket;
        Deadline m_deadline = NO_DEADLINE;
        bool m_woken{};
    };

} // namespace

bool pageIsCrossOriginIsolated()
{
    return isCrossOriginIsolated() != 0;
}

std::unique_ptr<ITransport> connectBlocking(const std::string& url, Deadline deadline)
{
    auto transport = std::make_unique<BlockingWebSocket>(createSocketWorker(url.c_str()));
    transport->setDeadline(deadline);
    if (!transport->open()) {
        common::Logger::instance().logError("remote: cannot connect to {}", url);
        return nullptr;
    }
    return transport;
}

} // namespace gfx::backend::remote::transport::websocket
