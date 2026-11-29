#pragma once

#include "WindowPanel.h"
#include <RabBit.h>

#include <string>

namespace Editor
{
    // Edits a material file: every change is pushed straight into the live material, saving overwrites the original file
    class MaterialPropertyPanel : public WindowPanel
    {
    public:
        // loaded_material is the source of truth that gets written to file_path on save. material is the one being rendered
        MaterialPropertyPanel(int window_flags, const std::string& file_path, const RB::LoadedMaterial& loaded_material, RB::Entity::Material* material);

        void OnCreate() override;
        void OnDestroy() override;
        void OnUpdate() override;

        // Texture names ending in .rbtx are converted textures, everything else is loaded raw
        static bool IsConvertedTexture(const std::string& file_name);

    private:
        void ApplyAll();
        void ApplyTextures();
        void Save();
        void Revert();
        void SyncTextureInputs();

        static constexpr size_t c_TextureNameLength = 128;

        std::string             m_FilePath;
        RB::LoadedMaterial      m_LoadedMaterial;
        RB::LoadedMaterial      m_SavedMaterial;    // What is currently on disk, used to revert
        RB::Entity::Material*   m_Material;

        char                    m_DiffuseTextureInput[c_TextureNameLength];
        char                    m_NormalTextureInput[c_TextureNameLength];

        bool                    m_Dirty;
        std::string             m_SaveError;
    };
}
