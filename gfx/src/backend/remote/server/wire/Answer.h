#ifndef GFX_BACKEND_REMOTE_SERVER_WIRE_ANSWER_H
#define GFX_BACKEND_REMOTE_SERVER_WIRE_ANSWER_H

#include "Connection.h"

#include "../../protocol/Wire.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <utility>

namespace gfx::backend::remote::server::wire {

// The answer to the command being served: one reply to the client that awaits it, otherwise an error per failure
class Answer {
public:
    explicit Answer(Connection& connection);

    // request awaits the reply, unless it is 0
    void begin(protocol::Command command, uint32_t request);
    bool awaited() const;
    void reply(GfxResult result);
    // write adds the outputs, which only a success carries
    template <typename F>
    void reply(GfxResult result, F&& write)
    {
        m_connection.sendReply(m_request, result, std::forward<F>(write));
        m_request = 0;
    }
    // Reports a failure of a call that has no reply, or keeps the first one for the client that awaits it
    bool check(GfxResult result);
    // Hands the request to whoever replies once the work is done
    uint32_t defer();
    // Replies if the reply is still owed: the first failure kept, or INVALID_ARGUMENT for a command not understood
    void finish(bool understood);

private:
    Connection& m_connection;
    protocol::Command m_command{};
    // Until replied or deferred; 0 when nobody awaits the reply
    uint32_t m_request{};
    GfxResult m_failure{};
};

} // namespace gfx::backend::remote::server::wire

#endif // GFX_BACKEND_REMOTE_SERVER_WIRE_ANSWER_H
