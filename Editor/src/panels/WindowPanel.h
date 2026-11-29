#pragma once

namespace Editor
{
    class WindowPanel
    {
    public:
        WindowPanel(int window_flags)
            : m_WindowFlags(window_flags)
            , m_BaseWindowFlags(window_flags)
        {
        }

        virtual ~WindowPanel() = default;

        virtual void OnCreate() = 0;
        virtual void OnDestroy() = 0;

        virtual void OnUpdate() = 0;

        int  GetWindowFlags() const         { return m_WindowFlags; }
        void SetWindowFlags(int flags)      { m_WindowFlags = flags; }

        // The flags the panel was created with, the owning window can add extra flags on top of these
        int  GetBaseWindowFlags() const     { return m_BaseWindowFlags; }

    protected:
        // Use these flags when opening an ImGui window
        int m_WindowFlags = 0;

    private:
        int m_BaseWindowFlags = 0;
    };
}
