#include "AnimSelectPanel.h"
#include "imgui.h"

using namespace RB;
using namespace RB::Entity;

namespace Editor
{
    AnimSelectPanel::AnimSelectPanel(int window_flags, Animator* animator, const List<Animation*>& animations, const List<GameObject*>& nodes)
        : WindowPanel(window_flags)
        , m_Animator(animator)
        , m_Animations(animations)
        , m_Selected(-1)
        , m_Looping(true)
        , m_RootMotion(false) // Keep the model in place so it stays in view of the orbit camera
    {
        // Capture the rest pose before any animation touches the nodes
        for (GameObject* node : nodes)
        {
            if (Transform* trans = node->GetComponent<Transform>())
                m_RestPose.push_back({ trans, trans->GetPosition(), trans->GetRotation(), trans->GetScale() });
        }

        m_Animator->SetLooping(m_Looping);
        m_Animator->SetApplyRootMotion(m_RootMotion);
    }

    void AnimSelectPanel::OnCreate()
    {
    }

    void AnimSelectPanel::OnDestroy()
    {
    }

    void AnimSelectPanel::OnUpdate()
    {
        ImGui::Begin("Animations", nullptr, (ImGuiWindowFlags)m_WindowFlags);

        if (ImGui::Checkbox("Loop", &m_Looping))
            m_Animator->SetLooping(m_Looping);

        ImGui::SameLine();
        if (ImGui::Checkbox("Root motion", &m_RootMotion))
            m_Animator->SetApplyRootMotion(m_RootMotion);

        ImGui::BeginDisabled(m_Selected < 0);
        ImGui::SameLine();
        if (ImGui::Button("Restart"))
            Play(m_Selected);

        // Back to the default pose
        ImGui::SameLine();
        if (ImGui::Button("Stop"))
            Stop();
        ImGui::EndDisabled();

        ImGui::Separator();

        if (ImGui::BeginChild("AnimationList"))
        {
            for (int i = 0; i < (int)m_Animations.size(); i++)
            {
                const Animation* anim = m_Animations[i];

                ImGui::PushID(i);
                if (ImGui::Selectable(anim->GetName(), m_Selected == i))
                    Play(i);

                ImGui::SameLine();
                ImGui::TextDisabled("%.2fs", anim->GetDuration());
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::End();
    }

    void AnimSelectPanel::Play(int index)
    {
        m_Selected = index;
        m_Animator->PlayAnimation(m_Animations[index]->GetName());
    }

    void AnimSelectPanel::Stop()
    {
        m_Selected = -1;
        m_Animator->Stop();

        for (const RestTransform& rest : m_RestPose)
        {
            rest.transform->SetPosition(rest.position);
            rest.transform->SetRotation(rest.rotation);
            rest.transform->SetScale(rest.scale);
        }
    }
}
