#include "QueryComponent.h"

#include "backend/remote/client/Calls.h"

namespace gfx::backend::remote::component {

// QuerySet functions
GfxResult QueryComponent::deviceCreateQuerySet(GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet) const
{
    return client::create(protocol::Command::DeviceCreateQuerySet, device, descriptor, outQuerySet);
}

GfxResult QueryComponent::querySetDestroy(GfxQuerySet querySet) const
{
    return client::destroy(protocol::Command::QuerySetDestroy, querySet);
}

} // namespace gfx::backend::remote::component
