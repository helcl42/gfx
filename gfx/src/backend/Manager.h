#ifndef GFX_MANAGER_H
#define GFX_MANAGER_H

#include "IBackend.h"

#include <gfx/gfx.h>

#ifndef GFX_HAS_EMSCRIPTEN
#include <mutex>
#endif
#include <memory>
#include <unordered_map>

namespace gfx::backend {

// No-op lock and mutex for single-threaded environments (Emscripten/WebAssembly)
#ifdef GFX_HAS_EMSCRIPTEN
struct NoOpLock {
    template <typename T>
    NoOpLock(T&) {} // Accept any parameter but do nothing
};
struct NoOpMutex {};
#define SCOPED_LOCK(mutex) NoOpLock _lock(mutex)
using Mutex = NoOpMutex;
#else
#define SCOPED_LOCK(mutex) std::scoped_lock _lock(mutex)
using Mutex = std::mutex;
#endif

// Handle metadata stores backend info
struct HandleMeta {
    GfxBackend backend;
    void* nativeHandle;
};

// Singleton class to manage backend state
class BackendManager {
public:
    static BackendManager& instance();

    // Delete copy and move constructors/assignments
    BackendManager(const BackendManager&) = delete;
    BackendManager& operator=(const BackendManager&) = delete;
    BackendManager(BackendManager&&) = delete;
    BackendManager& operator=(BackendManager&&) = delete;

    std::shared_ptr<const IBackend> getBackend(GfxBackend backend);
    std::shared_ptr<const IBackend> getBackend(void* handle);

    template <typename T>
    T wrap(GfxBackend backend, T nativeHandle)
    {
        if (!nativeHandle) {
            return nullptr;
        }
        SCOPED_LOCK(m_mutex);
        m_handles[nativeHandle] = { backend, nativeHandle };
        return nativeHandle;
    }

    void unwrap(void* handle);
    GfxBackend getBackendType(void* handle);

    // Backend loading/unloading with automatic reference counting via shared_ptr
    bool loadBackend(GfxBackend backend, std::unique_ptr<const IBackend> backendImpl);
    void unloadBackend(GfxBackend backend);

private:
    BackendManager();
    ~BackendManager() = default;

    std::shared_ptr<const IBackend> m_backends[GFX_BACKEND_AUTO];
    Mutex m_mutex;
    std::unordered_map<void*, HandleMeta> m_handles;
};

} // namespace gfx::backend

#endif // GFX_BACKEND_MANAGER_H