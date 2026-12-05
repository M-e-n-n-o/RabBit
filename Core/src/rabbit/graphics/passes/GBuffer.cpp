#include "RabBitCommon.h"
#include "GBuffer.h"
#include "ModelData.h"

#include "graphics/RenderResource.h"
#include "graphics/RenderInterface.h"
#include "graphics/View.h"

#include "entity/Scene.h"

#include "codeGen/ShaderDefines.h"

using namespace RB::Entity;
using namespace RB::Graphics::Shader;

namespace RB::Graphics
{
    struct GBufferEntry : public RenderPassEntry
    {
        ModelEntryData*     entries;
        uint32_t            entryCount;
    };

    RenderPassConfig GBufferPass::GetConfiguration(const RenderPassSettings* setting)
    {
        const GBufferSettings* s = (const GBufferSettings*) setting;

        return RenderPassConfig
            {
                // Dependencies
                {
                    RenderTextureInputDesc{"GBuffer0", 0},
                    RenderTextureInputDesc{"GBuffer1", 1},
                    RenderTextureInputDesc{"Depth",    2},
                },

                // Working textures
                {},

                // Output textures
                {
                    RenderResourceDesc {
                        .name     = "GBuffer0",
                        .format   = RenderResourceFormat::RG32_UINT,
                        .type     = RenderResourcePassType::Tex2D,
                        .typeDesc = { kRTSize_Full, kRTSize_Full, 1 },
                        .flags    = kRTFlag_AllowRenderTarget | kRTFlag_ClearBeforeGraph
                    },

                    RenderResourceDesc {
                        .name     = "GBuffer1",
                        .format   = RenderResourceFormat::RG32_UINT,
                        .type     = RenderResourcePassType::Tex2D,
                        .typeDesc = { kRTSize_Full, kRTSize_Full, 1 },
                        .flags    = kRTFlag_AllowRenderTarget | kRTFlag_ClearBeforeGraph
                    },

                    RenderResourceDesc {
                        .name     = "Hyper Depth",
                        .format   = RenderResourceFormat::D32_FLOAT,
                        .type     = RenderResourcePassType::Tex2D,
                        .typeDesc = { kRTSize_Full, kRTSize_Full, 1 },
                        .flags    = kRTFlag_ClearBeforeGraph
                    }
                },

                // Async compute compatible
                false,

                kViewerListPerspective_Camera
            };
    }

    RenderPassEntry* GBufferPass::SubmitEntry(ViewContext* view_context, const Scene* const scene, FrameAllocator* allocator)
    {
        uint8_t composition_modes = CompositionModeBit(CompositionMode::Opaque) | CompositionModeBit(CompositionMode::Cutout);
        auto entries = GatherModelEntries(view_context, kViewerListPerspective_Camera, composition_modes, allocator);

        if (entries.empty())
        {
            return nullptr;
        }

        GBufferEntry* entry = allocator->Allocate<GBufferEntry>();
        entry->entries      = entries.data();
        entry->entryCount   = entries.size();

        return entry;
    }

    void GBufferPass::Render(RenderPassInput& in)
    {
        in.ri->SetVertexShader(VS_Gbuffer);
        in.ri->SetPixelShader(PS_Gbuffer);

        in.ri->PushRenderTarget(in.outputRes[0], 0);
        in.ri->PushRenderTarget(in.outputRes[1], 1);
        in.ri->SetDepthStencil(in.outputRes[2]);

        GBufferEntry* entry = (GBufferEntry*)in.entryContext;

        // Set the frame constants
        in.viewContext->SetFrameConstants(kGeometryGlobals_FC, in.ri);

        RenderModelEntries(Span<ModelEntryData>(entry->entries, entry->entryCount), kGeometryGlobals_ModelCB, kPsGbuffer_Albedo, kPsGbuffer_Normal, 
            in.ri, in.viewContext->viewFrustum.IsReversedDepth());
    }
}