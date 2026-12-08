#ifndef GFX_BACKEND_REMOTE_CLIENT_DISPLAY_DISPLAY_H
#define GFX_BACKEND_REMOTE_CLIENT_DISPLAY_DISPLAY_H

#include <gfx/gfx.h>

#include <cstdint>
#include <vector>

namespace gfx::backend::remote::client::display {

// One window's swapchain, drawing each frame the server sends texel for texel
class Display {
public:
    ~Display();

    const GfxSwapchainInfo& info() const;
    GfxResult show(const uint8_t* pixels, uint32_t bytesPerRow);

private:
    friend class Presenter;

    Display(GfxDevice device, GfxQueue queue, GfxExtent2D frameExtent);

    GfxResult createSwapchain(GfxSurface surface, const GfxSwapchainDescriptor& descriptor);
    GfxResult createRenderPass();
    GfxResult createFramebuffers();
    GfxResult createPipeline(GfxShader vertexShader, GfxShader fragmentShader, GfxBindGroupLayout layout);
    // The texture each frame lands in, in the server's channel order
    GfxResult createFrame(GfxFormat serverFormat, GfxBindGroupLayout layout);
    // The encoder each frame is recorded in, and the semaphores and fence its submit waits on and signals
    GfxResult createSubmission();

    GfxResult upload(const uint8_t* pixels, uint32_t bytesPerRow);
    GfxResult record(uint32_t imageIndex);
    GfxResult submit(uint32_t imageIndex);
    GfxResult present(uint32_t imageIndex);

    const GfxDevice m_device;
    const GfxQueue m_queue;
    const GfxExtent2D m_frameExtent;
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

} // namespace gfx::backend::remote::client::display

#endif // GFX_BACKEND_REMOTE_CLIENT_DISPLAY_DISPLAY_H
