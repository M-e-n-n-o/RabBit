#include "MaterialPropertyPanel.h"
#include "imgui.h"

#include <ModelConverter.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

using namespace RB;
using namespace RB::Entity;

namespace Editor
{
    MaterialPropertyPanel::MaterialPropertyPanel(int window_flags, const std::string& file_path, const LoadedMaterial& loaded_material, Material* material)
        : WindowPanel(window_flags)
        , m_FilePath(file_path)
        , m_LoadedMaterial(loaded_material)
        , m_SavedMaterial(loaded_material)
        , m_Material(material)
        , m_Dirty(false)
    {
        SyncTextureInputs();

        ApplyAll();
        ApplyTextures();
    }

    void MaterialPropertyPanel::OnCreate()
    {
    }

    void MaterialPropertyPanel::OnDestroy()
    {
    }

    void MaterialPropertyPanel::OnUpdate()
    {
        ImGui::Begin("Material Properties", nullptr, (ImGuiWindowFlags)m_WindowFlags);

        ImGui::Text("%s%s", m_LoadedMaterial.name.c_str(), m_Dirty ? " *" : "");
        ImGui::Separator();

        bool changed = false;

        // Blend mode
        const char* blend_modes[] = { "Opaque", "Cutout", "Blended" };
        int blend_mode = (int)m_LoadedMaterial.blendMode;
        if (ImGui::Combo("Blend mode", &blend_mode, blend_modes, IM_ARRAYSIZE(blend_modes)))
        {
            m_LoadedMaterial.blendMode = (LoadedMaterial::BlendMode)blend_mode;
            changed = true;
        }

        changed |= ImGui::ColorEdit3("Diffuse color", &m_LoadedMaterial.diffuseColor.x);

        // Stored as 0-UINT8_MAX in the file
        float cutout = (float)m_LoadedMaterial.cutoutThreshold / UINT8_MAX;
        if (ImGui::SliderFloat("Cutout threshold", &cutout, 0.0f, 1.0f))
        {
            m_LoadedMaterial.cutoutThreshold = (uint8_t)(Math::Clamp(cutout, 0.0f, 1.0f) * UINT8_MAX + 0.5f);
            changed = true;
        }

        changed |= ImGui::SliderFloat("Transparency", &m_LoadedMaterial.transparencyFactor, 0.0f, 1.0f);
        changed |= ImGui::SliderFloat("Metallicness", &m_LoadedMaterial.metallicness, 0.0f, 1.0f);
        changed |= ImGui::SliderFloat("Roughness", &m_LoadedMaterial.roughness, 0.0f, 1.0f);
        changed |= ImGui::SliderFloat("Clearcoat", &m_LoadedMaterial.clearcoat, 0.0f, 1.0f);

        if (changed)
        {
            ApplyAll();
            m_Dirty = true;
        }

        // Textures are only reloaded once editing a name is done (enter or clicking away)
        ImGui::Separator();
        bool texture_changed = false;

        ImGui::InputText("Diffuse texture", m_DiffuseTextureInput, c_TextureNameLength);
        if (ImGui::IsItemDeactivatedAfterEdit() && m_LoadedMaterial.diffuseTexture != m_DiffuseTextureInput)
        {
            m_LoadedMaterial.diffuseTexture = m_DiffuseTextureInput;
            texture_changed = true;
        }

        ImGui::InputText("Normal texture", m_NormalTextureInput, c_TextureNameLength);
        if (ImGui::IsItemDeactivatedAfterEdit() && m_LoadedMaterial.normalTexture != m_NormalTextureInput)
        {
            m_LoadedMaterial.normalTexture = m_NormalTextureInput;
            texture_changed = true;
        }

        if (texture_changed)
        {
            ApplyTextures();
            m_Dirty = true;
        }

        ImGui::Separator();
        if (ImGui::Button("Save"))
        {
            Save();
        }

        ImGui::SameLine();
        ImGui::BeginDisabled(!m_Dirty);
        if (ImGui::Button("Revert"))
        {
            Revert();
        }
        ImGui::EndDisabled();

        if (!m_SaveError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", m_SaveError.c_str());
        }

        ImGui::End();
    }

    bool MaterialPropertyPanel::IsConvertedTexture(const std::string& file_name)
    {
        const std::string extension = ".rbtx";
        if (file_name.size() < extension.size())
            return false;

        return std::equal(extension.begin(), extension.end(), file_name.end() - extension.size(),
            [](char a, char b) { return a == std::tolower((unsigned char)b); });
    }

    void MaterialPropertyPanel::ApplyAll()
    {
        switch (m_LoadedMaterial.blendMode)
        {
        case LoadedMaterial::BlendMode::Blended: m_Material->SetCompositionMode(CompositionMode::Blended); break;
        case LoadedMaterial::BlendMode::Cutout:  m_Material->SetCompositionMode(CompositionMode::Cutout); break;
        case LoadedMaterial::BlendMode::Opaque:
        default:                                 m_Material->SetCompositionMode(CompositionMode::Opaque); break;
        }

        m_Material->SetDiffuseColor(m_LoadedMaterial.diffuseColor);
        m_Material->SetCutoutThreshold((float)m_LoadedMaterial.cutoutThreshold / UINT8_MAX);
        m_Material->SetTransparencyFactor(m_LoadedMaterial.transparencyFactor);
        m_Material->SetMetallicness(m_LoadedMaterial.metallicness);
        m_Material->SetRoughness(m_LoadedMaterial.roughness);
        m_Material->SetClearCoat(m_LoadedMaterial.clearcoat);
    }

    void MaterialPropertyPanel::ApplyTextures()
    {
        // Empty names fall back to the default textures inside the material
        const std::string& diffuse = m_LoadedMaterial.diffuseTexture;
        const std::string& normal  = m_LoadedMaterial.normalTexture;

        m_Material->LoadAlbedoTexture(diffuse.c_str(), IsConvertedTexture(diffuse));
        m_Material->LoadNormalTexture(normal.c_str(), IsConvertedTexture(normal));
    }

    void MaterialPropertyPanel::Save()
    {
        std::vector<uint8_t> data;
        std::string error;

        if (!ModelConverter::WriteMaterial(m_LoadedMaterial, data, &error))
        {
            m_SaveError = "Save failed: " + error;
            RB_LOG_ERROR(LOGTAG_MAIN, "Failed to write material \"%s\": %s", m_FilePath.c_str(), error.c_str());
            return;
        }

        std::ofstream file(m_FilePath, std::ios::binary | std::ios::trunc);
        if (!file || !file.write((const char*)data.data(), data.size()))
        {
            m_SaveError = "Save failed: could not write the file";
            RB_LOG_ERROR(LOGTAG_MAIN, "Could not write material file \"%s\"", m_FilePath.c_str());
            return;
        }

        m_SavedMaterial = m_LoadedMaterial;
        m_Dirty         = false;
        m_SaveError.clear();
    }

    void MaterialPropertyPanel::Revert()
    {
        const bool textures_changed = m_LoadedMaterial.diffuseTexture != m_SavedMaterial.diffuseTexture ||
                                      m_LoadedMaterial.normalTexture  != m_SavedMaterial.normalTexture;

        m_LoadedMaterial = m_SavedMaterial;
        SyncTextureInputs();

        ApplyAll();
        if (textures_changed)
            ApplyTextures();

        m_Dirty = false;
        m_SaveError.clear();
    }

    void MaterialPropertyPanel::SyncTextureInputs()
    {
        strncpy_s(m_DiffuseTextureInput, m_LoadedMaterial.diffuseTexture.c_str(), _TRUNCATE);
        strncpy_s(m_NormalTextureInput, m_LoadedMaterial.normalTexture.c_str(), _TRUNCATE);
    }
}
