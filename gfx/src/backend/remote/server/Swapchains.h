#ifndef GFX_BACKEND_REMOTE_SERVER_SWAPCHAINS_H
#define GFX_BACKEND_REMOTE_SERVER_SWAPCHAINS_H

#include "Answer.h"
#include "Connection.h"
#include "Download.h"
#include "ObjectTable.h"
#include "Watcher.h"

#include "../codec/Codec.h"
#include "../protocol/Serialization.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace gfx::backend::remote::server {

// Each stands in for a window: the client draws into its textures and receives each presented one
class Swapchains {
public:
    Swapchains(ObjectTable& objects, Connection& connection, Answer& answer, Watcher& watcher);

    void create(uint64_t deviceId, uint64_t id, GfxExtent2D extent, GfxFormat format, GfxTextureUsageFlags usage, codec::Encoding encoding, protocol::List<uint64_t> viewIds);
    void destroy(uint64_t id);
    void acquire(uint64_t id, GfxSemaphore semaphore, GfxFence fence);
    void present(uint64_t id, uint32_t imageIndex, protocol::List<GfxSemaphore> waits);

    // Sends the frames whose readbacks finished
    void poll();

private:
    struct Swapchain {
        GfxQueue queue;
        codec::Layout layout;
        std::vector<GfxTexture> textures;
        std::vector<GfxTextureView> views;
        std::vector<uint64_t> viewIds;
        // Each present downloads its image
        std::unique_ptr<Download> frames;
    };

    void release(uint64_t id);

    ObjectTable& m_objects;
    Connection& m_connection;
    Answer& m_answer;
    Watcher& m_watcher;
    std::unordered_map<uint64_t, Swapchain> m_swapchains;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_SWAPCHAINS_H
