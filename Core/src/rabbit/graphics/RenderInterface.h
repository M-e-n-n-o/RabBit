#pragma once

#include "View.h"

namespace RB::Math
{
    struct Float4;
}

namespace RB::Graphics
{
    // GPU markers
#if !defined(RB_CONFIG_DIST)
    #define RB_MARKER_GPU_SCOPED(render_interface, name)                MarkerGpuScoped rb_marker_gpu_scoped(render_interface, 0, name);
    #define RB_MARKER_GPU_SCOPED_COLOR(render_interface, name, color)   MarkerGpuScoped rb_marker_gpu_scoped(render_interface, color, name);
#else
    #define RB_MARKER_GPU_SCOPED(render_interface, name)
    #define RB_MARKER_GPU_SCOPED_COLOR(render_interface, name, color)
#endif

    class RenderResource;
    class ReadbackBuffer;
    class RenderTargetBundle;
    enum class ResourceState;

    enum class BlendMode
    {
        None,
        SrcAlphaLerp
    };

    enum class CullMode
    {
        None,
        Front,
        Back
    };

    enum class DepthMode
    {
        PassAll,
        PassFurther,
        PassCloser,
    };

    static const int32_t NullShader = -1;

    class GpuGuard
    {
    public:
        virtual ~GpuGuard() = default;

        virtual bool IsFinishedRendering() const = 0;
        virtual void WaitUntilFinishedRendering() = 0; // TODO Implement a timer functionality here to check how long we keep waiting here

    protected:
        GpuGuard() = default;
    };

    class RenderInterface
    {
    public:
        virtual ~RenderInterface() = default;

        virtual void InvalidateState(bool executed_external_code) = 0;

        Shared<GpuGuard> ExecuteOnGpu();

        virtual void GpuWaitOn(GpuGuard* guard) = 0;

        // You should normally not have to manually transition resources, this will be done automatically
        virtual void TransitionResource(RenderResource* resource, ResourceState state) = 0;
        virtual void FlushResourceBarriers() = 0;
        // Flushes all possible pending things, also resource barriers
        virtual void FlushAllPending() = 0;

        virtual void SetVertexShader(int32_t shader_index) = 0;
        virtual void SetPixelShader(int32_t shader_index) = 0;
        virtual void SetComputeShader(int32_t shader_index) = 0;

        virtual void SetIndexBuffer(RenderResource* index_resource) = 0;
        virtual void SetVertexBuffer(RenderResource* vertex_resource, uint32_t slot = 0) = 0;
        virtual void SetVertexBuffers(RenderResource** vertex_resources, uint32_t resource_count, uint32_t start_slot = 0) = 0;

        virtual void PushRenderTarget(RenderResource* color_target, uint32_t index = 0) = 0;
        virtual void PopRenderTarget(uint32_t index = 0) = 0;
        virtual void SetDepthStencil(RenderResource* ds_target) = 0;
        virtual void ClearRenderTargets() = 0;

        virtual void SetConstantShaderData(uint32_t slot, const void* data, uint32_t data_size) = 0;
        virtual void ClearConstantShaderData() = 0;

        virtual void SetShaderResourceInput(uint32_t handle, RenderResource* resource) = 0;
        virtual void SetRandomReadWriteInput(uint32_t handle, RenderResource* resource) = 0;
        virtual void ClearResourceInputs() = 0;

        virtual void SetViewport(const Viewport& viewport) = 0;
        virtual void SetViewports(const Viewport* viewports, uint32_t total_viewports) = 0;

        virtual void SetScissor(const Viewport& scissor) = 0;
        virtual void SetScissors(const Viewport* scissors, uint32_t total_scissors) = 0;

        virtual void SetBlendMode(const BlendMode& mode) = 0;
        virtual void SetCullMode(const CullMode& mode) = 0;
        virtual void SetDepthMode(const DepthMode& mode, bool write_depth, bool reversed_depth) = 0;

        virtual void Clear(RenderResource* resource); // Clears to black
        virtual void Clear(RenderResource* resource, const Math::Float4& color) = 0;
        virtual void ClearDepth(RenderResource* resource, bool reversed_depth);

        virtual void UploadDataToResource(RenderResource* resource, const void* data, uint64_t data_size) = 0;
        virtual void UploadDataToResource(void* native_resource, RenderResourceType prim_type, RenderResourceFormat format, const void* data, uint64_t data_size) = 0;
        virtual void CopyResource(RenderResource* src, RenderResource* dst) = 0;
        virtual void Readback(RenderResource* src, ReadbackBuffer* dst) = 0;

        void Draw();
        void DrawInstanced(uint32_t instances);
        void Dispatch(uint32_t thread_groups_x, uint32_t thread_groups_y, uint32_t thread_groups_z);

        virtual void MarkerBegin(uint64_t color, const char* name) = 0;
        virtual void MarkerEnd() = 0;

        virtual void BeginQuery(Query* query) = 0;
        virtual void EndQuery(Query* query) = 0;

        virtual void* GetNativeInterface() const = 0;

        static RenderInterface* Create(bool allow_only_copy_operations);

    protected:
        RenderInterface() = default;

        bool NeedsIntermediateExecute();

        virtual Shared<GpuGuard> ExecuteInternal() = 0;
        virtual void DrawInternal() = 0;
        virtual void DrawInstancedInternal(uint32_t instances) = 0;
        virtual void DispatchInternal(uint32_t thread_groups_x, uint32_t thread_groups_y, uint32_t thread_groups_z) = 0;
    };

#if !defined(RB_CONFIG_DIST)
    class MarkerGpuScoped
    {
    public:
        MarkerGpuScoped(RenderInterface* i, uint64_t color, const char* name)
            : m_Interface(i)
        {
            m_Interface->MarkerBegin(color, name);
        }

        ~MarkerGpuScoped()
        {
            m_Interface->MarkerEnd();
        }

    private:
        RenderInterface* m_Interface;
    };
#endif
}