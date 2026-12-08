#include "Answer.h"

#include <utility>

namespace gfx::backend::remote::server::wire {

Answer::Answer(Connection& connection)
    : m_connection(connection)
{
}

void Answer::begin(protocol::Command command, uint32_t request)
{
    m_command = command;
    m_request = request;
    m_failure = GFX_RESULT_SUCCESS;
}

bool Answer::awaited() const
{
    return m_request != 0;
}

void Answer::reply(GfxResult result)
{
    reply(result, [](protocol::Writer&) {});
}

bool Answer::check(GfxResult result)
{
    if (result >= 0) {
        return true;
    }
    if (m_request != 0) {
        if (m_failure == GFX_RESULT_SUCCESS) {
            m_failure = result;
        }
        return false;
    }
    m_connection.sendError(m_command, result);
    return false;
}

uint32_t Answer::defer()
{
    return std::exchange(m_request, 0);
}

void Answer::finish(bool understood)
{
    if (m_request != 0) {
        reply(understood ? m_failure : GFX_RESULT_ERROR_INVALID_ARGUMENT);
    }
}

} // namespace gfx::backend::remote::server::wire
