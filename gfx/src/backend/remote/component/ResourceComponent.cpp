#include "ResourceComponent.h"

#include "backend/remote/client/Calls.h"
#include "validator/Validations.h"

#include <algorithm>

namespace gfx::backend::remote::component {

// Buffer functions
GfxResult ResourceComponent::deviceCreateBuffer(GfxDevice device, const GfxBufferDescriptor* descriptor, GfxBuffer* outBuffer) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateBuffer(device, descriptor, outBuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<client::Buffer>(protocol::Command::DeviceCreateBuffer, device, descriptor, outBuffer);
    if (result == GFX_RESULT_SUCCESS) {
        client::toObject<client::Buffer>(*outBuffer)->info = { descriptor->size, descriptor->usage, descriptor->memoryProperties };
    }
    return result;
}

GfxResult ResourceComponent::deviceImportBuffer(GfxDevice device, const GfxBufferImportDescriptor* descriptor, GfxBuffer* outBuffer) const
{
    GfxResult validationResult = gfx::validator::validateDeviceImportBuffer(device, descriptor, outBuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult ResourceComponent::bufferDestroy(GfxBuffer buffer) const
{
    GfxResult validationResult = gfx::validator::validateBufferDestroy(buffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::BufferDestroy, buffer);
}

GfxResult ResourceComponent::bufferGetInfo(GfxBuffer buffer, GfxBufferInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateBufferGetInfo(buffer, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outInfo = client::toObject<client::Buffer>(buffer)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult ResourceComponent::bufferGetNativeHandle(GfxBuffer buffer, void** outHandle) const
{
    GfxResult validationResult = gfx::validator::validateBufferGetNativeHandle(buffer, outHandle);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult ResourceComponent::bufferMap(GfxBuffer buffer, uint64_t offset, uint64_t size, void** outMappedPointer) const
{
    GfxResult validationResult = gfx::validator::validateBufferMap(buffer, outMappedPointer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Buffer>(buffer);
    if (offset > object->info.size) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // The client's copy starts as the buffer's contents, so writing part of it keeps the rest
    const uint64_t length = size == GFX_WHOLE_SIZE ? object->info.size - offset : size;
    const GfxResult result = object->connection.call(
        protocol::Command::BufferMap,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(offset);
            writer.value(length);
        },
        [&](protocol::Reader& reader) {
            object->mapping.resize(length);
            reader.bytes(object->mapping.data(), length);
        });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    object->mapped = true;
    object->mappingOffset = offset;
    *outMappedPointer = object->mapping.data();
    return GFX_RESULT_SUCCESS;
}

GfxResult ResourceComponent::bufferMapAsync(GfxBuffer buffer, uint64_t offset, uint64_t size, void** outMappedPointer) const
{
    return bufferMap(buffer, offset, size, outMappedPointer);
}

GfxResult ResourceComponent::bufferUnmap(GfxBuffer buffer) const
{
    GfxResult validationResult = gfx::validator::validateBufferUnmap(buffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Buffer>(buffer);
    // A read mapping goes back empty, as on WebGPU its writes do not reach the buffer
    const bool readOnly = (object->info.usage & GFX_BUFFER_USAGE_MAP_READ) && !(object->info.usage & GFX_BUFFER_USAGE_MAP_WRITE);
    const uint64_t size = readOnly ? 0 : object->mapping.size();
    const GfxResult result = object->connection.post(protocol::Command::BufferUnmap, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(size);
        writer.bytes(object->mapping.data(), size);
    });
    object->mapped = false;
    object->mapping.clear();
    return result;
}

GfxResult ResourceComponent::bufferFlushMappedRange(GfxBuffer buffer, uint64_t offset, uint64_t size) const
{
    GfxResult validationResult = gfx::validator::validateBufferFlushMappedRange(buffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Buffer>(buffer);
    const uint64_t end = object->mappingOffset + object->mapping.size();
    const uint64_t length = size == GFX_WHOLE_SIZE ? end - offset : size;
    if (offset < object->mappingOffset || offset > end || length > end - offset) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return object->connection.post(protocol::Command::BufferFlushMappedRange, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(offset);
        writer.value(length);
        writer.bytes(object->mapping.data() + (offset - object->mappingOffset), length);
    });
}

GfxResult ResourceComponent::bufferInvalidateMappedRange(GfxBuffer buffer, uint64_t offset, uint64_t size) const
{
    GfxResult validationResult = gfx::validator::validateBufferInvalidateMappedRange(buffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Buffer>(buffer);
    const uint64_t end = object->mappingOffset + object->mapping.size();
    const uint64_t length = size == GFX_WHOLE_SIZE ? end - offset : size;
    if (offset < object->mappingOffset || offset > end || length > end - offset) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return object->connection.call(
        protocol::Command::BufferInvalidateMappedRange,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(offset);
            writer.value(length);
        },
        [&](protocol::Reader& reader) { reader.bytes(object->mapping.data() + (offset - object->mappingOffset), length); });
}

// Texture functions
GfxResult ResourceComponent::deviceCreateTexture(GfxDevice device, const GfxTextureDescriptor* descriptor, GfxTexture* outTexture) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateTexture(m_facts, device, descriptor, outTexture);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<client::Texture>(protocol::Command::DeviceCreateTexture, device, descriptor, outTexture);
    if (result == GFX_RESULT_SUCCESS) {
        client::toObject<client::Texture>(*outTexture)->info = {
            .type = descriptor->type,
            .size = descriptor->size,
            .arrayLayerCount = descriptor->arrayLayerCount,
            .mipLevelCount = descriptor->mipLevelCount,
            .sampleCount = descriptor->sampleCount,
            .format = descriptor->format,
            .usage = descriptor->usage,
        };
    }
    return result;
}

GfxResult ResourceComponent::deviceImportTexture(GfxDevice device, const GfxTextureImportDescriptor* descriptor, GfxTexture* outTexture) const
{
    GfxResult validationResult = gfx::validator::validateDeviceImportTexture(m_facts, device, descriptor, outTexture);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult ResourceComponent::textureDestroy(GfxTexture texture) const
{
    GfxResult validationResult = gfx::validator::validateTextureDestroy(texture);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::TextureDestroy, texture);
}

GfxResult ResourceComponent::textureGetInfo(GfxTexture texture, GfxTextureInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateTextureGetInfo(texture, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outInfo = client::toObject<client::Texture>(texture)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult ResourceComponent::textureGetNativeHandle(GfxTexture texture, void** outHandle) const
{
    GfxResult validationResult = gfx::validator::validateTextureGetNativeHandle(texture, outHandle);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult ResourceComponent::textureGetLayout(GfxTexture texture, GfxTextureLayout* outLayout) const
{
    GfxResult validationResult = gfx::validator::validateTextureGetLayout(texture, outLayout);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::query(protocol::Command::TextureGetLayout, texture, outLayout);
}

GfxResult ResourceComponent::textureCreateView(GfxTexture texture, const GfxTextureViewDescriptor* descriptor, GfxTextureView* outView) const
{
    GfxResult validationResult = gfx::validator::validateTextureCreateView(m_facts, texture, descriptor, outView);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create(protocol::Command::TextureCreateView, texture, descriptor, outView);
}

// TextureView functions
GfxResult ResourceComponent::textureViewDestroy(GfxTextureView textureView) const
{
    GfxResult validationResult = gfx::validator::validateTextureViewDestroy(textureView);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::TextureViewDestroy, textureView);
}

// Sampler functions
GfxResult ResourceComponent::deviceCreateSampler(GfxDevice device, const GfxSamplerDescriptor* descriptor, GfxSampler* outSampler) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateSampler(device, descriptor, outSampler);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create(protocol::Command::DeviceCreateSampler, device, descriptor, outSampler);
}

GfxResult ResourceComponent::samplerDestroy(GfxSampler sampler) const
{
    GfxResult validationResult = gfx::validator::validateSamplerDestroy(sampler);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::SamplerDestroy, sampler);
}

// Shader functions
GfxResult ResourceComponent::deviceCreateShader(GfxDevice device, const GfxShaderDescriptor* descriptor, GfxShader* outShader) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateShader(device, descriptor, outShader);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create(protocol::Command::DeviceCreateShader, device, descriptor, outShader);
}

GfxResult ResourceComponent::shaderDestroy(GfxShader shader) const
{
    GfxResult validationResult = gfx::validator::validateShaderDestroy(shader);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::ShaderDestroy, shader);
}

// BindGroupLayout functions
GfxResult ResourceComponent::deviceCreateBindGroupLayout(GfxDevice device, const GfxBindGroupLayoutDescriptor* descriptor, GfxBindGroupLayout* outLayout) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateBindGroupLayout(device, descriptor, outLayout);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::create<client::BindGroupLayout>(protocol::Command::DeviceCreateBindGroupLayout, device, descriptor, outLayout);
    if (result == GFX_RESULT_SUCCESS) {
        auto* layout = client::toObject<client::BindGroupLayout>(*outLayout);
        for (uint32_t i = 0; i < descriptor->entryCount; ++i) {
            layout->bindings.push_back({ descriptor->entries[i].binding, std::max(descriptor->entries[i].count, 1u) });
        }
    }
    return result;
}

GfxResult ResourceComponent::bindGroupLayoutDestroy(GfxBindGroupLayout bindGroupLayout) const
{
    GfxResult validationResult = gfx::validator::validateBindGroupLayoutDestroy(bindGroupLayout);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::BindGroupLayoutDestroy, bindGroupLayout);
}

// BindGroup functions
GfxResult ResourceComponent::deviceCreateBindGroup(GfxDevice device, const GfxBindGroupDescriptor* descriptor, GfxBindGroup* outBindGroup) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateBindGroup(m_facts, device, descriptor, outBindGroup);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create(protocol::Command::DeviceCreateBindGroup, device, descriptor, outBindGroup);
}

GfxResult ResourceComponent::bindGroupDestroy(GfxBindGroup bindGroup) const
{
    GfxResult validationResult = gfx::validator::validateBindGroupDestroy(bindGroup);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::BindGroupDestroy, bindGroup);
}

} // namespace gfx::backend::remote::component
