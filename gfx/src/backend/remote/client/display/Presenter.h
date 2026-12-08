#ifndef GFX_BACKEND_REMOTE_CLIENT_DISPLAY_PRESENTER_H
#define GFX_BACKEND_REMOTE_CLIENT_DISPLAY_PRESENTER_H

#include "Display.h"

#include <gfx/gfx.h>

#include <memory>

namespace gfx::backend::remote::client::display {

// A local device that owns the app's windows, on the backend GFX_REMOTE_PRESENTER picks
class Presenter {
public:
    // debug turns validation on, as the app asked for its own instance
    static std::unique_ptr<Presenter> create(bool debug);
    ~Presenter();

    GfxInstance instance() const;
    GfxAdapter adapter() const;
    // The descriptor's extent is the size of the frames the server renders
    std::unique_ptr<Display> createDisplay(GfxSurface surface, const GfxSwapchainDescriptor& descriptor) const;

private:
    Presenter() = default;

    bool createInstance(GfxBackend backend, bool debug);
    bool requestAdapter();
    bool createDevice();
    // SPIR-V where the device takes it, WGSL otherwise
    bool createShaders();
    bool createLayout();

    GfxInstance m_instance{};
    GfxAdapter m_adapter{};
    GfxDevice m_device{};
    GfxQueue m_queue{};
    GfxShader m_vertexShader{};
    GfxShader m_fragmentShader{};
    GfxBindGroupLayout m_layout{};
};

} // namespace gfx::backend::remote::client::display

#endif // GFX_BACKEND_REMOTE_CLIENT_DISPLAY_PRESENTER_H
