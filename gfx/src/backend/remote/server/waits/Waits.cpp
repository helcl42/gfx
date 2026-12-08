#include "Waits.h"

#include "../session/Dispatch.h"

#include "common/Timeout.h"

#include <optional>

namespace gfx::backend::remote::server::waits {

Waits::Waits(objects::ObjectTable& objects, wire::Connection& connection, wire::Answer& answer, Watcher& watcher)
    : m_objects(objects)
    , m_connection(connection)
    , m_answer(answer)
    , m_watcher(watcher)
{
}

void Waits::waitFence(uint64_t id, uint64_t timeoutNs)
{
    const auto fence = m_objects.get<GfxFence>(id);
    if (!fence) {
        m_answer.reply(GFX_RESULT_ERROR_NOT_FOUND);
        return;
    }
    const GfxResult result = gfxFenceWait(fence, 0);
    if (result != GFX_RESULT_TIMEOUT || timeoutNs == 0) {
        m_answer.reply(result);
        return;
    }
    const transport::Deadline deadline = common::deadlineAfter(timeoutNs);
    m_waits.push_back({ m_answer.defer(), id, deadline, m_watcher.watchFence(fence, deadline) });
}

void Waits::waitSemaphore(uint64_t id, uint64_t value, uint64_t timeoutNs)
{
    const auto semaphore = m_objects.get<GfxSemaphore>(id);
    if (!semaphore) {
        m_answer.reply(GFX_RESULT_ERROR_NOT_FOUND);
        return;
    }
    const GfxResult result = gfxSemaphoreWait(semaphore, value, 0);
    if (result != GFX_RESULT_TIMEOUT || timeoutNs == 0) {
        m_answer.reply(result);
        return;
    }
    const transport::Deadline deadline = common::deadlineAfter(timeoutNs);
    m_waits.push_back({ m_answer.defer(), id, deadline, m_watcher.watchSemaphore(semaphore, value, deadline) });
}

GfxResult Waits::resetFence(uint64_t id)
{
    const auto fence = m_objects.get<GfxFence>(id);
    if (!fence) {
        return GFX_RESULT_ERROR_NOT_FOUND;
    }
    for (PendingWait& wait : m_waits) {
        if (wait.id == id) {
            wait.watch = nullptr;
        }
    }
    const GfxResult result = gfxFenceReset(fence);
    for (PendingWait& wait : m_waits) {
        if (wait.id == id) {
            wait.watch = m_watcher.watchFence(fence, wait.deadline);
        }
    }
    return result;
}

GfxResult Waits::destroyFence(uint64_t id)
{
    endWaitsOn(id);
    return session::destroy<GfxFence>(m_objects, id);
}

GfxResult Waits::destroySemaphore(uint64_t id)
{
    endWaitsOn(id);
    return session::destroy<GfxSemaphore>(m_objects, id);
}

void Waits::poll()
{
    for (auto it = m_waits.begin(); it != m_waits.end();) {
        const std::optional<GfxResult> result = it->watch->result();
        if (!result) {
            ++it;
            continue;
        }
        m_connection.sendReply(it->request, *result, [](protocol::Writer&) {});
        it = m_waits.erase(it);
    }
}

void Waits::clear()
{
    m_waits.clear();
}

void Waits::endWaitsOn(uint64_t id)
{
    for (auto it = m_waits.begin(); it != m_waits.end();) {
        if (it->id != id) {
            ++it;
            continue;
        }
        m_connection.sendReply(it->request, GFX_RESULT_ERROR_NOT_FOUND, [](protocol::Writer&) {});
        it = m_waits.erase(it);
    }
}

} // namespace gfx::backend::remote::server::waits
