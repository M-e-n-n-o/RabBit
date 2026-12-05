// We need these defines to be able to access the platform files inside RabBit
#define RB_GRAPHICS_API_D3D12 1
#define RB_PLATFORM_WINDOWS 1

#define RB_DEFINE_ENTRY_POINT
#include <RabBit.h>

using namespace RB;
using namespace RB::Graphics;

#include "Utils.h"
#include "EditorLayer.h"
#include "ViewerLayer.h"
#include "engine/ImGuiRenderPass.h"

class EditorApp : public RB::Application
{
private:
    std::string m_DeferredLog;

public:
    EditorApp(RB::AppConfig& config, std::string file_name, Editor::ViewerMode viewer_mode)
        : Application(config)
        , m_EditorLayer(nullptr)
        , m_ViewerLayer(nullptr)
        , m_FileName(file_name)
        , m_ViewerMode(viewer_mode)
    {}

    void OnStart() override
    {
        if (m_FileName.empty())
            m_EditorLayer = PushLayer<Editor::EditorLayer>();
        else
            m_ViewerLayer = PushLayer<Editor::ViewerLayer>(m_FileName.c_str(), m_ViewerMode);
    }

    void OnStop() override
    {
    }

    void CustomLogging(int mode, const char* format, va_list args)
    {
        m_DeferredLog += Editor::FormatToString(format, args);

        bool success = false;

        if (m_EditorLayer)
            success = m_EditorLayer->CustomLogging(mode, m_DeferredLog.c_str());
        else if (m_ViewerLayer)
            success = true;

        if (success)
            m_DeferredLog.clear();
    }

private:
    Editor::EditorLayer*    m_EditorLayer;
    Editor::ViewerLayer*    m_ViewerLayer;
    std::string             m_FileName;
    Editor::ViewerMode      m_ViewerMode;
};

void CustomLogging(int mode, const char* format, va_list args)
{
    EditorApp* app = (EditorApp*)Application::GetInstance();

    app->CustomLogging(mode, format, args);
}

RB::Application* RB::CreateApplication(int argc, char** argv)
{
    AppConfig app_config = {};
    app_config.appName = "RabBit Editor";

    // Using a custom ImGUI window

    app_config.renderGraphs = {
            {
                kRenderGraphType_Normal,
                RenderGraphBuilder()
                // Passes
                .AddPass<SkinningPass>          (RenderPassType::Skinning,          RenderPassSettings{})
                .AddPass<GBufferPass>           (RenderPassType::GBuffer,           RenderPassSettings{})
                .AddPass<CascadedShadowPass>    (RenderPassType::CascadedShadow,    RenderPassSettings{})
                .AddPass<DeferredLightingPass>  (RenderPassType::DeferredLighting,  RenderPassSettings{})
                .AddPass<ForwardPass>           (RenderPassType::Forward,           ForwardSettings{true})
                .AddPass<ToneMappingPass>       (RenderPassType::ToneMapping,       ToneMappingSettings{})
                .AddPass<Overlay2DPass>         (RenderPassType::Overlay2D,         RenderPassSettings{})
                .AddPass<SmaaPass>              (RenderPassType::Smaa,              RenderPassSettings{})
                .AddPass<ScreenCapturePass>     (RenderPassType::ScreenCapture,     RenderPassSettings{})

                // Connections           (from)     ->      (to)
                .AddLink(RenderPassType::Skinning,          RenderPassType::GBuffer)
                .AddLink(RenderPassType::Skinning,          RenderPassType::CascadedShadow)

                .AddLink(RenderPassType::GBuffer,           RenderPassType::DeferredLighting,
                                            0u,                0u,
                                            1u,                1u)

                .AddLink(RenderPassType::GBuffer,           RenderPassType::Forward,
                                            2u,                1u)

                .AddLink(RenderPassType::CascadedShadow,    RenderPassType::DeferredLighting,
                                            0u,                2u)

                .AddLink(RenderPassType::CascadedShadow,    RenderPassType::Forward,
                                            0u,                2u)

                .AddLink(RenderPassType::DeferredLighting,  RenderPassType::Forward,
                                            0u,                0u)

                .AddLink(RenderPassType::Forward,           RenderPassType::ToneMapping,
                                            0u,                0u)

                .AddLink(RenderPassType::ToneMapping,       RenderPassType::Overlay2D,
                                            0u,                0u)

                .AddLink(RenderPassType::Overlay2D,         RenderPassType::Smaa,
                                            0u,                0u)

                .AddLink(RenderPassType::Smaa,              RenderPassType::ScreenCapture,
                                            0u,                0u)

                // Finalize
                .SetFinalPass(RenderPassType::ScreenCapture, 0)
            },
            {
                kRenderGraphType_Post,
                RenderGraphBuilder()
                .AddPass<Editor::ImGuiRenderPass>(RenderPassType::Custom0, RenderPassSettings{})
                .SetFinalPass(RenderPassType::Custom0, 0)
            },
        };

    // Opening a model or material file starts the viewer for it, otherwise the full editor
    std::string file_name = "";
    Editor::ViewerMode viewer_mode = Editor::ViewerMode::Model;
    if (argc >= 2)
    {
        if (std::strstr(argv[1], ".rbmd"))
        {
            file_name = argv[1];
            viewer_mode = Editor::ViewerMode::Model;
        }
        else if (std::strstr(argv[1], ".rbmt"))
        {
            file_name = argv[1];
            viewer_mode = Editor::ViewerMode::Material;
        }
    }

    RB::Application* app = new EditorApp(app_config, file_name, viewer_mode);

#ifdef RB_ENABLE_LOGS
    if (file_name.empty())
        RB::Utils::Debug::Logger::SetCustomOutput(CustomLogging);
#endif

    return app;
}