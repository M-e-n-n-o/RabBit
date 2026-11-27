#pragma once

#include "graphics/RenderResource.h"
#include "graphics/RenderInterface.h"
#include "graphics/ResourceDefaults.h"
#include "graphics/shaders/shared/Common.h"

#include "entity/components/Light.h"

namespace RB::Graphics
{
    struct LightingData
    {
        // Just copy over all the entity info for now.
        // In future do most processing/calculations in SubmitEntry instead of Render method
        bool                     has_light;
        Entity::DirectionalLight light;

        LightingData()
            : has_light(false)
            , light(Math::Float3(0), Math::Float3(0))
        {
        }
    };

    inline LightingData GatherLightingData(const Entity::Scene* const scene, FrameAllocator* allocator)
    {
        const auto& lights = scene->GetComponentsWithTypeOf<Entity::DirectionalLight>(allocator);

        LightingData data;

        if (!lights.empty())
        {
            data.has_light = true;
            data.light = *lights[0];
            RB_ASSERT(LOGTAG_GRAPHICS, lights.size() == 1, "Only 1 directional light is currently supported");
        }

        return data;
    }

    inline void BindLightingData(const LightingData& data, RenderPassInput& in, RenderResource* shadow_map, uint32_t cb_slot, uint32_t shadow_slices_handle)
    {
        Shader::ApplyLightingCB cb = {};
        cb.light.direction = data.light.GetDirection();
        cb.light.color     = data.light.GetColor();

        if (shadow_map)
        {
            Texture* csm = (Texture*)shadow_map;
            cb.cascades = Math::Min(csm->GetArraySize(), (uint32_t)_countof(cb.shadowVPs));

            RB_ASSERT(LOGTAG_GRAPHICS, csm->GetArraySize() <= _countof(cb.shadowVPs), "Need to increase the max shadow slices in ApplyLightingCB");

            float split = 0.0f;
            for (int i = 0; i < cb.cascades; ++i)
            {
                const auto frustum = data.light.CalculateFrustum(in.viewContext->camera, in.viewContext->cameraTransform, i, &split, cb.cascades);

                cb.shadowVPs[i]         = frustum.GetWorldToViewMatrix() * frustum.GetViewToClipMatrix();
                cb.cascadeSplits.arr[i] = split;
            }

            in.ri->SetShaderResourceInput(shadow_slices_handle, shadow_map);
        }
        else
        {
            cb.cascades = 0;
            cb.shadowVPs[0] = Math::Float4x4();

            in.ri->SetShaderResourceInput(shadow_slices_handle, g_TexDefaultWhite.get());
        }

        in.ri->SetConstantShaderData(cb_slot, &cb, sizeof(Shader::ApplyLightingCB));
    }
}