#pragma once

#include "WindowPanel.h"
#include <RabBit.h>

namespace Editor
{
    // Lists every animation of a model and plays the selected one on its animator
    class AnimSelectPanel : public WindowPanel
    {
    public:
        // nodes are the objects the animator drives, their current transforms are used as the rest pose for Stop
        AnimSelectPanel(int window_flags, RB::Entity::Animator* animator, const RB::List<RB::Entity::Animation*>& animations, const RB::List<RB::Entity::GameObject*>& nodes);

        void OnCreate() override;
        void OnDestroy() override;
        void OnUpdate() override;

    private:
        void Play(int index);
        void Stop();

        struct RestTransform
        {
            RB::Entity::Transform*  transform;
            RB::Math::Float3        position;
            RB::Math::Quaternion    rotation;
            RB::Math::Float3        scale;
        };

        RB::Entity::Animator*               m_Animator;
        RB::List<RB::Entity::Animation*>    m_Animations;
        RB::List<RestTransform>             m_RestPose;

        int                                 m_Selected;
        bool                                m_Looping;
        bool                                m_RootMotion;
    };
}
