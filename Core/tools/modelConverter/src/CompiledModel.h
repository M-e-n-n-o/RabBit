#pragma once

#include <cstdint>

#include "Magic.h"
#include "LoadedTypes.h"

namespace RB::ModelConverter
{
    inline constexpr uint32_t kModelMagic           = Tools::CreateMagic('R', 'B', 'M', 'D');
    inline constexpr uint32_t kModelVersion         = 1;

    // A model only references other files. File names have no directory and are relative to the model file
    struct CompiledModelHeader
    {
        uint32_t    magic;
        uint32_t    version;
        char        name[kMaxNameLength + 1];
        char        meshFile[kMaxFileNameLength + 1];   // .rbms

        uint32_t    materialCount;
        uint32_t    submeshCount;                   // Matches the submesh count of the mesh file

        uint64_t    materialsOffset;                // CompiledModelMaterial[materialCount]
        uint64_t    submeshMaterialsOffset;         // uint32_t[submeshCount], index into the materials or LoadedModel::kNoMaterial
        uint64_t    fileSize;
    };
    static_assert(sizeof(CompiledModelHeader) == 200);

    struct CompiledModelMaterial
    {
        char        file[kMaxFileNameLength + 1];       // .rbmt
    };
    static_assert(sizeof(CompiledModelMaterial) == 128);
}
