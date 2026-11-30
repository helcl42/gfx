#ifndef GFX_BACKEND_REMOTE_SERVER_OBJECT_TABLE_H
#define GFX_BACKEND_REMOTE_SERVER_OBJECT_TABLE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace gfx::backend::remote::server {

// The client's objects by id, each with the object it was made from
class ObjectTable {
public:
    template <typename H>
    H get(uint64_t id) const
    {
        const auto it = m_objects.find(id);
        return it == m_objects.end() ? nullptr : static_cast<H>(it->second.object);
    }

    // release is empty for an object that another one releases, such as an adapter, a queue or a swapchain's view
    void put(uint64_t id, uint64_t parent, void* object, std::function<void()> release = {});
    void erase(uint64_t id);
    // Whether the object and everything it was made from, up to its instance, are still here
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
    };

    std::unordered_map<uint64_t, Entry> m_objects;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_OBJECT_TABLE_H
