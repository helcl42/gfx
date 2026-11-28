#include "ObjectTable.h"

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace gfx::backend::remote::server {

void ObjectTable::put(uint64_t id, uint64_t parent, void* object, std::function<void()> release)
{
    m_objects[id] = { object, parent, std::move(release) };
}

void ObjectTable::erase(uint64_t id)
{
    m_objects.erase(id);
}

bool ObjectTable::attached(uint64_t id) const
{
    for (uint64_t at = id; at != 0;) {
        const auto it = m_objects.find(at);
        if (it == m_objects.end()) {
            return false;
        }
        at = it->second.parent;
    }
    return true;
}

size_t ObjectTable::releaseAll()
{
    std::vector<uint64_t> ids;
    for (const auto& [id, entry] : m_objects) {
        if (entry.release && attached(id)) {
            ids.push_back(id);
        }
    }
    std::sort(ids.begin(), ids.end(), std::greater<>());
    const auto entries = std::exchange(m_objects, {});
    for (const uint64_t id : ids) {
        entries.at(id).release();
    }
    return ids.size();
}

} // namespace gfx::backend::remote::server
