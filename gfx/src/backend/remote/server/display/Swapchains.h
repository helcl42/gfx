#ifndef GFX_BACKEND_REMOTE_SERVER_DISPLAY_SWAPCHAINS_H
#define GFX_BACKEND_REMOTE_SERVER_DISPLAY_SWAPCHAINS_H

#include "../links/Download.h"
#include "../objects/ObjectTable.h"
#include "../waits/Watcher.h"
#include "../wire/Answer.h"
#include "../wire/Connection.h"

#include "../../codec/Encoding.h"
#include "../../codec/Layout.h"
#include "../../protocol/Serialization.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace gfx::backend::remote::server::display {

// Each stands in for a window: the client draws into its textures and receives each presented one
class Swapchains {
public:
    Swapchains(objects::ObjectTable& objects, wire::Connection& connection, wire::Answer& answer, waits::Watcher& watcher);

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
        // Each present downloads its image
        std::unique_ptr<links::Download> frames;
    };

    void release(uint64_t id);

    objects::ObjectTable& m_objects;
    wire::Connection& m_connection;
    wire::Answer& m_answer;
    waits::Watcher& m_watcher;
    std::unordered_map<uint64_t, Swapchain> m_swapchains;
};

} // namespace gfx::backend::remote::server::display

#endif // GFX_BACKEND_REMOTE_SERVER_DISPLAY_SWAPCHAINS_H
