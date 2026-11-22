#pragma once

#include "RabBitCommon.h"
#include "graphics/RenderResource.h"

#include <LoadedTypes.h>

namespace RB
{
    // The model structs live in the model converter, which does all model data parsing
    using ModelConverter::LoadedMesh;
    using ModelConverter::LoadedMaterial;
    using ModelConverter::LoadedModel;

    struct LoadedTexture;
    struct LoadedFont;

    namespace AssetLoader
    {
        void Init(const char* asset_base_path);

        bool LoadTexture(const char* path, LoadedTexture* out_tex);       // .rbtx
        bool LoadRawTexture8Bit(const char* path, LoadedTexture* out_tex, bool srgb); // Should ideally not be used in a final build

        bool LoadMesh(const char* path, LoadedMesh* out_mesh);             // .rbms
        bool LoadMaterial(const char* path, LoadedMaterial* out_material); // .rbmt

        // .rbmd: only parses the model file itself, the referenced mesh and materials still need to be loaded by the caller.
        // meshFile and materialFiles are resolved relative to the model file, so they can be passed straight to the other loaders
        bool LoadModel(const char* path, LoadedModel* out_model);

        bool LoadFont(const char* path, LoadedFont* out_font, uint32_t font_size);
    }

    struct LoadedTexture
    {
        char                            name[30];
        void*                           data;
        uint32_t                        dataSize;
        Graphics::RenderResourceFormat  format;
        int32_t                         width;
        int32_t                         height;
        uint32_t                        mipCount;

        LoadedTexture();
        ~LoadedTexture();

    private:
        bool loadedUsingStb;

        friend bool AssetLoader::LoadTexture(const char*, LoadedTexture*);
        friend bool AssetLoader::LoadRawTexture8Bit(const char*, LoadedTexture*, bool);
        friend bool AssetLoader::LoadFont(const char*, LoadedFont*, uint32_t);
    };

    struct LoadedFont
    {
        struct Character
        {
            Math::Float4        imageUV;    // Texture UV coordinates for specific char in image
            Math::Float2        size;       // Size of glyph
            Math::Float2        bearing;    // Offset from baseline to left/top of glyph
            uint32_t            advance;    // Offset to advance to next glyph
        };

        Map<char, Character>    characters;
        LoadedTexture           fontAtlas;

        LoadedFont();
        ~LoadedFont();

    private:
        void* fontLibrary;
        void* fontFace;

        friend bool AssetLoader::LoadFont(const char*, LoadedFont*, uint32_t);
    };
}