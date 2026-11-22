#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "LoadedTypes.h"

namespace RB::ModelConverter
{
    enum class SourceFormat : uint8_t
    {
        Fbx,
    };

    struct ImportOptions
    {
        bool    importAnimations    = true;
        double  animationSampleRate = 30.0;     // Hz
    };

    // Maps a file extension (e.g. ".fbx", case insensitive) to a source format
    bool GetSourceFormat(std::string_view extension, SourceFormat& out_format);

    // Converted formats (.rbms / .rbmt / .rbmd)
    bool ReadMesh(std::span<const uint8_t> data, LoadedMesh& out_mesh, std::string* error = nullptr);
    bool ReadMaterial(std::span<const uint8_t> data, LoadedMaterial& out_material, std::string* error = nullptr);
    bool ReadModel(std::span<const uint8_t> data, LoadedModel& out_model, std::string* error = nullptr);

    bool WriteMesh(const LoadedMesh& mesh, std::vector<uint8_t>& out_data, std::string* error = nullptr);
    bool WriteMaterial(const LoadedMaterial& material, std::vector<uint8_t>& out_data, std::string* error = nullptr);
    bool WriteModel(const LoadedModel& model, std::vector<uint8_t>& out_data, std::string* error = nullptr);

    // Raw source formats (e.g. .fbx). One source file produces a mesh, its materials and a model tying them together.
    // The names of the outputs and the file names in out_model are left empty since nothing exists on disk yet,
    // out_model.submeshMaterials indexes straight into out_materials. Texture names keep their source extension.
    bool ImportModel(std::span<const uint8_t> data, SourceFormat format, const ImportOptions& options,
        LoadedMesh& out_mesh, std::vector<LoadedMaterial>& out_materials, LoadedModel& out_model, std::string* error = nullptr);
}
