#ifndef GFX_BACKEND_REMOTE_SERVER_SWAPCHAINS_H
#define GFX_BACKEND_REMOTE_SERVER_SWAPCHAINS_H

#include "Answer.h"
#include "Connection.h"
#include "ObjectTable.h"

#include "../codec/Codec.h"
#include "../protocol/Serialization.h"
#include "../protocol/Wire.h"

#include <gfx/gfx.h>

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

namespace gfx::backend::remote::server {

// Each stands in for a window: the client draws into its textures and receives each presented one
class Swapchains {
public:
    Swapchains(ObjectTable& objects, Connection& connection, Answer& answer);

    void create(uint64_t deviceId, uint64_t id, GfxExtent2D extent, GfxFormat format, GfxTextureUsageFlags usage, codec::Encoding encoding, protocol::List<uint64_t> viewIds);
    void destroy(uint64_t id);
    void acquire(uint64_t id, GfxSemaphore semaphore, GfxFence fence);
    void present(uint64_t id, uint32_t imageIndex, protocol::List<GfxSemaphore> waits);

    bool pending() const;
    // Sends the frames whose readbacks finished
    void poll();

private:
    struct Readback {
        GfxBuffer buffer;
        GfxCommandEncoder encoder;
        GfxFence fence;
    };

    // A present whose frame goes out once its readback finishes
    struct PendingPresent {
        uint32_t request;
        uint32_t readback;
    };

    struct Swapchain {
        GfxQueue queue;
        codec::Layout layout;
        std::vector<GfxTexture> textures;
        std::vector<GfxTextureView> views;
        std::vector<uint64_t> viewIds;
        std::array<Readback, protocol::PRESENTS_IN_FLIGHT> readbacks;
        uint32_t nextReadback;
        // Oldest first: frames go out in the order they were presented
        std::deque<PendingPresent> presents;
        std::unique_ptr<codec::Encoder> encoder;
    };

    void release(uint64_t id);
    // Sends the frame of the swapchain's oldest present, whose readback ended with result
    void finishPresent(Swapchain& swapchain, GfxResult result);

    ObjectTable& m_objects;
    Connection& m_connection;
    Answer& m_answer;
    std::unordered_map<uint64_t, Swapchain> m_swapchains;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_SWAPCHAINS_H
