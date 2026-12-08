#ifndef GFX_BACKEND_REMOTE_CODEC_CODEC_FACTORY_H
#define GFX_BACKEND_REMOTE_CODEC_CODEC_FACTORY_H

#include "Encoding.h"
#include "IDecoder.h"
#include "IEncoder.h"
#include "Layout.h"

#include <memory>

namespace gfx::backend::remote::codec {

// Null for an encoding this build lacks or that cannot carry the layout's format
std::unique_ptr<IEncoder> createEncoder(Encoding encoding, const Layout& layout);
std::unique_ptr<IDecoder> createDecoder(Encoding encoding, const Layout& layout);

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_CODEC_FACTORY_H
