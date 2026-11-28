#ifndef GFX_BACKEND_REMOTE_CLIENT_PRESENTER_H
#define GFX_BACKEND_REMOTE_CLIENT_PRESENTER_H

#include <gfx/gfx.h>

#include <memory>
#include <vector>

namespace gfx::backend::remote::client {

// A local device that owns the app's windows; GFX_REMOTE_PRESENTER picks vulkan (default) or webgpu
class Presenter {
public:
    // debug turns validation on, as the app asked for its own instance
    static std::unique_ptr<Presenter> create(bool debug);
    ~Presenter();

    GfxInstance instance() const;
    GfxAdapter adapter() const;
    GfxDevice device() const;
    GfxQueue queue() const;
    GfxShader vertexShader() const;
    GfxShader fragmentShader() const;
    GfxBindGroupLayout layout() const;

private:
    Presenter() = default;

    GfxInstance m_instance{};
    GfxAdapter m_adapter{};
    GfxDevice m_device{};
    GfxQueue m_queue{};
    GfxShader m_vertexShader{};
    GfxShader m_fragmentShader{};
    GfxBindGroupLayout m_layout{};
};

// One window's swapchain, drawing each frame the server sends texel for texel
class Display {
public:
    // The descriptor's extent is the size of the frames the server renders
    static std::unique_ptr<Display> create(const Presenter& presenter, GfxSurface surface, const GfxSwapchainDescriptor& descriptor);
    ~Display();

    const GfxSwapchainInfo& info() const;
    GfxResult show(const uint8_t* pixels, uint32_t bytesPerRow);

private:
    explicit Display(const Presenter& presenter);

    const Presenter& m_presenter;
    GfxExtent2D m_frameExtent{};
    GfxSwapchain m_swapchain{};
    GfxSwapchainInfo m_info{};
    GfxRenderPass m_renderPass{};
    std::vector<GfxFramebuffer> m_framebuffers;
    GfxRenderPipeline m_pipeline{};
    GfxTexture m_frame{};
    GfxTextureView m_frameView{};
    GfxBindGroup m_bindGroup{};
    GfxCommandEncoder m_encoder{};
    GfxSemaphore m_imageAvailable{};
    std::vector<GfxSemaphore> m_renderFinished;
    GfxFence m_fence{};
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_PRESENTER_H
