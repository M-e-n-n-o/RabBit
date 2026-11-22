#include "RabBitCommon.h"
#include "AssetLoader.h"
#include "utils/File.h"

#include <filesystem>

#include <CompiledTexture.h>
#include <ModelConverter.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <ft2build.h>
#include FT_FREETYPE_H

using namespace RB::Graphics;

namespace RB
{
    LoadedTexture::LoadedTexture()
        : data(nullptr)
        , dataSize(0)
        , width(0)
        , height(0)
    {}

    LoadedTexture::~LoadedTexture()
    {
        if (loadedUsingStb)
        {
            stbi_image_free(data);
        }
        else
        {
            SAFE_FREE(data);
        }
    }

    LoadedFont::LoadedFont()
        : fontFace(nullptr)
        , fontLibrary(nullptr)
    {}

    LoadedFont::~LoadedFont()
    {
        if (fontFace)
            FT_Done_Face((FT_Face)fontFace);
        if (fontLibrary)
            FT_Done_FreeType((FT_Library)fontLibrary);
    }

    namespace AssetLoader
    {
        static std::string g_AssetPath = "";

        void Init(const char* asset_path)
        {
            g_AssetPath = asset_path;
        }

        static FileData ReadAssetFile(const char* path, const char* type)
        {
            const std::string final_path = g_AssetPath + path;

            RB_LOG(LOGTAG_MAIN, "Loading %s file: %s", type, final_path.c_str());

            auto file_handle = FileLoader::OpenFile(final_path.c_str(), OpenFileMode::kFileMode_Read | OpenFileMode::kFileMode_Binary);
            if (!file_handle->IsValid())
                RB_LOG_ERROR(LOGTAG_MAIN, "Failed to load %s file \"%s\" from disk", type, final_path.c_str());

            return file_handle->ReadFull();
        }

        // ---------------------------------------------------------------------------
        //                                  Images
        // ---------------------------------------------------------------------------

        bool LoadTexture(const char* path, LoadedTexture* out_image)
        {
            FileData data = ReadAssetFile(path, "texture");
            if (data.data == nullptr)
                return false;

            if (data.size < sizeof(TextureConverter::CompiledTextureHeader))
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Texture file is not a valid converted texture (too small)");
                return false;
            }

            TextureConverter::CompiledTextureHeader* header = (TextureConverter::CompiledTextureHeader*)data.data;
            if (header->magic != TextureConverter::ValidMagic)
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Texture file is not a valid converted texture, incorrect magic: %d", header->magic);
                return false;
            }

            if (header->version != TextureConverter::kCurrentVersion)
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Texture file has version %d but version %d is expected, convert it again", header->version, TextureConverter::kCurrentVersion);
                return false;
            }

            out_image->width            = header->width;
            out_image->height           = header->height;
            out_image->dataSize         = header->dataSize;
            out_image->mipCount         = header->mipCount;
            out_image->loadedUsingStb   = false;
            switch (header->format)
            {
            case TextureConverter::kFormat_R8:          out_image->format = RenderResourceFormat::R8_UNORM; break;
            case TextureConverter::kFormat_RGBA8:       out_image->format = RenderResourceFormat::RGBA8_UNORM; break;
            case TextureConverter::kFormat_RGBA8_SRGB:  out_image->format = RenderResourceFormat::RGBA8_SRGB; break;
            case TextureConverter::kFormat_BC1:         out_image->format = RenderResourceFormat::BC1_UNORM; break;
            case TextureConverter::kFormat_BC1_SRGB:    out_image->format = RenderResourceFormat::BC1_SRGB; break;
            case TextureConverter::kFormat_BC3:         out_image->format = RenderResourceFormat::BC3_UNORM; break;
            case TextureConverter::kFormat_BC3_SRGB:    out_image->format = RenderResourceFormat::BC3_SRGB; break;
            case TextureConverter::kFormat_BC4:         out_image->format = RenderResourceFormat::BC4_UNORM; break;
            case TextureConverter::kFormat_BC5:         out_image->format = RenderResourceFormat::BC5_UNORM; break;
            default:
                RB_LOG_ERROR(LOGTAG_MAIN, "Did not recognize loaded texture format from file: %s", path);
                return false;
            }

            memcpy(out_image->name, header->name, _countof(out_image->name));

            out_image->data = ALLOC_HEAP(out_image->dataSize);
            memcpy(out_image->data, data.data + sizeof(TextureConverter::CompiledTextureHeader), out_image->dataSize);

            RB_LOG(LOGTAG_MAIN, "Loaded converted texture: %s", out_image->name);

            return true;
        }

        bool LoadRawTexture8Bit(const char* path, LoadedTexture* out_image, bool srgb)
        {
            FileData data = ReadAssetFile(path, "texture (raw)");
            if (data.data == nullptr)
                return false;

            int32_t actual_channels;
            bool success = stbi_info_from_memory((stbi_uc*)data.data, data.size, &out_image->width, &out_image->height, &actual_channels);

            if (!success)
            {
                const char* error_msg = stbi_failure_reason();
                RB_LOG_ERROR(LOGTAG_MAIN, "Failed to load info of texture \"%s\" with STB, error message: %s", path, error_msg);
            }

            if (actual_channels == 3)
                actual_channels = 4; // We don't support 3 channel textures

            // Note that this loads a 8 bit per channel image (use stbi_load_16_from_memory or stbi_loadf_from_memory for 16 or 32 bit)
            int32_t original_channels;
            out_image->data = stbi_load_from_memory((stbi_uc*)data.data, data.size, &out_image->width, &out_image->height, &original_channels, actual_channels);
            out_image->loadedUsingStb = true;

            if (out_image->data == NULL)
            {
                const char* error_msg = stbi_failure_reason();
                RB_LOG_ERROR(LOGTAG_MAIN, "Failed to load texture \"%s\" with STB, error message: %s", path, error_msg);
                return false;
            }

            switch (actual_channels)
            {
            case 1:
                out_image->format = RenderResourceFormat::R8_UNORM; 
                if (srgb)
                    RB_LOG_WARN(LOGTAG_MAIN, "A single channel image cannot be in srgb space");
                break;
            case 4:
                out_image->format = srgb ? RenderResourceFormat::RGBA8_SRGB : RenderResourceFormat::RGBA8_UNORM;
                break;
            case 0:
            case 2:
            case 3:
            default:
                RB_LOG_ERROR(LOGTAG_MAIN, "This many channels for an 8 bit image is not supported");
                out_image->format = RenderResourceFormat::Unkown;
                break;
            }

            out_image->mipCount = 1;
            out_image->dataSize = GetElementSizeFromFormat(out_image->format) * out_image->width * out_image->height;

            std::filesystem::path file_path(path);
            std::string file_path_name = file_path.stem().string();
            memset(out_image->name, 0, _countof(out_image->name));
            memcpy(out_image->name, file_path_name.data(), std::min(_countof(out_image->name), file_path_name.size()));

            return true;
        }

        // ---------------------------------------------------------------------------
        //                                  Models
        // ---------------------------------------------------------------------------

        // The model converter's loaded structs are used directly by the engine (no conversion step), so they have to map 1:1 to the engine types
        RB_STATIC_ASSERT(std::is_same_v<RB::ModelConverter::Float2,     RB::Math::Float2>,     "Model converter lib is not compiled with the engine math types (RB_MODELCONVERTER_TYPES_HEADER)");
        RB_STATIC_ASSERT(std::is_same_v<RB::ModelConverter::Float3,     RB::Math::Float3>,     "Model converter lib is not compiled with the engine math types (RB_MODELCONVERTER_TYPES_HEADER)");
        RB_STATIC_ASSERT(std::is_same_v<RB::ModelConverter::Quaternion, RB::Math::Quaternion>, "Model converter lib is not compiled with the engine math types (RB_MODELCONVERTER_TYPES_HEADER)");
        RB_STATIC_ASSERT(std::is_same_v<RB::ModelConverter::Float4x4,   RB::Math::Float4x4>,   "Model converter lib is not compiled with the engine math types (RB_MODELCONVERTER_TYPES_HEADER)");

        RB_STATIC_ASSERT(sizeof(RB::LoadedMesh::Vertex)        == sizeof(float) * 5);
        RB_STATIC_ASSERT(offsetof(RB::LoadedMesh::Vertex, uv)  == sizeof(float) * 3);
        RB_STATIC_ASSERT(sizeof(RB::LoadedMesh::SkinVertex)    == sizeof(uint16_t) * 4 + sizeof(float) * 4);
        RB_STATIC_ASSERT(sizeof(RB::LoadedMesh::SkinBone)      == sizeof(uint32_t) + sizeof(float) * 16);

        static std::span<const uint8_t> AsSpan(const FileData& data)
        {
            return std::span<const uint8_t>((const uint8_t*)data.data, data.size);
        }

        bool LoadMesh(const char* path, LoadedMesh* out_mesh)
        {
            // TODO:
            // - Do model loading on a different thread? (+ use thread pool for each submodel)
            //      - You can then choose the behaviour when its not yet loaded. Need to block until loaded or just skip rendering until loaded?

            const FileData data = ReadAssetFile(path, "mesh");
            if (data.data == nullptr)
                return false;

            std::string error;
            if (!ModelConverter::ReadMesh(AsSpan(data), *out_mesh, &error))
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Mesh file \"%s\": %s", path, error.c_str());
                return false;
            }

            RB_LOG(LOGTAG_MAIN, "Loaded converted mesh: %s (%d submeshes, %d nodes, %d animations)", out_mesh->name.c_str(),
                (int)out_mesh->submeshes.size(), (int)out_mesh->nodes.size(), (int)out_mesh->animations.size());
            return true;
        }

        bool LoadMaterial(const char* path, LoadedMaterial* out_material)
        {
            const FileData data = ReadAssetFile(path, "material");
            if (data.data == nullptr)
                return false;

            std::string error;
            if (!ModelConverter::ReadMaterial(AsSpan(data), *out_material, &error))
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Material file \"%s\": %s", path, error.c_str());
                return false;
            }

            RB_LOG(LOGTAG_MAIN, "Loaded converted material: %s", out_material->name.c_str());
            return true;
        }

        bool LoadModel(const char* path, LoadedModel* out_model)
        {
            const FileData data = ReadAssetFile(path, "model");
            if (data.data == nullptr)
                return false;

            std::string error;
            if (!ModelConverter::ReadModel(AsSpan(data), *out_model, &error))
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Model file \"%s\": %s", path, error.c_str());
                return false;
            }

            // Referenced files are stored relative to the model file, resolve them so they can go straight to the other loaders
            const std::filesystem::path model_dir = std::filesystem::path(path).parent_path();
            out_model->meshFile = (model_dir / out_model->meshFile).generic_string();
            for (std::string& material_file : out_model->materialFiles)
                material_file = (model_dir / material_file).generic_string();

            RB_LOG(LOGTAG_MAIN, "Loaded converted model: %s (%d materials, %d submeshes)", out_model->name.c_str(),
                (int)out_model->materialFiles.size(), (int)out_model->submeshMaterials.size());
            return true;
        }

        // ---------------------------------------------------------------------------
        //                                  Fonts
        // ---------------------------------------------------------------------------

        bool LoadFont(const char* path, LoadedFont* out_font, uint32_t font_size)
        {
            FileData file_data = ReadAssetFile(path, "font");
            if (file_data.data == nullptr)
                return false;

            LoadedTexture* img = &out_font->fontAtlas;
            *img = {};
            img->loadedUsingStb = false;
            img->format         = RenderResourceFormat::R8_UNORM;

            FT_Library ft;
            if (FT_Init_FreeType(&ft))
            {
                RB_LOG_ERROR(LOGTAG_MAIN, " Could not init FreeType");
                return false;
            }
            out_font->fontLibrary = ft;

            FT_Face face;
            if (FT_New_Memory_Face(ft, file_data.data, file_data.size, 0, &face))
            {
                RB_LOG_ERROR(LOGTAG_MAIN, "Failed to load font");
                return false;
            }
            out_font->fontFace = face;

            FT_Set_Pixel_Sizes(face, 0, font_size);

            // Calculate the width and height of the font atlas
            for (uint8_t c = 0; c < 128; c++)
            {
                FT_Load_Char(face, c, FT_LOAD_RENDER);
                img->width += face->glyph->bitmap.width;
                img->height = Math::Max(img->height, (int32_t)face->glyph->bitmap.rows);
            }

            img->dataSize = sizeof(uint8_t) * img->width * img->height;
            img->data = (uint8_t*)ALLOC_HEAP(img->dataSize);
            memset(img->data, 0, img->dataSize);

            // Just load the first 128 ASCII characters
            uint32_t offset = 0;
            for (uint8_t c = 0; c < 128; c++)
            {
                if (FT_Load_Char(face, c, FT_LOAD_RENDER))
                {
                    RB_LOG_ERROR(LOGTAG_MAIN, "Failed to load glyph: %c", c);
                    continue;
                }
                
                FT_GlyphSlot g = face->glyph;

                int pitch = g->bitmap.pitch;
                const uint8_t* src_buffer = g->bitmap.buffer;
                
                if (pitch < 0)
                {
                    // rows are stored bottom-up, reverse this
                    src_buffer += g->bitmap.rows * pitch;
                    pitch = -pitch;
                }
                
                for (uint32_t row = 0; row < g->bitmap.rows; ++row)
                {
                    // Write to the destination from bottom to top
                    uint32_t flipped_row = g->bitmap.rows - 1 - row;
                    memcpy((uint8_t*)img->data + flipped_row * img->width + offset,
                           src_buffer + row * pitch,
                           g->bitmap.width);
                }
                
                LoadedFont::Character character = {};
                character.imageUV       = Math::Float4((float)offset / img->width, 0.0f, (float)(offset + g->bitmap.width) / img->width, (float)g->bitmap.rows / img->height);
                character.size          = Math::Float2(g->bitmap.width, g->bitmap.rows);
                character.bearing       = Math::Float2(g->bitmap_left, g->bitmap_top);
                character.advance       = g->advance.x >> 6; // Go from 26.6 fixed point to regular int
                
                out_font->characters.emplace(c, character);
                
                offset += g->bitmap.width;
            }

            return true;
        }
    }
}