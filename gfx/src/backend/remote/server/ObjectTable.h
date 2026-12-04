#ifndef GFX_BACKEND_REMOTE_SERVER_OBJECT_TABLE_H
#define GFX_BACKEND_REMOTE_SERVER_OBJECT_TABLE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace gfx::backend::remote::server {

// The client's objects by id, each under the object it was made from, or an orphan under that object's parent
class ObjectTable {
public:
    // Null for an orphan, which can only be taken
    template <typename H>
    H get(uint64_t id) const
    {
        const auto it = m_objects.find(id);
        return it == m_objects.end() || it->second.orphan ? nullptr : static_cast<H>(it->second.object);
    }

    // Erases the object and returns it, an orphan too
    template <typename H>
    H take(uint64_t id)
    {
        const auto it = m_objects.find(id);
        if (it == m_objects.end()) {
            return nullptr;
        }
        const auto object = static_cast<H>(it->second.object);
        erase(id);
        return object;
    }

    // release is empty for an object that another one releases, such as an adapter, a queue or a swapchain's view
    void put(uint64_t id, uint64_t parent, void* object, std::function<void()> release = {});
    void erase(uint64_t id);
    // Moves what was made from the object to its parent as orphans; the parent still outlives them
    void orphanChildren(uint64_t id);
    // Whether the object and the parents above it, up to its instance, are still here
    bool attached(uint64_t id) const;
    bool hasDescendants(uint64_t id) const;
    // Releases what is left, newest first: an object is only made after what it refers to.
    // An object whose parent was destroyed is left as the backend would leave it; returns how many were released
    size_t releaseAll();

private:
    bool descendsFrom(uint64_t id, uint64_t ancestor) const;

    struct Entry {
        void* object;
        uint64_t parent;
        std::function<void()> release;
        uint32_t children;
        bool orphan; // Made from an object that is gone
    };

    std::unordered_map<uint64_t, Entry> m_objects;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_OBJECT_TABLE_H
