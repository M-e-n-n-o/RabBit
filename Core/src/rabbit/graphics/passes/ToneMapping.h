#pragma once
#include "graphics/RenderPass.h"

namespace RB::Graphics
{
    struct ToneMappingSettings : public RenderPassSettings
    {
        float brightness;
        bool  applyGamma;
        bool  applyClearColor;
        float contrast;

        ToneMappingSettings(float brightness = 1.0f, float apply_gamma = true, float apply_clear_color = false)
            : brightness(brightness)
            , applyGamma(apply_gamma)
            , applyClearColor(apply_clear_color)
            , contrast(1.4f)
        {}
    };

    class ToneMappingPass : public RenderPass
    {
    public:
        const char* GetName() const override { return "ToneMapping"; }

        RenderPassConfig GetConfiguration(const RenderPassSettings* settings) override;

        RenderPassEntry* SubmitEntry(ViewContext* view_context, const Entity::Scene* const scene, FrameAllocator* allocator) override;

        void Render(RenderPassInput& inputs) override;

    private:
        ToneMappingSettings m_Settings;
    };
}