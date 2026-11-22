#pragma once

#include <vector>

#include "LoadedTypes.h"

// What every importer fills in. Nothing in here may depend on a specific file format library (ufbx etc.)
namespace RB::ModelConverter
{
    struct ImportedScene
    {
        LoadedMesh                  mesh;
        std::vector<LoadedMaterial> materials;  // Empty if the source format has no materials
        LoadedModel                 model;      // Only submeshMaterials is filled in, it indexes into materials
    };
}
