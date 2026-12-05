#pragma once

#include "RabBitCommon.h"

#include "graphics/View.h"
#include "graphics/RenderResource.h"
#include "graphics/RenderInterface.h"
#include "graphics/shaders/shared/Common.h"

#include "entity/components/Mesh.h"

namespace RB::Graphics
{
    struct ModelEntryData
    {
        Shared<VertexBuffer>    vb_primary;
        Shared<VertexBuffer>    vb_secondary;
        Shared<IndexBuffer>     ib;
        Shared<Texture>         albedoTex;
        Shared<Texture>         normalTex;
        Math::Float4x4	        modelMatrix;
        Entity::CompositionMode compositionMode;
        Math::Float3            diffuseColor;
        float                   cutoutThreshold;
        float                   transparencyFactor;
        float                   metallicness;
        float                   roughness;
        float                   clearcoat;
    };

    inline constexpr uint8_t CompositionModeBit(Entity::CompositionMode mode)
    {
        return (uint8_t)(1u << (uint8_t)mode);
    }

    inline Span<ModelEntryData> GatherModelEntries(ViewContext* ctx, ViewerListPerspective perspective, uint8_t composition_mask, FrameAllocator* allocator)
    {
        auto renderables = ctx->viewerLists[perspective]->GetViewables();

        if (renderables.empty())
        {
            return Span<ModelEntryData>();
        }

        ModelEntryData* entries = allocator->Allocate<ModelEntryData>(renderables.size());

        uint32_t total_entries = 0;

        for (const ViewableEntry& viewable_entry : renderables)
        {
            const auto* renderable = viewable_entry.component;
        
            // TODO: GameObjects that use the same static Mesh & Material should be instanced.
            // It would be a good idea to add a SetInstancedData method to the ViewContext and macro's
            // in the shaders so that it, for examply, automatically picks the correct instanced model matrix
            // in the Transform helper functions.

            Entity::Material*        mat         = nullptr;
            Entity::Mesh::VertexPack vp;
            Shared<VertexBuffer>     prim_buffer = nullptr;
            Shared<VertexBuffer>     sec_buffer  = nullptr;
            if (viewable_entry.type == ViewableEntryType::Mesh)
            {
                const auto* mesh_renderable = (Entity::MeshRenderable*)renderable;
                const auto* mesh = mesh_renderable->GetMesh();

                mat         = mesh_renderable->GetMaterial();
                vp          = mesh->GetVertexPack();
                prim_buffer = vp.primaryBuffer;
                sec_buffer  = vp.secondaryBuffer;
            }
            else
            {
                const auto* mesh_renderable = (Entity::SkinnedMeshRenderable*)renderable;
                const auto* mesh = mesh_renderable->GetMesh();

                mat         = mesh_renderable->GetMaterial();
                vp          = mesh->GetVertexPack();
                prim_buffer = ctx->scheduledSkinning ? mesh_renderable->GetSkinnedPrimaryBuffer() : vp.primaryBuffer;
                sec_buffer  = ctx->scheduledSkinning ? mesh_renderable->GetSkinnedSecondaryBuffer() : vp.secondaryBuffer;;
            }

            if ((CompositionModeBit(mat->GetCompositionMode()) & composition_mask) == 0)
            {
                // Filtered out by the pass
                continue;
            }

            if (mat->GetCutoutThreshold() > 0.99999f)
            {
                // This object will never actually be visible, so don't bother rendering
                continue;
            }

            const Shared<Texture2D>&    albedo      = mat->GetAlbedoTexture();
            const Shared<Texture2D>&    normal      = mat->GetNormalTexture();

            if (!prim_buffer || !prim_buffer->ContentsReady() ||
                (sec_buffer && !sec_buffer->ContentsReady()) ||
                (vp.indexBuffer && !vp.indexBuffer->ContentsReady()) ||
                !albedo || !albedo->ContentsReady() ||
                (normal && !normal->ContentsReady()))
            {
                continue;
            }

            const Entity::Transform* transform = renderable->GetGameObject()->GetComponent<Entity::Transform>();
            const Math::Float4x4     model_mat = transform->GetLocalToWorldMatrix();

            ModelEntryData entry = {};
            entry.vb_primary         = prim_buffer;
            entry.vb_secondary       = sec_buffer;
            entry.ib                 = vp.indexBuffer;
            entry.albedoTex          = albedo;
            entry.normalTex          = normal;
            entry.modelMatrix        = model_mat;
            entry.compositionMode    = mat->GetCompositionMode();
            entry.diffuseColor       = mat->GetDiffuseColor();
            entry.cutoutThreshold    = mat->GetCutoutThreshold();
            entry.transparencyFactor = mat->GetTransparencyFactor();
            entry.metallicness       = mat->GetMetallicness();
            entry.roughness          = mat->GetRoughness();
            entry.clearcoat          = mat->GetClearCoat();

            entries[total_entries++] = entry;
        }

        return Span<ModelEntryData>(entries, total_entries);
    }

    inline void RenderModelEntries(const Span<ModelEntryData>& entries, uint32_t cb_slot, uint32_t albedo_handle, uint32_t normal_handle, RenderInterface* ri, bool reversed_depth)
    {
        ri->SetCullMode(CullMode::Back);

        for (int i = 0; i < entries.size(); ++i)
        {
            ModelEntryData& model_entry = entries[i];

            float cutout_threshold = 0.0f;
            float transparency_factor = 1.0f;
            if (model_entry.compositionMode == Entity::CompositionMode::Blended)
            {
                transparency_factor = model_entry.transparencyFactor;
                ri->SetBlendMode(BlendMode::SrcAlphaLerp);
                ri->SetDepthMode(DepthMode::PassCloser, false, reversed_depth);
            }
            else
            {
                if (model_entry.compositionMode == Entity::CompositionMode::Cutout)
                {
                    cutout_threshold = model_entry.cutoutThreshold;
                }

                ri->SetBlendMode(BlendMode::None);
                ri->SetDepthMode(DepthMode::PassCloser, true, reversed_depth);
            }

            RenderResource* vbos[2];
            vbos[0] = model_entry.vb_primary.get();
            if (model_entry.vb_secondary)
                vbos[1] = model_entry.vb_secondary.get();

            ri->SetVertexBuffers(vbos, model_entry.vb_secondary ? 2 : 1);

            if (model_entry.ib)
            {
                ri->SetIndexBuffer(model_entry.ib.get());
            }

            Shader::ModelCB cb = {};
            cb.localToWorldMat    = model_entry.modelMatrix;
            cb.cutoutThreshold    = cutout_threshold;
            cb.transparencyFactor = transparency_factor;
            cb.diffuseColor       = model_entry.diffuseColor;
            cb.metallicness       = model_entry.metallicness;
            cb.roughness          = model_entry.roughness;
            cb.clearcoat          = model_entry.clearcoat;
            cb.normalMapType      = Shader::NORMAL_MAP_TYPE_NONE;

            if (model_entry.normalTex)
            {
                if (model_entry.normalTex->GetFormat() == RenderResourceFormat::BC5_UNORM)
                    cb.normalMapType = Shader::NORMAL_MAP_TYPE_XY;
                else
                    cb.normalMapType = Shader::NORMAL_MAP_TYPE_XYZ;
            }

            ri->SetConstantShaderData(cb_slot, &cb, sizeof(Shader::ModelCB));

            ri->SetShaderResourceInput(albedo_handle, model_entry.albedoTex.get());
            if (model_entry.normalTex)
                ri->SetShaderResourceInput(normal_handle, model_entry.normalTex.get());

            ri->Draw();
        }
    }
}