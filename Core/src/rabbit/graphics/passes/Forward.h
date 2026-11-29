#pragma once
#include "graphics/RenderPass.h"

namespace RB::Graphics
{
    struct ForwardSettings : public RenderPassSettings
    {
        bool transparentOnly;

        ForwardSettings(bool transparent_only = false)
            : transparentOnly(transparent_only)
        {}
    };

    class ForwardPass : public RenderPass
    {
    public:
        const char* GetName() const override { return "Forward"; }

        RenderPassConfig GetConfiguration(const RenderPassSettings* settings) override;

        RenderPassEntry* SubmitEntry(ViewContext* view_context, const Entity::Scene* const scene, FrameAllocator* allocator) override;

        void Render(RenderPassInput& inputs) override;

    private:
        ForwardSettings m_Settings;
    };
}