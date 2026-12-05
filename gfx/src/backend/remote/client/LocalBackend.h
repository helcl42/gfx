#ifndef GFX_BACKEND_REMOTE_CLIENT_LOCAL_BACKEND_H
#define GFX_BACKEND_REMOTE_CLIENT_LOCAL_BACKEND_H

#include <gfx/gfx.h>

namespace gfx::backend::remote::client {

// The backend the environment variable names, vulkan or webgpu; without one, Vulkan where built, WebGPU otherwise
GfxBackend localBackend(const char* variable);

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_LOCAL_BACKEND_H
