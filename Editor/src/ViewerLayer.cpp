#include "ViewerLayer.h"

#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_dx12.h"

#include <RabBit.h>
#include <rabbit/graphics/ResourceDefaults.h>

#include <filesystem>

using namespace RB;
using namespace RB::Events;
using namespace RB::Entity;
using namespace RB::Math;
using namespace RB::Graphics;

namespace Editor
{
    ViewerLayer::ViewerLayer(const char* file_name, ViewerMode mode)
        : ApplicationLayer("ViewerLayer")
        , m_FileName(file_name)
        , m_Mode(mode)
        , m_Camera(nullptr)
    {
        InitializeImGui(false);

        m_Window = new Editor::EngineEditorWindow("RabBit Editor");
        Application::GetInstance()->AddWindow(m_Window);

        m_ImGuiRenderContext = CreateImGuiContext();
        InitializeImGuiContextRenderBackend(m_ImGuiRenderContext, m_Window->GetBackBufferFormat());

        // With a single panel the window locks it in place, so the viewport can't be collapsed or moved away
        m_Viewport = m_Window->AddPanel<ViewportPanel>(ImGuiWindowFlags_NoCollapse);

        // Make sure the asset loader uses the relative path
        std::filesystem::path file_path(m_FileName);
        std::string path = file_path.parent_path().string() + "/";
        AssetLoader::Init(path.c_str());

        if (m_Mode == ViewerMode::Material)
        {
            m_PreviewMaterial = new Material();

            LoadedMaterial loaded_material;
            if (AssetLoader::LoadMaterial(file_path.filename().string().c_str(), &loaded_material))
            {
                m_Window->AddPanel<MaterialPropertyPanel>(ImGuiWindowFlags_None, std::string(m_FileName), loaded_material, m_PreviewMaterial);

                // Viewport on the left, properties on the right
                m_Window->SetCustomDockLayout([](ImGuiID dock_space_id)
                    {
                        ImGuiID viewport_id = dock_space_id;
                        ImGuiID properties_id = ImGui::DockBuilderSplitNode(viewport_id, ImGuiDir_Right, 0.3f, nullptr, &viewport_id);

                        ImGui::DockBuilderDockWindow("Viewport", viewport_id);
                        ImGui::DockBuilderDockWindow("Material Properties", properties_id);
                    });
            }
            else
            {
                // Don't offer editing, saving would overwrite the file with default values
                RB_LOG_ERROR(LOGTAG_MAIN, "Could not load material \"%s\", showing the default material instead", m_FileName);
            }
        }
    }

    void ViewerLayer::OnAttach()
    {
        Scene* scene = Application::GetInstance()->GetScene();

        auto* context_obj = scene->CreateGameObject();
        context_obj->AddComponent<ImGuiManager>(m_ImGuiRenderContext);

        // This camera renders the viewport
        auto* game_cam_obj = scene->CreateGameObject();
        m_CamTransform = game_cam_obj->AddComponent<Transform>();
        m_Camera = game_cam_obj->AddComponent<Camera>(0.1f, 10000.0f, 70.0f, m_Viewport->GetSceneTexture(), kRenderGraphType_Normal);
        m_Camera->SetClearColor({ 0.3f, 0.3f, 0.3f, 1.0f });

        if (m_Mode == ViewerMode::Material)
            SetupMaterial(scene);
        else
            SetupModel(scene);

        m_OrbitYaw   = 0.0f;
        m_OrbitPitch = 0.0f;
        m_CamTransform->SetPositionZ(-m_OrbitDistance);

        auto* sun = scene->CreateGameObject("Sun");
        sun->AddComponent<DirectionalLight>(Math::Float3(-0.3f, -0.98f, 0.3f), Math::Float3(0.99f, 0.97f, 0.76f));

        // This ImGui camera would be better in its own scene actually, this way no ViewerList is created for it and entries submitted.
        // Implement this together with the SceneManager!!!!

        // This camera just renders the ImGui stuff on the OS window
        auto* imgui_cam = scene->CreateGameObject();
        imgui_cam->AddComponent<Transform>();
        imgui_cam->AddComponent<Camera>(0.1f, 1000.0f, 70.0f, m_Window->GetNativeWindowHandle(), kRenderGraphType_Post);
    }

    void ViewerLayer::SetupModel(Scene* scene)
    {
        std::filesystem::path file_path(m_FileName);
        m_Model = SceneUtils::SpawnModel(scene, file_path.filename().string().c_str());

        Math::Float3 model_bounds(0);
        for (const auto& submesh : m_Model.meshes)
        {
            const auto& aabb = submesh->GetAABB();
            model_bounds.x = Math::Max(model_bounds.x, aabb.max.x);
            model_bounds.y = Math::Max(model_bounds.y, aabb.max.y);
            model_bounds.z = Math::Max(model_bounds.z, aabb.max.z);
        }
        m_OrbitDistance = Math::Max(model_bounds.x, Math::Max(model_bounds.y, model_bounds.z)) * 4.0f;

        if (m_Model.animator)
        {
            m_Window->AddPanel<AnimSelectPanel>(ImGuiWindowFlags_None, m_Model.animator, m_Model.animations, m_Model.nodeObjects);

            // Viewport on the left, animation list on the right
            m_Window->SetCustomDockLayout([](ImGuiID dock_space_id)
                {
                    ImGuiID viewport_id = dock_space_id;
                    ImGuiID animations_id = ImGui::DockBuilderSplitNode(viewport_id, ImGuiDir_Right, 0.25f, nullptr, &viewport_id);

                    ImGui::DockBuilderDockWindow("Viewport", viewport_id);
                    ImGui::DockBuilderDockWindow("Animations", animations_id);
                });
        }
    }

    void ViewerLayer::SetupMaterial(Scene* scene)
    {
        m_PreviewMesh = new Mesh(g_SphereVertexBuffer, g_SphereIndexBuffer);

        auto* sphere = scene->CreateGameObject("Material preview");
        sphere->AddComponent<Transform>();
        sphere->AddComponent<MeshRenderable>(m_PreviewMesh, m_PreviewMaterial);

        // The default primitives fit in a 1x1x1 box, so max extent of 0.5
        m_OrbitDistance = 0.5f * 4.0f;
    }

    void ViewerLayer::OnUpdate(float delta)
    {
        if (m_Camera == nullptr)
        {
            return;
        }

        m_Camera->SetRenderTexture(m_Viewport->GetSceneTexture());

        // Rotating
        if (Input::IsMouseKeyDown(MouseCode::ButtonRight))
        {
            Math::Float2 mouse_delta = Input::GetMousePosDelta();

            const float rotate_speed = 0.005f;
            m_OrbitYaw -= mouse_delta.x * rotate_speed;
            m_OrbitPitch += mouse_delta.y * rotate_speed;

            // Clamp pitch to avoid flipping over the poles
            const float pitch_limit = Math::DegreesToRadians(89.0f);
            m_OrbitPitch = Math::Clamp(m_OrbitPitch, -pitch_limit, pitch_limit);
        }

        // Zooming
        float scroll_delta = Input::GetMouseScrollDelta();
        const float zoom_speed = m_OrbitDistance * 0.1f;
        m_OrbitDistance -= scroll_delta * zoom_speed;
        m_OrbitDistance = Math::Clamp(m_OrbitDistance, m_MinOrbitDistance, m_MaxOrbitDistance);

        float cos_pitch = Math::Cos(m_OrbitPitch);
        Math::Float3 offset;
        offset.x = m_OrbitDistance * cos_pitch * Math::Sin(m_OrbitYaw);
        offset.y = m_OrbitDistance * Math::Sin(m_OrbitPitch);
        offset.z = -m_OrbitDistance * cos_pitch * Math::Cos(m_OrbitYaw);

        m_CamTransform->SetPosition(offset);

        Math::Float3 forward = m_CamTransform->GetPosition() * -1;
        forward.Normalize();

        m_CamTransform->SetRotation(Math::Quaternion::LookRotation(forward, Math::Float3(0.0f, 1.0f, 0.0f)));
    }

    bool ViewerLayer::OnEvent(Event& event)
    {
        return false;
    }

    void ViewerLayer::OnDetach()
    {
        for (Mesh* mesh : m_Model.meshes)
            delete mesh;
        for (Animation* anim : m_Model.animations)
            delete anim;

        delete m_PreviewMesh;
        delete m_PreviewMaterial;

        DestroyImGuiContext(m_ImGuiRenderContext);
    }
}
