#ifndef GFX_BACKEND_REMOTE_COMPONENT_QUERY_COMPONENT_H
#define GFX_BACKEND_REMOTE_COMPONENT_QUERY_COMPONENT_H

#include "Facts.h"

#include <gfx/gfx.h>

namespace gfx::backend::remote::component {

class QueryComponent {
public:
    // QuerySet functions
    GfxResult deviceCreateQuerySet(GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet) const;
    GfxResult querySetDestroy(GfxQuerySet querySet) const;

private:
    Facts m_facts;
};

} // namespace gfx::backend::remote::component

#endif // GFX_BACKEND_REMOTE_COMPONENT_QUERY_COMPONENT_H
