#pragma once

#include <cstdint>
#include <string>
#include <vector>

// By default the math types are plain packed structs. You can map them to other math types by defining
// RB_MODELCONVERTER_TYPES_HEADER as a header that declares RB::ModelConverter::Float2, Float3, Quaternion and Float4x4.
#ifdef RB_MODELCONVERTER_TYPES_HEADER
    #include RB_MODELCONVERTER_TYPES_HEADER
#else
namespace RB::ModelConverter
{
    struct Float2       { float x, y; };
    struct Float3       { float x, y, z; };
    struct Quaternion   { float x, y, z, w; };
    struct Float4x4     { float a[16]; };   // Row-major
}
#endif

namespace RB::ModelConverter
{
    static_assert(sizeof(Float2)     == sizeof(float) * 2,  "Float2 must match the file layout");
    static_assert(sizeof(Float3)     == sizeof(float) * 3,  "Float3 must match the file layout");
    static_assert(sizeof(Quaternion) == sizeof(float) * 4,  "Quaternion must match the file layout");
    static_assert(sizeof(Float4x4)   == sizeof(float) * 16, "Float4x4 must match the file layout");

    inline constexpr uint32_t kMaxBoneInfluences = 4;
    inline constexpr uint32_t kInvalidIndex      = 0xFFFFFFFFu;

    // Longest strings that fit in the files (excluding the null terminator)
    inline constexpr size_t kMaxNameLength       = 31;  // Mesh, node, animation, material and model names
    inline constexpr size_t kMaxFileNameLength   = 127; // Referenced file names (mesh, material and texture files)

    // .rbms: geometry, node hierarchy and animations
    struct LoadedMesh
    {
        struct Vertex
        {
            Float3  normal;
            Float2  uv;
        };

        struct SkinVertex
        {
            uint16_t    bones[kMaxBoneInfluences];      // Index into Submesh::skinBones
            float       weights[kMaxBoneInfluences];    // Normalized, strongest first. Unused slots are 0
        };

        struct SkinBone
        {
            uint32_t    nodeIndex = kInvalidIndex;
            Float4x4    geometryToBone;                 // "Inverse bind" matrix
        };

        struct Submesh
        {
            std::vector<Float3>     positions;          // In the local space of the node
            std::vector<Vertex>     vertices;           // Same count as positions
            std::vector<uint32_t>   indices;
            Float3                  minBounds = {};     // In the local space of the node
            Float3                  maxBounds = {};
            uint32_t                nodeIndex = kInvalidIndex;
            bool                    isSkinned = false;
            std::vector<SkinVertex> skinVertices;       // Skinned only, same count as positions
            std::vector<SkinBone>   skinBones;          // Skinned only
        };

        // Node hierarchy / skeleton
        struct Node
        {
            std::string     name;
            int32_t         parent = -1;    // -1 for root. Parents always come before their children
            Float3          translation;    // Bind pose local transform
            Quaternion      rotation;
            Float3          scale;
        };

        struct Float3Key { float time; Float3 value; };
        struct QuatKey   { float time; Quaternion value; }; // Consecutive keys are in the same hemisphere (dot >= 0)

        // Entire animation for the specified node
        struct AnimationChannel
        {
            uint32_t                nodeIndex = 0;
            std::vector<Float3Key>  translations;   // Empty = not animated, use the bind pose
            std::vector<QuatKey>    rotations;
            std::vector<Float3Key>  scales;
        };

        struct Animation
        {
            std::string                     name;
            float                           duration = 0.0f;    // Seconds
            std::vector<AnimationChannel>   channels;           // Only nodes that are actually animated get a channel
        };

        std::string             name;
        std::vector<Submesh>    submeshes;
        std::vector<Node>       nodes;
        std::vector<Animation>  animations;
    };

    // .rbmt: blend mode and texture references
    struct LoadedMaterial
    {
        enum class BlendMode : uint8_t
        {
            Opaque,
            Cutout,
            Blended
        };

        std::string     name;
        BlendMode       blendMode           = BlendMode::Opaque;
        uint8_t         cutoutThreshold     = UINT8_MAX / 2;        // Uses range 0-UINT8_MAX
        Float3          diffuseColor        = { 1, 1, 1 };
        float           transparencyFactor  = 1.0f;
        float           metallicness        = 0.0f;
        float           roughness           = 0.5f;
        float           clearcoat           = 0.0f;
        std::string     diffuseTexture;                            // Texture file names (no directory), empty if not set
        std::string     normalTexture;
    };

    // .rbmd: references a mesh file and material files, plus which material each submesh uses
    struct LoadedModel
    {
        static constexpr uint32_t kNoMaterial = 0xFFFFFFFFu;

        std::string                 name;
        std::string                 meshFile;           // File names as stored in the file (no directory, relative to the model file)
        std::vector<std::string>    materialFiles;
        std::vector<uint32_t>       submeshMaterials;   // One per mesh submesh, index into materialFiles or kNoMaterial
    };
}
