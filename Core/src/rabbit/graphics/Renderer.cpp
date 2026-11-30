#include "RabBitCommon.h"
#include "Renderer.h"
#include "RenderInterface.h"
#include "RenderPass.h"
#include "Window.h"
#include "View.h"
#include "ViewerList.h"
#include "ResourceDefaults.h"
#include "ShaderSystem.h"
#include "RenderGraph.h"
#include "GpuTimer.h"

#include "codeGen/ShaderDefines.h"
#include "shaders/shared/Common.h"

#include "app/Application.h"
#include "app/FrameAllocator.h"
#include "events/WindowEvent.h"
#include "events/ApplicationEvent.h"

#include "entity/Scene.h"
#include "entity/components/Camera.h"
#include "entity/components/Transform.h"

#if RB_GRAPHICS_API_D3D12
#include "platform/graphics/d3d12/RendererD3D12.h"
#endif

#if RB_GRAPHICS_API_VULKAN
#include "platform/graphics/vulkan/RendererVK.h"
#endif

#if !defined(RB_CONFIG_DIST) && RB_PLATFORM_WINDOWS
#define USE_PIX
#include <pix3.h>
#endif

using namespace RB::Math;
using namespace RB::Events;

namespace RB::Graphics
{
    void RenderJob(JobData* data);

    struct RenderContext : public JobData
    {
        FrameAllocator*                     frameAllocator;
        FrameAllocationPageSet              lockedPageSet; // Filled in automatically when needed

        ViewContext*                        viewContexts;
        uint32_t                            totalViewContexts;

        uint32_t*                           renderGraphSizeIDs;

        List<Renderer::BackBufferGuard>*    backBufferAvailabilityGuards;

        RenderGraphContext*                 graphContext;
        RenderGraph**                       renderGraphs;
        RenderPassEntry***                  renderPassEntries;

        RenderInterface*                    graphicsInterface;

        ThreadedVariable<uint64_t>*         renderFrameIndex;

        Timer*                              presentTimer;
        double*                             presentTimeInverval;
        Mutex*                              presentTimerMutex;

        VertexBuffer*                       backBufferCopyVB;

        GpuTimer*                           gpuTimer;
        Shared<TimestampQuery>              fullFrameQuery;
#if !defined(RB_CONFIG_DIST)
        Shared<TimestampQuery>              frameQuery;
        List<Shared<TimestampQuery>>        contextQueries;
        Shared<TimestampQuery>              presentCopiesQuery;
#endif

        std::function<void()>               OnRenderFrameStart;
        std::function<void()>               OnRenderFrameEnd;
        std::function<void()>               SyncWithGpu;
        std::function<void()>               ProcessEvents;

        RenderContext(FrameAllocator* allocator)
            : frameAllocator(allocator)
        {
            // Lock the frame data so it doesn't get overwritten.
            // This gets unlocked again at the end of a job/when it is overwritten
            lockedPageSet = frameAllocator->LockCurrentPageSet();
        }

        void OnDestroy(bool overwritten) override
        {
            frameAllocator->UnlockPageSet(lockedPageSet);
        }
    };

    enum ForceSyncState
    {
        kForceSyncState_None = 0,
        kForceSyncState_RenderSyncing,
        kForceSyncState_MainSyncing,
        kForceSyncState_MainSyncingSafe, // Main is syncing from the known location (end of SubmitFrame)
    };

    Renderer::Renderer(bool multi_threading_support)
        : EventListener(kEventCat_Windowing | kEventCat_Application, true)
        , m_IsShutdown(true)
        , m_MultiThreadingSupport(multi_threading_support)
        , m_RenderFrameIndex(0)
        , m_ForceSync(kForceSyncState_None)
        , m_PresentTimeInverval(0)
    {

    }

    void Renderer::Init(uint64_t allocator_page_size)
    {
        m_IsShutdown = false;

        m_RenderAllocator = new FrameAllocator("Render Allocator", 3, allocator_page_size);

        m_ShaderSystem = new ShaderSystem();

        // Initialize default resources
        InitResourceDefaults();

        m_GraphicsInterface = RenderInterface::Create(false);

        if (m_MultiThreadingSupport)
        {
            m_RenderThread = new WorkerThread("Render Thread", ThreadPriority::High);

            m_RenderJobType = m_RenderThread->AddJobType(&RenderJob, true);
        }

        m_RenderFrameIndex.SetValue(0);
        m_ForceSync.SetValue(kForceSyncState_None);

        m_RenderGraphContext = new RenderGraphContext();
        m_CurrentValidRenderGraphSizes = 0;
        m_RenderGraphSizeIDs = nullptr;
        for (uint32_t i = 0; i < kRenderGraphType_Count; ++i)
        {
            m_RenderGraphs[i] = nullptr;
        }

        float vertices[] =
        {   // Pos          UV
            -1.0f,  1.0f,   0.0f, 0.0f,
             1.0f,  1.0f,   1.0f, 0.0f,
            -1.0f, -1.0f,   0.0f, 1.0f,
             1.0f, -1.0f,   1.0f, 1.0f,
        };

        m_BackBufferCopyVB = VertexBuffer::Create("BackBuffer copy VB", TopologyType::TriangleStrip, vertices, 4 * sizeof(float), sizeof(vertices));

        m_FullFrameQuery = TimestampQuery::Create("Full-Frame");

#if !defined(RB_CONFIG_DIST)
        m_FrameQuery = TimestampQuery::Create("Frame");
        m_PresentCopiesQuery = TimestampQuery::Create("Present Copies");
#endif

        m_GpuTimer = new GpuTimer();
    }

    Renderer::~Renderer()
    {
        if (!m_IsShutdown)
        {
            RB_LOG_ERROR(LOGTAG_GRAPHICS, "Deleting renderer before shutting it down!");
        }
    }

    void Renderer::Shutdown()
    {
        m_IsShutdown = true;

        if (m_MultiThreadingSupport)
        {
            // Blocks until render thread is completely idle
            delete m_RenderThread;
        }

        SyncWithGpu();

        for (int i = 0; i < kRenderGraphType_Count; ++i)
        {
            SAFE_DELETE(m_RenderGraphs[i]);
        }
        SAFE_DELETE(m_RenderGraphContext);
        SAFE_DELETE(m_RenderGraphSizeIDs);

        SAFE_DELETE(m_GpuTimer);

#if !defined(RB_CONFIG_DIST)
        m_FrameQuery.reset();
        m_ContextQueries.clear();
        m_PresentCopiesQuery.reset();
#endif
        m_FullFrameQuery.reset();

        m_BackBufferCopyVB.reset();

        // Delete default resources
        DeleteResourceDefaults();

        delete m_GraphicsInterface;

        delete m_ShaderSystem;

        delete m_RenderAllocator;
    }

    void Renderer::SubmitFrame(const Entity::Scene* const scene)
    {
        // Schedule a render job (overwrites the previous render job if not yet picked up)
        {
            uint32_t total_view_contexts;
            ViewContext* view_contexts = CreateViewContexts(scene, total_view_contexts);

            UpdateRenderGraphSizes(view_contexts, total_view_contexts);

            // Gather the entries from all render passes for every view context
            RenderPassEntry*** entries = (RenderPassEntry***) m_RenderAllocator->Allocate(sizeof(RenderPassEntry***) * total_view_contexts);
            for (int i = 0; i < total_view_contexts; ++i)
            {
                entries[i] = m_RenderGraphs[view_contexts[i].renderGraphType]->SubmitEntry(&view_contexts[i], scene, m_RenderAllocator);
            }

            RenderContext* context                  = new RenderContext(m_RenderAllocator);
            context->viewContexts                   = view_contexts;
            context->totalViewContexts              = total_view_contexts;
            context->renderGraphSizeIDs             = m_RenderGraphSizeIDs;
            context->backBufferAvailabilityGuards   = &m_BackBufferAvailabilityGuards;
            context->graphContext                   = m_RenderGraphContext;
            context->renderGraphs                   = m_RenderGraphs;
            context->renderPassEntries              = entries;
            context->graphicsInterface              = m_GraphicsInterface;
            context->renderFrameIndex               = &m_RenderFrameIndex;
            context->presentTimer                   = &m_PresentTimer;
            context->presentTimeInverval            = &m_PresentTimeInverval;
            context->presentTimerMutex              = &m_PresentTimerMutex;
            context->backBufferCopyVB               = m_BackBufferCopyVB.get();
            context->gpuTimer                       = m_GpuTimer;
            context->fullFrameQuery                 = m_FullFrameQuery;
#if !defined(RB_CONFIG_DIST)
            context->frameQuery                     = m_FrameQuery;
            context->contextQueries                 = m_ContextQueries;
            context->presentCopiesQuery             = m_PresentCopiesQuery;
#endif
            context->OnRenderFrameStart             = std::bind(&Renderer::OnFrameStart, this);
            context->OnRenderFrameEnd               = std::bind(&Renderer::OnFrameEnd, this);
            context->SyncWithGpu                    = std::bind(&Renderer::SyncWithGpu, this);
            context->ProcessEvents                  = std::bind(&Renderer::ProcessEvents, this);

            if (m_MultiThreadingSupport)
            {
                m_RenderThread->ScheduleJob(m_RenderJobType, context);
            }
            else
            {
                RenderJob(context);
                delete context;
            }
        }

        if (m_MultiThreadingSupport)
        {
            bool waiting_for_sync = m_ForceSync.GetValue() == kForceSyncState_RenderSyncing;

            // Sync with the render thread on a stall or when it has asked for a sync
            JobID stalling_job;
            if (m_RenderThread->IsStalling(m_RenderThreadTimeoutMs, stalling_job) || waiting_for_sync)
            {
                // Notify that we are going to do the force sync (if forced)
                m_ForceSync.SetValue(kForceSyncState_MainSyncingSafe);

                RB_LOG(LOGTAG_GRAPHICS, "Detected stall in render thread, syncing...");
                SyncRenderer(false);
            }
        }
    }

    ViewContext* Renderer::CreateViewContexts(const Entity::Scene* const scene, uint32_t& out_context_count)
    {
        auto camera_components = scene->GetComponentsWithTypeOf<Entity::Camera>(m_RenderAllocator);

        // Sort the camera's based on renderGraphType, which is going to be the render order
        // Maybe a way to do the sort when inserting the camera in the scene instead of every frame?
        std::sort(camera_components.begin(), camera_components.end(), [](const Entity::ObjectComponent* a, const Entity::ObjectComponent* b) -> bool
            {
                return ((const Entity::Camera*)a)->GetRenderGraphType() < ((const Entity::Camera*)b)->GetRenderGraphType();
            });

        out_context_count = camera_components.size();

        ViewContext* contexts = m_RenderAllocator->Allocate<ViewContext>(out_context_count);

        uint32_t context_index = 0;

        uint32_t original_context_count = out_context_count;
        for (int i = 0; i < original_context_count; ++i)
        {
            const Entity::Camera* camera = camera_components[i];
            const Entity::Transform* transform = camera->GetGameObject()->GetComponent<Entity::Transform>();

            if (transform == nullptr)
            {
                RB_LOG_WARN(LOGTAG_GRAPHICS, "Camera object does not have a transform");
                out_context_count--;
                continue;
            }

            if (!camera->IsEnabled())
            {
                // Still keep this ViewContext around, just not render it for now
                contexts[context_index].enabled = false;
                context_index++;
                continue;
            }

            contexts[context_index].enabled         = true;
            contexts[context_index].camera          = *camera;
            contexts[context_index].cameraTransform = *transform;

            contexts[context_index].viewport.left = 0; // TODO Add DRS support
            contexts[context_index].viewport.top = 0;

            const Shared<Texture2D>& render_texture = camera->GetRenderTexture();
            if (render_texture == nullptr)
            {
                Window* window = Application::GetInstance()->FindWindow(camera->GetTargetWindowHandle());
            
                if (window == nullptr)
                {
                    RB_LOG_WARN(LOGTAG_GRAPHICS, "Target window index of Camera is invalid, skipping...");
                    out_context_count--;
                    continue;
                }
            
                const Shared<Texture2D>& virtual_back_buffer = window->GetVirtualBackBuffer();
            
                if (virtual_back_buffer == nullptr)
                {
                    RB_LOG_WARN(LOGTAG_GRAPHICS, "Virutal back buffer of window invalid, skipping...");
                    out_context_count--;
                    continue;
                }
            
                // Set window virtual backbuffer as finalColorTarget
                contexts[context_index].isOffscreen           = false;
                contexts[context_index].windowIndex           = Application::GetInstance()->FindWindowIndex(camera->GetTargetWindowHandle());
                contexts[context_index].finalColorTarget      = virtual_back_buffer;
                contexts[context_index].viewport.width        = virtual_back_buffer->GetViewportWidth();
                contexts[context_index].viewport.height       = virtual_back_buffer->GetViewportHeight();
            }
            else
            {
                contexts[context_index].isOffscreen           = true;
                contexts[context_index].finalColorTarget      = render_texture;
                contexts[context_index].viewport.width        = render_texture->GetViewportWidth();
                contexts[context_index].viewport.height       = render_texture->GetViewportHeight();
            }
            
            contexts[context_index].viewFrustum = {};
            contexts[context_index].viewFrustum.SetTransform(transform->GetPosition(), transform->GetRotation());
            contexts[context_index].viewFrustum.SetPerspectiveProjectionVFov(camera->GetNearPlane(), camera->GetFarPlane(), camera->GetVerticalFovInRadians(), contexts[context_index].finalColorTarget->GetViewportAspectRatio(), true);
            //contexts[context_index].viewFrustum.SetOrthographicProjection(camera->GetNearPlane(), camera->GetFarPlane(), -1 * window->GetAspectRatio(), 1 * contexts[context_index].finalColorTarget->GetViewportAspectRatio(), 1, -1, true);

            contexts[context_index].clearColor = camera->GetClearColor();
            contexts[context_index].renderGraphType = camera->GetRenderGraphType();

            // Create ViewerLists for this ViewContext
            ViewerList** viewer_lists = m_RenderAllocator->Allocate<ViewerList*>(kViewerListPerspective_Count);
            uint8_t required_perspectives = m_RenderGraphs[contexts[context_index].renderGraphType]->GetUsedViewerPerspectivesFlag();

            for (uint8_t viewer_idx = 0; viewer_idx < kViewerListPerspective_Count; ++viewer_idx)
            {
                if ((required_perspectives & (1 << viewer_idx)) == 0)
                {
                    viewer_lists[viewer_idx] = nullptr;
                    continue;
                }

                viewer_lists[viewer_idx] = m_RenderAllocator->Allocate<ViewerList>(1, viewer_idx);
                viewer_lists[viewer_idx]->CullEntries(&contexts[context_index], scene, m_RenderAllocator);
            }
            contexts[context_index].viewerLists = viewer_lists;

            context_index++;
        }

        return contexts;
    }

    void Renderer::UpdateRenderGraphSizes(const ViewContext* view_contexts, uint32_t context_count)
    {
        if (m_CurrentValidRenderGraphSizes == context_count)
        {
            // Render graph context is up-to-date
            return;
        }

        // Make sure that the RenderThread is idle before altering the sizes
        SyncRenderer(false);

        m_RenderGraphContext->DeleteGraphResources();
        m_RenderGraphContext->DeleteSizes();

        SAFE_DELETE(m_RenderGraphSizeIDs);
        m_RenderGraphSizeIDs = ALLOC_HEAPC(uint32_t, context_count);

        for (uint32_t i = 0; i < context_count; ++i)
        {
            RenderGraphSize graph_size = {};
            graph_size.size = Math::Float2(view_contexts[i].viewport.width, view_contexts[i].viewport.height);

            m_RenderGraphSizeIDs[i] = m_RenderGraphContext->AddGraphSize(view_contexts[i].renderGraphType, graph_size);
        }

        // Make sure that the previous resources are done rendering and have been released before creating new ones
        SyncWithGpu();

        m_RenderGraphContext->CreateGraphResources();

        m_CurrentValidRenderGraphSizes = context_count;

#if !defined(RB_CONFIG_DIST)
        // One timestamp query for every ViewContext
        for (uint32_t i = 0; i < context_count; ++i)
        {
            char name[32];
            sprintf(name, "ViewContext %u", i);
            m_ContextQueries.emplace_back(TimestampQuery::Create(name));
        }
#endif
    }

    void Renderer::SyncRenderer(bool gpu_sync)
    {
        if (m_MultiThreadingSupport)
        {
            if (!m_RenderThread->IsCurrentThread())
            {
                uint32_t sync_value = m_ForceSync.GetValue();
                    
                if (sync_value < kForceSyncState_MainSyncing)
                {
                    // Just a regular sync
                    m_ForceSync.SetValue(kForceSyncState_MainSyncing);
                }

                // Make sure the render thread is not waiting as well
                if (sync_value != kForceSyncState_RenderSyncing)
                {
                    m_RenderThread->SyncAll();
                }
            }
            else if (gpu_sync)
            {
                // When GPU syncing we are likely going to change some render arguments,
                // so invalidate all the upcoming render tasks.
                m_RenderThread->CancelAll();
            }
        }

        if (gpu_sync)
        {
            SyncWithGpu();
        }

        if (!m_RenderThread->IsCurrentThread())
        {
            // Notify that we are done syncing
            m_ForceSync.SetValue(kForceSyncState_None);
        }
    }

    void Renderer::SetRenderGraphs(const UnorderedMap<RenderGraphType, RenderGraphBuilder>& graphs)
    {
        SyncRenderer(true);

        for (int i = 0; i < kRenderGraphType_Count; ++i)
        {
            SAFE_DELETE(m_RenderGraphs[i]);
        }

        m_RenderGraphContext->DeleteGraphResourceDescriptions();

        for (const auto& pair : graphs)
        {
            m_RenderGraphs[pair.first] = pair.second.Build(pair.first, m_RenderGraphContext);
        }

        // Makes sure to recreate the render resources with the new graphs before rendering the next frame
        m_CurrentValidRenderGraphSizes = 0;
    }

    uint64_t Renderer::GetRenderFrameIndex()
    {
        return m_RenderFrameIndex.GetValue();
    }

    float Renderer::GetLastRenderTime()
    {
        return m_RenderThread->GetLastJobTimeMs();
    }

    float Renderer::GetLastPresentInverval()
    {
        RB_MUTEX_AUTO_LOCK(m_PresentTimerMutex);
        return m_PresentTimeInverval;
    }

    bool Renderer::OnEvent(Event& event)
    {
        auto sync = [this]() -> bool
        {
            if (!m_MultiThreadingSupport)
            {
                return true;
            }

            if (m_ForceSync.GetValue() == kForceSyncState_MainSyncing)
            {
                // Main is waiting from an unknown location which could cause a deadlock if we would sync now.
                // We should do the sync & event the next time.
                return false;
            }

            if (m_ForceSync.GetValue() != kForceSyncState_MainSyncingSafe)
            {
                // Force the main thread to sync with the render thread (wait until the main thread has set the value to kForceSyncState_MainSyncingSafe)
                m_ForceSync.SetValue(kForceSyncState_RenderSyncing);
                m_ForceSync.WaitUntilConditionMet([](const uint32_t& new_value) -> bool
                    {
                        return new_value == kForceSyncState_MainSyncingSafe;
                    });
            }

            // Need to cancel all next jobs for the render thread as these will not be valid
            m_RenderThread->CancelAll();

            return true;
        };

        if (event.IsInCategory(kEventCat_Windowing) || event.IsInCategory(kEventCat_Application))
        {
            switch (event.GetEventType())
            {
            case EventType::WindowResize:
            case EventType::RenderOutputChanged:
            {
                bool success = sync();
                if (!success)
                {
                    return false;
                }

                // Recreate the render resources with the new sizes before rendering the next frame
                m_CurrentValidRenderGraphSizes = 0;
            }
            break;

            case EventType::WindowCloseRequest:
            {
                // Make sure that the next render jobs are canceled
                bool success = sync();
                if (!success)
                {
                    return false;
                }
            }
            break;

            case EventType::WindowCreated:
            case EventType::WindowClose:
            case EventType::WindowFocus:
            case EventType::WindowLostFocus:
            case EventType::WindowMoved:
            case EventType::WindowFullscreenToggle: // Also toggles a window resize event after this
            default:
                break;
            }

            if (event.IsInCategory(kEventCat_Windowing))
            {
                WindowEvent* window_event = static_cast<WindowEvent*>(&event);
                Window* window = Application::GetInstance()->FindWindow(window_event->GetWindowHandle());

                if (window)
                {
                    // Actually process the event
                    window->ProcessEvent(*window_event);
                }
            }
        }

        return true;
    }

    Renderer* Renderer::Create(RenderAPI api, bool enable_validation_layer, bool load_pix_lib)
    {
#if !defined(RB_CONFIG_DIST) && RB_PLATFORM_WINDOWS
        if (load_pix_lib)
        {
            // Load PIX library so you can attach at runtime
            PIXLoadLatestWinPixGpuCapturerLibrary();
        }
#endif

        s_Api = api;
        switch (s_Api)
        {
#if RB_GRAPHICS_API_D3D12
        case RenderAPI::D3D12:
            RB_LOG(LOGTAG_GRAPHICS, "Graphics API: D3D12");
            return new D3D12::RendererD3D12(enable_validation_layer);
#endif
#if RB_GRAPHICS_API_VULKAN
        case RenderAPI::Vulkan:
            RB_LOG(LOGTAG_GRAPHICS, "Graphics API: Vulkan");
            return new VK::RendererVK(enable_validation_layer);
#endif
        default:
            RB_LOG_CRITICAL(LOGTAG_GRAPHICS, "Did not choose a valid graphics API");
            break;
        }

        return nullptr;
    }

#if !defined(RB_CONFIG_DIST)
    #define RB_PROFILE_BEGIN(query) context->gpuTimer->OnBegin(query, 0);\
                                    context->graphicsInterface->BeginQuery((query).get());

    #define RB_PROFILE_END(query)   context->gpuTimer->OnEnd(query, 0);\
                                    context->graphicsInterface->EndQuery((query).get());
#else
    #define RB_PROFILE_BEGIN(query)
    #define RB_PROFILE_END(query)
#endif

    void RenderJob(JobData* data)
    {
        RenderContext* context = (RenderContext*)data;

        uint64_t frame_index = context->renderFrameIndex->GetValue();

        context->OnRenderFrameStart();

        context->gpuTimer->Update();

        context->gpuTimer->OnBegin(context->fullFrameQuery, 0);
        context->graphicsInterface->BeginQuery(context->fullFrameQuery.get());

        {
            RB_MARKER_GPU_SCOPED(context->graphicsInterface, "Frame");
            RB_PROFILE_BEGIN(context->frameQuery);

            for (int view_context_index = 0; view_context_index < context->totalViewContexts; ++view_context_index)
            {
                ViewContext& view_context = context->viewContexts[view_context_index];

                if (!view_context.enabled)
                {
                    continue;
                }

                RB_MARKER_GPU_SCOPED(context->graphicsInterface, "ViewContext");
                RB_PROFILE_BEGIN(context->contextQueries[view_context_index]);

                const Shared<Texture2D>& final_color_target = view_context.finalColorTarget;

                if (final_color_target == nullptr)
                {
                    RB_LOG_ERROR(LOGTAG_GRAPHICS, "Final color target of ViewContext %d is not valid anymore", view_context_index);
                    continue;
                }

                // Clear the final target
                context->graphicsInterface->Clear(final_color_target.get(), view_context.clearColor);

                // Render the different passes
                context->renderGraphs[view_context.renderGraphType]->RunGraph(&view_context, 
                                                                              context->renderPassEntries[view_context_index], 
                                                                              context->graphicsInterface, 
                                                                              context->graphContext,
                                                                              context->renderGraphSizeIDs[view_context_index],
                                                                              context->gpuTimer);

                RB_PROFILE_END(context->contextQueries[view_context_index]);
            }

            RB_PROFILE_END(context->frameQuery);
        }

        // Prepare draw(s) to backbuffer(s)
        context->graphicsInterface->InvalidateState(false);
        context->graphicsInterface->SetVertexShader(Shader::VS_Present);
        context->graphicsInterface->SetPixelShader(Shader::PS_Present);
        context->graphicsInterface->SetCullMode(CullMode::Back);
        context->graphicsInterface->SetDepthMode(DepthMode::PassAll, false, false);
        context->graphicsInterface->SetVertexBuffer(context->backBufferCopyVB);

        struct WindowPair
        {
            Window* window;
            uint32_t windowIndex;
        };

        uint32_t total_pairs = 0;
        WindowPair* window_pairs = (WindowPair*)ALLOC_STACK(sizeof(WindowPair) * context->totalViewContexts);

        // TODO Future optimize to batch the resource barriers that are done below

        RB_PROFILE_BEGIN(context->presentCopiesQuery);

        // Copy to real backbuffers and present
        for (int view_context_index = 0; view_context_index < context->totalViewContexts; ++view_context_index)
        {
            ViewContext& view_context = context->viewContexts[view_context_index];

            if (!view_context.enabled || view_context.isOffscreen)
            {
                continue;
            }

            uint32_t window_index = view_context.windowIndex;

            Graphics::Window* window = Application::GetInstance()->GetWindow(window_index);

            if (!window || !window->IsValid() || window->IsMinimized())
            {
                continue;
            }

            RB_MARKER_GPU_SCOPED(context->graphicsInterface, "Present");

            // Wait until the backbuffer resource is available
            if (window_index < context->backBufferAvailabilityGuards->size())
            {
                uint64_t back_buffer_index = window->GetCurrentBackBufferIndex();

                auto guards = (*context->backBufferAvailabilityGuards)[window_index].guards;

                if (guards[back_buffer_index])
                {
                    guards[back_buffer_index]->WaitUntilFinishedRendering();
                }
            }

            Texture2D* back_buffer = window->GetCurrentBackBuffer();

            if (back_buffer == nullptr)
            {
                continue;
            }

            RenderRect rect = window->GetVirtualWindowRect();

            Shader::PresentCB present_data = {};
            present_data.currSize           = Math::Float2(window->GetWidth(), window->GetHeight());
            present_data.texOffset          = Math::Float2(rect.left, rect.top);
            present_data.linearUpscale      = window->IsVirtualResolutionLinearUpscale();
            
            context->graphicsInterface->SetConstantShaderData(Shader::kPresentGlobals_PresentCB, &present_data, sizeof(Shader::PresentCB));
            
            context->graphicsInterface->SetShaderResourceInput(Shader::kPsPresent_Tex, view_context.finalColorTarget.get());
            context->graphicsInterface->PushRenderTarget(back_buffer, 0);
            
            if (window->IsSemiTransparent())
            {
                // Enable blending on a semi transparent window
                context->graphicsInterface->SetBlendMode(BlendMode::SrcAlphaLerp);
            
                // Clear the backbuffer as we don't want to see the data of a previous frame
                context->graphicsInterface->Clear(back_buffer, Math::Float4(0));
            }
            else
            {
                context->graphicsInterface->SetBlendMode(BlendMode::None);
            }
            
            // Backbuffer copy
            context->graphicsInterface->Draw();

            // Prepare for present
            context->graphicsInterface->TransitionResource(back_buffer, ResourceState::PRESENT);
            context->graphicsInterface->FlushResourceBarriers();

            window_pairs[total_pairs].window = window;
            window_pairs[total_pairs].windowIndex = window_index;
            total_pairs++;
        }

        RB_PROFILE_END(context->presentCopiesQuery);

        context->gpuTimer->OnEnd(context->fullFrameQuery, 0);
        context->graphicsInterface->EndQuery(context->fullFrameQuery.get());

        // Execute al the work to the GPU
        Shared<GpuGuard> guard = context->graphicsInterface->ExecuteOnGpu();

        // Present to each window
        for (int pair_index = 0; pair_index < total_pairs; ++pair_index)
        {
            while (window_pairs[pair_index].windowIndex >= context->backBufferAvailabilityGuards->size())
            {
                context->backBufferAvailabilityGuards->push_back(Renderer::BackBufferGuard());
            }

            uint32_t back_buffer_index = window_pairs[pair_index].window->GetCurrentBackBufferIndex();
            (*context->backBufferAvailabilityGuards)[window_pairs[pair_index].windowIndex].guards[back_buffer_index] = guard;

            window_pairs[pair_index].window->Present();
        }

        {
            RB_MUTEX_AUTO_LOCK(*context->presentTimerMutex);
            *context->presentTimeInverval = context->presentTimer->ElapsedMilliseconds();
            context->presentTimer->Reset();
        }

        context->OnRenderFrameEnd();

        // Process window events
        context->ProcessEvents();

        // Update the render frame index
        context->renderFrameIndex->SetValue(frame_index + 1);
    }
}