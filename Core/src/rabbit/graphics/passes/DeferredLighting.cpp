#include "RabBitCommon.h"
#include "DeferredLighting.h"
#include "LightingData.h"

#include "graphics/RenderResource.h"
#include "graphics/RenderInterface.h"
#include "graphics/View.h"

#include "entity/Scene.h"
#include "entity/components/Light.h"
#include "graphics/shaders/shared/Common.h"
#include "codeGen/ShaderDefines.h"

using namespace RB::Graphics::Shader;

namespace RB::Graphics
{
    struct DeferredLightingEntry : public RenderPassEntry
    {
        LightingData lighting;
    };

    RenderPassConfig DeferredLightingPass::GetConfiguration(const RenderPassSettings* setting)
    {
        const DeferredLightingSettings* s = (const DeferredLightingSettings*)setting;

        return RenderPassConfig
            {
                // Dependencies
                {
                    RenderTextureInputDesc{"GBuffer0",  -1},
                    RenderTextureInputDesc{"GBuffer1",  -1},
                    RenderTextureInputDesc{"ShadowMap", -1}  // Optional
                },

                // Working textures
                {},

                // Output textures
                {
                    RenderResourceDesc {
                        .name     = "Lit",
                        .format   = RenderResourceFormat::RGBA32_FLOAT,
                        .type     = RenderResourcePassType::Tex2D,
                        .typeDesc = { kRTSize_Full, kRTSize_Full, 1 },
                        .flags    = kRTFlag_AllowRandomReadWrites | kRTFlag_ClearBeforeGraph
                    }
                },

                // Async compute compatible
                false
            };
    }

    RenderPassEntry* DeferredLightingPass::SubmitEntry(ViewContext* view_context, const Entity::Scene* const scene, FrameAllocator* allocator)
    {
        DeferredLightingEntry* entry = allocator->Allocate<DeferredLightingEntry>();
        entry->lighting = GatherLightingData(scene, allocator);

        return entry;
    }

    void DeferredLightingPass::Render(RenderPassInput& inputs)
    {
        inputs.viewContext->SetFrameConstants(kApplyLightingGlobals_FC, inputs.ri);

        inputs.ri->SetComputeShader(CS_ApplyLightingDeferred);
        
        inputs.ri->SetShaderResourceInput(kCsApplyLightingDeferred_Gbuf0, inputs.dependencyRes[0]);
        inputs.ri->SetShaderResourceInput(kCsApplyLightingDeferred_Gbuf1, inputs.dependencyRes[1]);

        DeferredLightingEntry* entry = (DeferredLightingEntry*)inputs.entryContext;

        BindLightingData(entry->lighting, inputs, inputs.dependencyRes[2], kApplyLightingGlobals_ApplyLighting, kCsApplyLightingDeferred_ShadowSlices);

        inputs.ri->SetRandomReadWriteInput(kCsApplyLightingDeferred_Output, inputs.outputRes[0]);

        // TODO: Make this a dispatch indirect per BRDF type so that the shader doesn't diverge as much 
        // (cause it currently early outs if it doesn't have to shader)
        inputs.ri->Dispatch(ALIGN_8(inputs.viewContext->viewport.width) / 8, ALIGN_8(inputs.viewContext->viewport.height) / 8, 1);
    }
}