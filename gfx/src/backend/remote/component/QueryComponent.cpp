#include "QueryComponent.h"

#include "backend/remote/client/Calls.h"
#include "validator/Validations.h"

namespace gfx::backend::remote::component {

// QuerySet functions
GfxResult QueryComponent::deviceCreateQuerySet(GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateQuerySet(m_facts, device, descriptor, outQuerySet);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create<protocol::Command::DeviceCreateQuerySet>(device, descriptor, outQuerySet);
}

GfxResult QueryComponent::querySetDestroy(GfxQuerySet querySet) const
{
    GfxResult validationResult = gfx::validator::validateQuerySetDestroy(querySet);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::QuerySetDestroy>(querySet);
}

} // namespace gfx::backend::remote::component
