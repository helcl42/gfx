#include "Waits.h"

#include <chrono>
#include <utility>

namespace gfx::backend::remote::server {

namespace {

    std::chrono::steady_clock::time_point deadlineAfter(uint64_t timeoutNs)
    {
        const auto now = std::chrono::steady_clock::now();
        const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::time_point::max() - now);
        if (timeoutNs >= static_cast<uint64_t>(left.count())) {
            return std::chrono::steady_clock::time_point::max();
        }
        return now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::nanoseconds(timeoutNs));
    }

} // namespace

Waits::Waits(ObjectTable& objects, Connection& connection, Answer& answer)
    : m_objects(objects)
    , m_connection(connection)
    , m_answer(answer)
{
}

void Waits::waitFence(uint64_t id, uint64_t timeoutNs)
{
    const auto poll = [this, id] {
        const auto fence = m_objects.get<GfxFence>(id);
        return fence ? gfxFenceWait(fence, 0) : GFX_RESULT_ERROR_NOT_FOUND;
    };
    wait(poll, timeoutNs);
}

void Waits::waitSemaphore(uint64_t id, uint64_t value, uint64_t timeoutNs)
{
    const auto poll = [this, id, value] {
        const auto semaphore = m_objects.get<GfxSemaphore>(id);
        return semaphore ? gfxSemaphoreWait(semaphore, value, 0) : GFX_RESULT_ERROR_NOT_FOUND;
    };
    wait(poll, timeoutNs);
}

bool Waits::pending() const
{
    return !m_waits.empty();
}

void Waits::poll()
{
    const auto now = std::chrono::steady_clock::now();
    for (auto it = m_waits.begin(); it != m_waits.end();) {
        const GfxResult result = it->poll();
        if (result == GFX_RESULT_TIMEOUT && now < it->deadline) {
            ++it;
            continue;
        }
        m_connection.sendReply(it->request, result, [](protocol::Writer&) {});
        it = m_waits.erase(it);
    }
}

void Waits::clear()
{
    m_waits.clear();
}

void Waits::wait(std::function<GfxResult()> poll, uint64_t timeoutNs)
{
    const GfxResult result = poll();
    if (result != GFX_RESULT_TIMEOUT || timeoutNs == 0) {
        m_answer.reply(result);
        return;
    }
    m_waits.push_back({ m_answer.defer(), std::move(poll), deadlineAfter(timeoutNs) });
}

} // namespace gfx::backend::remote::server
