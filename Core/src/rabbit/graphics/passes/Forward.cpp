#include "RabBitCommon.h"
#include "Forward.h"
#include "ModelData.h"
#include "LightingData.h"

#include "graphics/RenderResource.h"
#include "graphics/RenderInterface.h"
#include "graphics/View.h"

#include "entity/Scene.h"

#include "codeGen/ShaderDefines.h"

using namespace RB::Entity;
using namespace RB::Graphics::Shader;

namespace RB::Graphics
{
    struct ForwardEntry : public RenderPassEntry
    {
        ModelEntryData*     entries;
        uint32_t            entryCount;
        LightingData        lighting;
    };

    RenderPassConfig ForwardPass::GetConfiguration(const RenderPassSettings* setting)
    {
        m_Settings = *(const ForwardSettings*)setting;

        return RenderPassConfig
            {
                // Dependencies
                {
                    RenderTextureInputDesc{"Lit",       0}, // In-/output
                    RenderTextureInputDesc{"Depth",     1}, // In-/output
                    RenderTextureInputDesc{"ShadowMap", -1} // Optional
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
                        .flags    = kRTFlag_AllowRenderTarget
                    },

                    RenderResourceDesc {
                        .name     = "Hyper Depth",
                        .format   = RenderResourceFormat::D32_FLOAT,
                        .type     = RenderResourcePassType::Tex2D,
                        .typeDesc = { kRTSize_Full, kRTSize_Full, 1 },
                        .flags    = kRTFlag_None
                    }
                },

                // Async compute compatible
                false,

                kViewerListPerspective_Camera
            };
    }

    RenderPassEntry* ForwardPass::SubmitEntry(ViewContext* view_context, const Scene* const scene, FrameAllocator* allocator)
    {
        uint8_t composition_modes = CompositionModeBit(CompositionMode::Opaque) | CompositionModeBit(CompositionMode::Cutout) | CompositionModeBit(CompositionMode::Blended);
        if (m_Settings.transparentOnly)
            composition_modes = CompositionModeBit(CompositionMode::Blended);

        auto entries = GatherModelEntries(view_context, kViewerListPerspective_Camera, composition_modes, allocator);

        if (entries.empty())
        {
            return nullptr;
        }

        ForwardEntry* entry = allocator->Allocate<ForwardEntry>();
        entry->entries      = entries.data();
        entry->entryCount   = entries.size();
        entry->lighting     = GatherLightingData(scene, allocator);

        return entry;
    }

    void ForwardPass::Render(RenderPassInput& in)
    {
        in.ri->SetVertexShader(VS_Forward);
        in.ri->SetPixelShader(PS_Forward);

        in.ri->PushRenderTarget(in.outputRes[0], 0);
        in.ri->SetDepthStencil(in.outputRes[1]);

        ForwardEntry* entry = (ForwardEntry*)in.entryContext;

        // Set the frame constants
        in.viewContext->SetFrameConstants(kGeometryGlobals_FC, in.ri);

        // Light & shadows (same for every model)
        BindLightingData(entry->lighting, in, in.dependencyRes[2], kGeometryGlobals_ApplyLighting, kPsForward_ShadowSlices);

        RenderModelEntries(Span<ModelEntryData>(entry->entries, entry->entryCount), kGeometryGlobals_ModelCB, kPsForward_Albedo, kPsForward_Normal, 
            in.ri, in.viewContext->viewFrustum.IsReversedDepth());
    }
}