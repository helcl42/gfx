#include "ObjectTable.h"

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace gfx::backend::remote::server::objects {

void ObjectTable::put(uint64_t id, uint64_t parent, void* object, std::function<void()> release)
{
    m_objects[id] = { object, parent, std::move(release), 0, false };
    if (const auto it = m_objects.find(parent); it != m_objects.end()) {
        ++it->second.children;
    }
}

void ObjectTable::erase(uint64_t id)
{
    const auto it = m_objects.find(id);
    if (it == m_objects.end()) {
        return;
    }
    if (const auto parent = m_objects.find(it->second.parent); parent != m_objects.end()) {
        --parent->second.children;
    }
    if (it->second.children > 0) {
        std::vector<uint64_t> descendants;
        for (const auto& [other, entry] : m_objects) {
            if (descendsFrom(other, id)) {
                descendants.push_back(other);
            }
        }
        for (const uint64_t descendant : descendants) {
            m_objects.erase(descendant);
        }
    }
    m_objects.erase(id);
}

void ObjectTable::orphanChildren(uint64_t id)
{
    const auto it = m_objects.find(id);
    if (it == m_objects.end() || it->second.children == 0) {
        return;
    }
    const uint64_t parent = it->second.parent;
    for (auto& [other, entry] : m_objects) {
        if (entry.parent == id) {
            entry.parent = parent;
            entry.orphan = true;
        }
    }
    if (const auto adopter = m_objects.find(parent); adopter != m_objects.end()) {
        adopter->second.children += it->second.children;
    }
    it->second.children = 0;
}

bool ObjectTable::hasDescendants(uint64_t id) const
{
    if (const auto it = m_objects.find(id); it == m_objects.end() || it->second.children == 0) {
        return false;
    }
    for (const auto& [other, entry] : m_objects) {
        if (entry.release && descendsFrom(other, id)) {
            return true;
        }
    }
    return false;
}

size_t ObjectTable::releaseAll()
{
    std::vector<uint64_t> ids;
    for (const auto& [id, entry] : m_objects) {
        if (entry.release) {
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

bool ObjectTable::descendsFrom(uint64_t id, uint64_t ancestor) const
{
    for (auto it = m_objects.find(id); it != m_objects.end(); it = m_objects.find(it->second.parent)) {
        if (it->second.parent == ancestor) {
            return true;
        }
    }
    return false;
}

} // namespace gfx::backend::remote::server::objects
