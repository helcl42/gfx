#include "Server.h"

#include "Dispatch.h"

#include <algorithm>
#include <cstring>

namespace gfx::backend::remote::server {

bool Server::dispatchResource(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateBuffer:
        create(reader, gfxDeviceCreateBuffer);
        return true;
    case protocol::Command::BufferDestroy: {
        const auto id = reader.value<uint64_t>();
        m_mappings.erase(id);
        destroy<GfxBuffer>(id);
        return true;
    }
    case protocol::Command::BufferMap: {
        const auto id = reader.value<uint64_t>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        void* data = nullptr;
        const GfxResult result = gfxBufferMap(m_objects.get<GfxBuffer>(id), offset, size, &data);
        if (result == GFX_RESULT_SUCCESS) {
            m_mappings[id] = { static_cast<uint8_t*>(data), offset, size };
        }
        reply(result, [&](protocol::Writer& writer) { writer.bytes(data, size); });
        return true;
    }
    case protocol::Command::BufferUnmap: {
        const auto id = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.view(size);
        const auto it = m_mappings.find(id);
        if (reader.ok() && it != m_mappings.end()) {
            std::memcpy(it->second.data, data, std::min(size, it->second.size));
            m_mappings.erase(it);
        }
        check(gfxBufferUnmap(m_objects.get<GfxBuffer>(id)));
        return true;
    }
    case protocol::Command::BufferFlushMappedRange: {
        const auto id = reader.value<uint64_t>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.view(size);
        const auto it = m_mappings.find(id);
        if (!reader.ok() || it == m_mappings.end() || offset < it->second.offset || offset - it->second.offset + size > it->second.size) {
            check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return true;
        }
        std::memcpy(it->second.data + (offset - it->second.offset), data, size);
        check(gfxBufferFlushMappedRange(m_objects.get<GfxBuffer>(id), offset, size));
        return true;
    }
    case protocol::Command::BufferInvalidateMappedRange: {
        const auto id = reader.value<uint64_t>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const auto it = m_mappings.find(id);
        if (it == m_mappings.end() || offset < it->second.offset || offset - it->second.offset + size > it->second.size) {
            reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return true;
        }
        const GfxResult result = gfxBufferInvalidateMappedRange(m_objects.get<GfxBuffer>(id), offset, size);
        reply(result, [&](protocol::Writer& writer) { writer.bytes(it->second.data + (offset - it->second.offset), size); });
        return true;
    }
    case protocol::Command::DeviceCreateTexture:
        create(reader, gfxDeviceCreateTexture);
        return true;
    case protocol::Command::TextureDestroy:
        destroy<GfxTexture>(reader.value<uint64_t>());
        return true;
    case protocol::Command::TextureGetLayout: {
        GfxTextureLayout layout = GFX_TEXTURE_LAYOUT_UNDEFINED;
        const GfxResult result = gfxTextureGetLayout(object<GfxTexture>(reader), &layout);
        reply(result, [&](protocol::Writer& writer) { writer.value(layout); });
        return true;
    }
    case protocol::Command::TextureCreateView:
        create(reader, gfxTextureCreateView);
        return true;
    case protocol::Command::TextureViewDestroy:
        destroy<GfxTextureView>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceCreateSampler:
        create(reader, gfxDeviceCreateSampler);
        return true;
    case protocol::Command::SamplerDestroy:
        destroy<GfxSampler>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceCreateShader:
        create(reader, gfxDeviceCreateShader);
        return true;
    case protocol::Command::ShaderDestroy:
        destroy<GfxShader>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceCreateBindGroupLayout:
        create(reader, gfxDeviceCreateBindGroupLayout);
        return true;
    case protocol::Command::BindGroupLayoutDestroy:
        destroy<GfxBindGroupLayout>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceCreateBindGroup:
        create(reader, gfxDeviceCreateBindGroup);
        return true;
    case protocol::Command::BindGroupDestroy:
        destroy<GfxBindGroup>(reader.value<uint64_t>());
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
