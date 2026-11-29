#pragma once

#include <cstdint>

#include "Magic.h"
#include "LoadedTypes.h"

namespace RB::ModelConverter
{
    inline constexpr uint32_t kMaterialMagic    = Tools::CreateMagic('R', 'B', 'M', 'T');
    inline constexpr uint32_t kMaterialVersion  = 1;

    struct CompiledMaterial
    {
        uint32_t                    magic;
        uint32_t                    version;
        char                        name[kMaxNameLength + 1];
        LoadedMaterial::BlendMode   blendMode;
        uint8_t                     alphaCutoutThreshold;
        uint8_t                     pad0[2];
        float                       diffuseColor[3];
        float                       transparencyFactor;
        float                       metallicness;
        float                       roughness;
        float                       clearcoat;

        // Texture file names (no directory), null terminated. Empty if the material has no such texture
        char                        diffuseTexture[kMaxFileNameLength + 1];
        char                        normalTexture[kMaxFileNameLength + 1];
    };
    static_assert(sizeof(CompiledMaterial) == 328);
}
