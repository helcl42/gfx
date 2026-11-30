#ifndef GFX_BACKEND_REMOTE_SERVER_SERVER_H
#define GFX_BACKEND_REMOTE_SERVER_SERVER_H

#include "ObjectTable.h"
#include "backend/remote/codec/FrameCodec.h"
#include "backend/remote/protocol/Signatures.h"
#include "backend/remote/protocol/Wire.h"
#include "backend/remote/transport/Transport.h"
#include "link/Destination.h"
#include "link/Link.h"
#include "link/Plan.h"
#include "link/Source.h"

#include <gfx/gfx.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gfx::backend::remote::server {

// Runs a client's calls on a real backend through the public API
class Server {
public:
    // token is the one the client must present; empty takes any client
    Server(std::unique_ptr<transport::Transport> stream, GfxBackend backend, std::string token);

    void run();

private:
    struct Mapping {
        uint8_t* data;
        uint64_t offset;
        uint64_t size;
    };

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

    // Stands in for a window: the client draws into these textures and receives each presented one
    struct Swapchain {
        GfxQueue queue;
        codec::FrameLayout layout;
        std::vector<GfxTexture> textures;
        std::vector<GfxTextureView> views;
        std::vector<uint64_t> viewIds;
        std::array<Readback, protocol::PRESENTS_IN_FLIGHT> readbacks;
        uint32_t nextReadback;
        // Oldest first: frames go out in the order they were presented
        std::deque<PendingPresent> presents;
        std::unique_ptr<codec::FrameEncoder> encoder;
    };

    // A download's read, replied to once its fence signals
    struct PendingRead {
        uint32_t request;
        uint32_t readback;
    };

    // A link's side on the server: a download reads and sends encoded bytes, an upload decodes and writes them
    struct LinkSide {
        std::unique_ptr<gfx::link::Source> source;
        std::unique_ptr<codec::FrameEncoder> encoder;
        uint32_t readbackCount;
        // Oldest first
        std::deque<PendingRead> reads;

        std::unique_ptr<gfx::link::Destination> destination;
        std::unique_ptr<codec::FrameDecoder> decoder;
        // Last decoded bytes, the delta's base
        std::vector<uint8_t> bytes;
    };

    // A fence or semaphore wait the server answers once it is met or times out, serving other commands meanwhile:
    // the command that meets it may still be on its way, from another of the client's threads
    struct PendingWait {
        uint32_t request;
        std::function<GfxResult()> poll;
        std::chrono::steady_clock::time_point deadline;
    };

    bool dispatch(protocol::Command command, protocol::Reader& reader);
    // Runs the command if its Signature says how: an API call, a create or a destroy; false otherwise
    bool runBySignature(protocol::Command command, protocol::Reader& reader);
    template <protocol::Command C>
    bool runBySignature(protocol::Reader& reader);
    // Runs handler with command C's arguments, unless the command was cut short or names an object the client does
    // not have; a GfxResult the handler returns is replied with the outputs, or reported
    template <protocol::Command C, typename Handler>
    void serve(protocol::Reader& reader, Handler handler);
    template <typename H>
    void destroy(uint64_t id);

    GfxResult createInstance(uint64_t id, const GfxInstanceDescriptor* descriptor);
    GfxResult requestAdapter(uint64_t instanceId, uint64_t id, const GfxAdapterDescriptor* descriptor, protocol::AdapterDescription* outDescription);
    GfxResult enumerateAdapters(uint64_t instanceId, protocol::List<uint64_t> ids, uint32_t* outCount, std::vector<protocol::AdapterDescription>* outDescriptions);
    GfxResult createDevice(uint64_t adapterId, uint64_t id, const GfxDeviceDescriptor* descriptor, protocol::DeviceTraits* outTraits);
    GfxResult getQueue(uint64_t deviceId, uint64_t id, GfxQueueInfo* outInfo);
    GfxResult getQueueByIndex(uint64_t deviceId, uint64_t id, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueueInfo* outInfo);
    GfxResult keepQueue(uint64_t deviceId, uint64_t id, GfxQueue queue, GfxQueueInfo* outInfo);

    void createSwapchain(uint64_t deviceId, uint64_t id, GfxExtent2D extent, GfxFormat format, GfxTextureUsageFlags usage, codec::FrameEncoding encoding, protocol::List<uint64_t> viewIds);
    void destroySwapchain(uint64_t id);
    void releaseSwapchain(uint64_t id);
    void acquire(uint64_t id, GfxSemaphore semaphore, GfxFence fence);
    void present(uint64_t id, uint32_t imageIndex, protocol::List<GfxSemaphore> waits);
    // Sends the frame of the swapchain's oldest present, whose readback ended with result
    void finishPresent(Swapchain& swapchain, GfxResult result);

    void destroyBuffer(uint64_t id);
    GfxResult mapBuffer(uint64_t id, uint64_t offset, uint64_t size, protocol::MappedRange* outRange);
    GfxResult unmapBuffer(uint64_t id, protocol::Bytes contents);
    GfxResult flushMappedRange(uint64_t id, uint64_t offset, protocol::Bytes contents);
    GfxResult invalidateMappedRange(uint64_t id, uint64_t offset, uint64_t size, protocol::MappedRange* outRange);

    void waitFence(GfxFence fence, uint64_t timeoutNs);
    void waitSemaphore(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs);

    void createLink(uint64_t deviceId, uint64_t id, bool download, GfxQueue queue, codec::FrameEncoding encoding, codec::FrameLayout layout, uint32_t count, gfx::link::Step step);
    void destroyLink(uint64_t id);
    void releaseLink(uint64_t id);
    void download(uint64_t id, gfx::link::Semaphores waits);
    GfxResult upload(uint64_t id, gfx::link::Semaphores waits, gfx::link::Semaphores signals, GfxFence fence, protocol::Bytes encoded);
    // Replies to the link's oldest read
    void finishRead(LinkSide& link, GfxResult result);

    // poll is the wait with a zero timeout
    void wait(std::function<GfxResult()> poll, uint64_t timeoutNs);
    // Whether a wait or a present is still to be answered
    bool pending() const;
    void pollPending();
    // Releases what a client that disconnected left behind
    void releaseLeftovers();

    void reply(GfxResult result);
    template <typename F>
    void reply(GfxResult result, F&& write);
    template <typename F>
    void sendReply(uint32_t request, GfxResult result, F&& write);
    // Replies to request with the bytes encoded, which stay readable until it returns: an encoding may send them as they are
    void sendEncoded(uint32_t request, GfxResult result, codec::FrameEncoder& encoder, const uint8_t* bytes);
    // Reports a failure of a call that has no reply, or keeps the first one for the client that awaits it
    bool check(GfxResult result);
    // Sends the client what is logged while its commands run
    static void forwardLog(GfxLogLevel level, const char* message, void* userData);

    std::unique_ptr<transport::Transport> m_transport;
    GfxBackend m_backend;
    std::string m_token;
    ObjectTable m_objects;
    protocol::Arena m_arena;
    protocol::Writer m_output;
    protocol::Writer m_log;
    std::vector<uint8_t> m_input;
    protocol::Command m_command{};
    // The current command's request until it is answered; 0 when nobody awaits it
    uint32_t m_request{};
    GfxResult m_failure{};
    std::vector<PendingWait> m_waits;
    std::chrono::steady_clock::time_point m_polled;
    std::unordered_map<uint64_t, Mapping> m_mappings;
    std::unordered_map<uint64_t, Swapchain> m_swapchains;
    std::unordered_map<uint64_t, LinkSide> m_links;
    std::vector<uint64_t> m_deviceIds;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_SERVER_H
