#ifndef GFX_BACKEND_REMOTE_SERVER_SERVER_H
#define GFX_BACKEND_REMOTE_SERVER_SERVER_H

#include "ObjectTable.h"
#include "backend/remote/codec/FrameCodec.h"
#include "backend/remote/protocol/Wire.h"
#include "backend/remote/transport/Transport.h"
#include "link/Destination.h"
#include "link/Link.h"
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
    Server(std::unique_ptr<transport::Transport> stream, GfxBackend backend);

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
        GfxExtent2D extent;
        std::vector<GfxTexture> textures;
        std::vector<GfxTextureView> views;
        std::vector<uint64_t> viewIds;
        uint32_t bytesPerRow;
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
    // Each runs the commands of its area, as vulkan/component splits the API; false for a command of another area
    bool dispatchSystem(protocol::Command command, protocol::Reader& reader);
    bool dispatchPresentation(protocol::Command command, protocol::Reader& reader);
    bool dispatchResource(protocol::Command command, protocol::Reader& reader);
    bool dispatchRender(protocol::Command command, protocol::Reader& reader);
    bool dispatchCompute(protocol::Command command, protocol::Reader& reader);
    bool dispatchCommand(protocol::Command command, protocol::Reader& reader);
    bool dispatchSync(protocol::Command command, protocol::Reader& reader);
    bool dispatchQuery(protocol::Command command, protocol::Reader& reader);
    bool dispatchLink(protocol::Command command, protocol::Reader& reader);

    // False when the call must not run; decoded stays null when the client passed no descriptor
    template <typename D>
    bool decode(protocol::Reader& reader, D& descriptor, const D*& decoded);
    template <typename Parent, typename D, typename H>
    void create(protocol::Reader& reader, GfxResult (*function)(Parent, const D*, H*));
    template <typename H>
    void destroy(uint64_t id);
    template <typename D>
    void record(protocol::Reader& reader, GfxResult (*function)(GfxCommandEncoder, const D*));
    template <typename H>
    H object(protocol::Reader& reader) const;
    // A link side's copy, its staging buffer null
    template <typename D>
    bool decodeStep(protocol::Reader& reader, gfx::link::Step& step);

    void createInstance(protocol::Reader& reader);
    void createDevice(protocol::Reader& reader);
    void enumerateAdapters(protocol::Reader& reader);
    void createSwapchain(protocol::Reader& reader);
    void releaseSwapchain(uint64_t id);
    void acquire(protocol::Reader& reader);
    void present(protocol::Reader& reader);
    // Sends the frame of the swapchain's oldest present, whose readback ended with result
    void finishPresent(Swapchain& swapchain, GfxResult result);
    void createLink(protocol::Reader& reader);
    void releaseLink(uint64_t id);
    void transferLink(protocol::Reader& reader);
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
    // Reports a failure of a call that has no reply, or keeps the first one for the client that awaits it
    bool check(GfxResult result);
    // Sends the client what is logged while its commands run
    static void forwardLog(GfxLogLevel level, const char* message, void* userData);

    std::unique_ptr<transport::Transport> m_transport;
    GfxBackend m_backend;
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

// Serves each client that connects to the address on its own thread; returns only when listening fails
GfxResult serve(GfxBackend backend, const std::string& address);

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_SERVER_H
