#include <algorithm>
#include <cctype>
#include <string>

#include "Importer.h"
#include "FbxImporter.h"
#include "Utils.h"

namespace RB::ModelConverter
{
    std::unique_ptr<Importer> CreateImporter(SourceFormat format)
    {
        switch (format)
        {
        case SourceFormat::Fbx: return std::make_unique<FbxImporter>();
        }

        return nullptr;
    }

    bool GetSourceFormat(std::string_view extension, SourceFormat& out_format)
    {
        std::string ext(extension);
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });

        if (ext == ".fbx")
        {
            out_format = SourceFormat::Fbx;
            return true;
        }

        return false;
    }

    bool ImportModel(std::span<const uint8_t> data, SourceFormat format, const ImportOptions& options,
        LoadedMesh& out_mesh, std::vector<LoadedMaterial>& out_materials, LoadedModel& out_model, std::string* error)
    {
        std::unique_ptr<Importer> importer = CreateImporter(format);
        if (importer == nullptr)
            return SetError(error, "Unsupported source format");

        ImportedScene scene;
        if (!importer->Import(data, options, scene, error))
            return false;

        out_mesh      = std::move(scene.mesh);
        out_materials = std::move(scene.materials);
        out_model     = std::move(scene.model);
        return true;
    }
}
