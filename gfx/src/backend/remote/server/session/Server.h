#ifndef GFX_BACKEND_REMOTE_SERVER_SESSION_SERVER_H
#define GFX_BACKEND_REMOTE_SERVER_SESSION_SERVER_H

#include "../display/Swapchains.h"
#include "../links/Links.h"
#include "../objects/Mappings.h"
#include "../objects/ObjectTable.h"
#include "../waits/Waits.h"
#include "../waits/Watcher.h"
#include "../wire/Answer.h"
#include "../wire/Connection.h"

#include "../../protocol/Serialization.h"
#include "../../protocol/Signatures.h"
#include "../../protocol/Wire.h"
#include "../../transport/ITransport.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gfx::backend::remote::server::session {

// Runs a client's calls on a real backend through the public API
class Server {
public:
    // token is the one the client must present; empty takes any client
    Server(std::unique_ptr<transport::ITransport> stream, GfxBackend backend, std::string token);

    void run();

private:
    bool dispatch(protocol::Command command, protocol::Reader& reader);
    // Runs the command if its Signature says how: an API call, a create or a destroy; false otherwise
    bool runBySignature(protocol::Command command, protocol::Reader& reader);
    template <protocol::Command C>
    bool runBySignature(protocol::Reader& reader);
    // Runs handler with command C's arguments, unless the command was cut short or names an object the client does
    // not have; a GfxResult the handler returns is replied with the outputs, or reported
    template <protocol::Command C, typename Handler>
    void serve(protocol::Reader& reader, Handler handler);

    GfxResult createInstance(uint64_t id, const GfxInstanceDescriptor* descriptor);
    GfxResult requestAdapter(uint64_t instanceId, uint64_t id, const GfxAdapterDescriptor* descriptor, protocol::AdapterDescription* outDescription);
    GfxResult enumerateAdapters(uint64_t instanceId, protocol::List<uint64_t> ids, uint32_t* outCount, std::vector<protocol::AdapterDescription>* outDescriptions);
    GfxResult createDevice(uint64_t adapterId, uint64_t id, const GfxDeviceDescriptor* descriptor, protocol::DeviceTraits* outTraits);
    GfxResult getQueue(uint64_t deviceId, uint64_t id, GfxQueueInfo* outInfo);
    GfxResult getQueueByIndex(uint64_t deviceId, uint64_t id, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueueInfo* outInfo);
    GfxResult keepQueue(uint64_t deviceId, uint64_t id, GfxQueue queue, GfxQueueInfo* outInfo);

    // Answers the waits, presents and link reads that ended
    void answerEnded();
    // Releases what a client that disconnected left behind
    void releaseLeftovers();

    // Sends the client what is logged while its commands run
    static void forwardLog(GfxLogLevel level, const char* message, void* userData);

    std::unique_ptr<transport::ITransport> m_transport;
    wire::Connection m_connection;
    GfxBackend m_backend;
    std::string m_token;
    objects::ObjectTable m_objects;
    protocol::Arena m_arena;
    wire::Answer m_answer;
    // Declared before what uses it, so it outlives them
    waits::Watcher m_watcher;
    waits::Waits m_waits;
    objects::Mappings m_mappings;
    display::Swapchains m_swapchains;
    links::Links m_links;
    std::vector<uint64_t> m_deviceIds;
};

} // namespace gfx::backend::remote::server::session

#endif // GFX_BACKEND_REMOTE_SERVER_SESSION_SERVER_H
