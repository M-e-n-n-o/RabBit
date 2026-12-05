#include <cstring>
#include <type_traits>

#include "ModelConverter.h"
#include "CompiledMesh.h"
#include "CompiledMaterial.h"
#include "CompiledModel.h"
#include "Utils.h"

namespace RB::ModelConverter
{
    // Bulk arrays are copied straight between the loaded structs and the files, so the layouts have to match
    static_assert(sizeof(Float3)                 == sizeof(PackedFloat3));
    static_assert(sizeof(LoadedMesh::Vertex)     == sizeof(CompiledVertex));
    static_assert(sizeof(LoadedMesh::SkinVertex) == sizeof(CompiledSkinVertex));
    static_assert(std::is_trivially_copyable_v<Float3>);
    static_assert(std::is_trivially_copyable_v<LoadedMesh::Vertex>);
    static_assert(std::is_trivially_copyable_v<LoadedMesh::SkinVertex>);
    static_assert(std::is_trivially_copyable_v<Float4x4>);

    namespace
    {
        // Points out at an array inside the file, false if it does not fit
        template<typename T>
        bool GetFileArray(std::span<const uint8_t> data, uint64_t offset, uint32_t count, const T*& out)
        {
            out = nullptr;
            if (count == 0)
                return true;

            if (offset == 0 || offset > data.size())
                return false;

            if (count > (data.size() - offset) / sizeof(T))
                return false;

            out = (const T*)(data.data() + offset);
            return true;
        }

        // Copies count elements from the file into a vector with the same layout
        template<typename Dst, typename Src>
        void CopyArray(std::vector<Dst>& dst, const Src* src, uint32_t count)
        {
            static_assert(sizeof(Dst) == sizeof(Src));
            dst.resize(count);
            if (count > 0)
                std::memcpy(dst.data(), src, sizeof(Src) * count);
        }

        Float3 ToFloat3(const PackedFloat3& v) { return MakeFloat3(v.x, v.y, v.z); }
        Quaternion ToQuaternion(const PackedFloat4& q) { return MakeQuaternion(q.x, q.y, q.z, q.w); }
        PackedFloat3 ToPacked(const Float3& v) { return { v.x, v.y, v.z }; }
        PackedFloat4 ToPacked(const Quaternion& q) { return { q.x, q.y, q.z, q.w }; }

        // Validates the common header fields of the converted formats
        template<typename Header>
        bool ReadHeader(std::span<const uint8_t> data, uint32_t magic, uint32_t version, const char* what, Header& out, std::string* error)
        {
            if (data.size() < sizeof(Header))
                return SetError(error, std::string("Not a valid ") + what + " file (too small)");

            std::memcpy(&out, data.data(), sizeof(Header));

            if (out.magic != magic)
                return SetError(error, std::string("Not a valid ") + what + " file (incorrect magic)");

            if (out.version != version)
                return SetError(error, std::string(what) + " file has version " + std::to_string(out.version) + " but version " + std::to_string(version) + " is expected, convert it again");

            return true;
        }

        std::string TooLong(const char* what, const std::string& name)
        {
            return std::string(what) + " \"" + name + "\" is too long to store";
        }
    }

    // ---------------------------------------------------------------------------
    //                                  Mesh
    // ---------------------------------------------------------------------------

    bool ReadMesh(std::span<const uint8_t> data, LoadedMesh& out_mesh, std::string* error)
    {
        CompiledMeshHeader header;
        if (!ReadHeader(data, kMeshMagic, kMeshVersion, "Mesh", header, error))
            return false;

        if (header.fileSize != data.size())
            return SetError(error, "Mesh file is truncated or corrupt");

        const CompiledSubmesh*   submeshes  = nullptr;
        const CompiledNode*      nodes      = nullptr;
        const CompiledAnimation* animations = nullptr;

        if (!GetFileArray(data, header.submeshesOffset,  header.submeshCount,   submeshes)  ||
            !GetFileArray(data, header.nodesOffset,      header.nodeCount,      nodes)      ||
            !GetFileArray(data, header.animationsOffset, header.animationCount, animations))
        {
            return SetError(error, "Mesh file is corrupt (tables are out of bounds)");
        }

        out_mesh = LoadedMesh{};
        out_mesh.name = ReadName(header.name);

        // Nodes
        out_mesh.nodes.resize(header.nodeCount);
        for (uint32_t i = 0; i < header.nodeCount; i++)
        {
            const CompiledNode& src = nodes[i];
            LoadedMesh::Node& dst = out_mesh.nodes[i];

            if (src.parent >= (int32_t)i)
                return SetError(error, "Mesh file is corrupt (node " + std::to_string(i) + " has an invalid parent)");

            dst.name        = ReadName(src.name);
            dst.parent      = src.parent;
            dst.translation = ToFloat3(src.translation);
            dst.rotation    = ToQuaternion(src.rotation);
            dst.scale       = ToFloat3(src.scale);
        }

        // Submeshes
        out_mesh.submeshes.resize(header.submeshCount);
        for (uint32_t i = 0; i < header.submeshCount; i++)
        {
            const CompiledSubmesh& src = submeshes[i];
            LoadedMesh::Submesh& dst = out_mesh.submeshes[i];

            const PackedFloat3*         positions       = nullptr;
            const CompiledVertex*       vertices        = nullptr;
            const uint32_t*             indices         = nullptr;
            const CompiledSkinVertex*   skin_vertices   = nullptr;
            const CompiledSkinBone*     skin_bones      = nullptr;

            const bool skinned = (src.flags & kSubmesh_Skinned) != 0;

            if (src.nodeIndex >= header.nodeCount ||
                !GetFileArray(data, src.positionsOffset, src.vertexCount, positions) ||
                !GetFileArray(data, src.verticesOffset,  src.vertexCount, vertices)  ||
                !GetFileArray(data, src.indicesOffset,   src.indexCount,  indices)   ||
                (skinned && (!GetFileArray(data, src.skinVerticesOffset, src.vertexCount, skin_vertices) ||
                             !GetFileArray(data, src.skinBonesOffset,    src.boneCount,   skin_bones))))
            {
                return SetError(error, "Mesh file is corrupt (submesh " + std::to_string(i) + " is out of bounds)");
            }

            dst.minBounds = ToFloat3(src.minBounds);
            dst.maxBounds = ToFloat3(src.maxBounds);
            dst.nodeIndex = src.nodeIndex;
            dst.isSkinned = skinned;

            CopyArray(dst.positions, positions, src.vertexCount);
            CopyArray(dst.vertices,  vertices,  src.vertexCount);
            CopyArray(dst.indices,   indices,   src.indexCount);

            if (skinned)
            {
                CopyArray(dst.skinVertices, skin_vertices, src.vertexCount);

                dst.skinBones.resize(src.boneCount);
                for (uint32_t b = 0; b < src.boneCount; b++)
                {
                    if (skin_bones[b].nodeIndex >= header.nodeCount)
                        return SetError(error, "Mesh file is corrupt (submesh " + std::to_string(i) + " has a bone without a node)");

                    dst.skinBones[b].nodeIndex = skin_bones[b].nodeIndex;
                    std::memcpy(dst.skinBones[b].geometryToBone.a, skin_bones[b].geometryToBone, sizeof(float) * 16);
                }
            }
        }

        // Animations
        out_mesh.animations.resize(header.animationCount);
        for (uint32_t i = 0; i < header.animationCount; i++)
        {
            const CompiledAnimation& src = animations[i];
            LoadedMesh::Animation& dst = out_mesh.animations[i];

            const CompiledChannel* channels = nullptr;
            if (!GetFileArray(data, src.channelsOffset, src.channelCount, channels))
                return SetError(error, "Mesh file is corrupt (animation " + std::to_string(i) + " is out of bounds)");

            dst.name     = ReadName(src.name);
            dst.duration = src.duration;
            dst.channels.resize(src.channelCount);

            for (uint32_t c = 0; c < src.channelCount; c++)
            {
                const CompiledChannel& src_ch = channels[c];
                LoadedMesh::AnimationChannel& dst_ch = dst.channels[c];

                const CompiledKey*          translation = nullptr;
                const CompiledRotationKey*  rotation    = nullptr;
                const CompiledKey*          scale       = nullptr;

                if (src_ch.nodeIndex >= header.nodeCount ||
                    !GetFileArray(data, src_ch.translationKeysOffset, src_ch.translationKeyCount, translation) ||
                    !GetFileArray(data, src_ch.rotationKeysOffset,    src_ch.rotationKeyCount,    rotation)    ||
                    !GetFileArray(data, src_ch.scaleKeysOffset,       src_ch.scaleKeyCount,       scale))
                {
                    return SetError(error, "Mesh file is corrupt (animation " + std::to_string(i) + " has an invalid channel)");
                }

                dst_ch.nodeIndex = src_ch.nodeIndex;

                dst_ch.translations.resize(src_ch.translationKeyCount);
                for (uint32_t k = 0; k < src_ch.translationKeyCount; k++)
                    dst_ch.translations[k] = { translation[k].time, ToFloat3(translation[k].value) };

                dst_ch.rotations.resize(src_ch.rotationKeyCount);
                for (uint32_t k = 0; k < src_ch.rotationKeyCount; k++)
                    dst_ch.rotations[k] = { rotation[k].time, ToQuaternion(rotation[k].value) };

                dst_ch.scales.resize(src_ch.scaleKeyCount);
                for (uint32_t k = 0; k < src_ch.scaleKeyCount; k++)
                    dst_ch.scales[k] = { scale[k].time, ToFloat3(scale[k].value) };
            }
        }

        return true;
    }

    bool WriteMesh(const LoadedMesh& mesh, std::vector<uint8_t>& out_data, std::string* error)
    {
        BlobWriter blob(sizeof(CompiledMeshHeader));

        // Submeshes: bulk arrays first, then the table that points at them
        std::vector<CompiledSubmesh> submesh_table;
        for (size_t i = 0; i < mesh.submeshes.size(); i++)
        {
            const LoadedMesh::Submesh& s = mesh.submeshes[i];

            if (s.vertices.size() != s.positions.size() || (s.isSkinned && s.skinVertices.size() != s.positions.size()))
                return SetError(error, "Submesh " + std::to_string(i) + " has mismatching vertex stream sizes");

            std::vector<CompiledSkinBone> bones(s.isSkinned ? s.skinBones.size() : 0);
            for (size_t b = 0; b < bones.size(); b++)
            {
                bones[b].nodeIndex = s.skinBones[b].nodeIndex;
                std::memcpy(bones[b].geometryToBone, s.skinBones[b].geometryToBone.a, sizeof(float) * 16);
            }

            CompiledSubmesh c = {};
            c.nodeIndex     = s.nodeIndex;
            c.vertexCount   = (uint32_t)s.positions.size();
            c.indexCount    = (uint32_t)s.indices.size();
            c.boneCount     = (uint32_t)bones.size();
            c.flags         = s.isSkinned ? kSubmesh_Skinned : 0;
            c.minBounds     = ToPacked(s.minBounds);
            c.maxBounds     = ToPacked(s.maxBounds);

            c.positionsOffset    = blob.Append(s.positions);
            c.verticesOffset     = blob.Append(s.vertices);
            c.indicesOffset      = blob.Append(s.indices);
            c.skinVerticesOffset = s.isSkinned ? blob.Append(s.skinVertices) : 0;
            c.skinBonesOffset    = blob.Append(bones);

            submesh_table.push_back(c);
        }

        // Nodes
        std::vector<CompiledNode> node_table(mesh.nodes.size());
        for (size_t i = 0; i < mesh.nodes.size(); i++)
        {
            const LoadedMesh::Node& src = mesh.nodes[i];
            CompiledNode& dst = node_table[i];

            if (!CopyName(dst.name, src.name))
                return SetError(error, TooLong("Node name", src.name));

            dst.parent      = src.parent;
            dst.translation = ToPacked(src.translation);
            dst.rotation    = ToPacked(src.rotation);
            dst.scale       = ToPacked(src.scale);
        }

        // Animations: key arrays, then channel tables, then the animation table
        std::vector<CompiledAnimation> animation_table;
        for (const LoadedMesh::Animation& a : mesh.animations)
        {
            std::vector<CompiledChannel> channel_table;
            for (const LoadedMesh::AnimationChannel& ch : a.channels)
            {
                std::vector<CompiledKey> translations(ch.translations.size());
                for (size_t k = 0; k < translations.size(); k++)
                    translations[k] = { ch.translations[k].time, ToPacked(ch.translations[k].value) };

                std::vector<CompiledRotationKey> rotations(ch.rotations.size());
                for (size_t k = 0; k < rotations.size(); k++)
                    rotations[k] = { ch.rotations[k].time, ToPacked(ch.rotations[k].value) };

                std::vector<CompiledKey> scales(ch.scales.size());
                for (size_t k = 0; k < scales.size(); k++)
                    scales[k] = { ch.scales[k].time, ToPacked(ch.scales[k].value) };

                CompiledChannel c = {};
                c.nodeIndex             = ch.nodeIndex;
                c.translationKeyCount   = (uint32_t)translations.size();
                c.rotationKeyCount      = (uint32_t)rotations.size();
                c.scaleKeyCount         = (uint32_t)scales.size();
                c.translationKeysOffset = blob.Append(translations);
                c.rotationKeysOffset    = blob.Append(rotations);
                c.scaleKeysOffset       = blob.Append(scales);
                channel_table.push_back(c);
            }

            CompiledAnimation c = {};
            if (!CopyName(c.name, a.name))
                return SetError(error, TooLong("Animation name", a.name));

            c.duration       = a.duration;
            c.channelCount   = (uint32_t)channel_table.size();
            c.channelsOffset = blob.Append(channel_table);
            animation_table.push_back(c);
        }

        CompiledMeshHeader header = {};
        header.magic            = kMeshMagic;
        header.version          = kMeshVersion;
        if (!CopyName(header.name, mesh.name))
            return SetError(error, TooLong("Mesh name", mesh.name));

        header.submeshCount     = (uint32_t)submesh_table.size();
        header.nodeCount        = (uint32_t)node_table.size();
        header.animationCount   = (uint32_t)animation_table.size();
        header.submeshesOffset  = blob.Append(submesh_table);
        header.nodesOffset      = blob.Append(node_table);
        header.animationsOffset = blob.Append(animation_table);
        header.fileSize         = blob.Data().size();
        blob.WriteHeader(header);

        out_data = std::move(blob.Data());
        return true;
    }

    // ---------------------------------------------------------------------------
    //                                  Material
    // ---------------------------------------------------------------------------

    bool ReadMaterial(std::span<const uint8_t> data, LoadedMaterial& out_material, std::string* error)
    {
        CompiledMaterial material;
        if (!ReadHeader(data, kMaterialMagic, kMaterialVersion, "Material", material, error))
            return false;

        switch (material.blendMode)
        {
        case LoadedMaterial::BlendMode::Opaque:
        case LoadedMaterial::BlendMode::Cutout:
        case LoadedMaterial::BlendMode::Blended:
            break;
        default:
            return SetError(error, "Material file has an unknown blend mode: " + std::to_string((int)material.blendMode));
        }

        out_material.name               = ReadName(material.name);
        out_material.blendMode          = material.blendMode;
        out_material.cutoutThreshold    = material.alphaCutoutThreshold;
        out_material.diffuseColor       = Float3{ material.diffuseColor[0], material.diffuseColor[1], material.diffuseColor[2] };
        out_material.transparencyFactor = material.transparencyFactor;
        out_material.metallicness       = material.metallicness;
        out_material.roughness          = material.roughness;
        out_material.clearcoat          = material.clearcoat;
        out_material.diffuseTexture    = ReadName(material.diffuseTexture);
        out_material.normalTexture      = ReadName(material.normalTexture);
        return true;
    }

    bool WriteMaterial(const LoadedMaterial& material, std::vector<uint8_t>& out_data, std::string* error)
    {
        CompiledMaterial compiled = {};
        compiled.magic                = kMaterialMagic;
        compiled.version              = kMaterialVersion;
        compiled.blendMode            = material.blendMode;
        compiled.alphaCutoutThreshold = material.cutoutThreshold;
        compiled.diffuseColor[0]      = material.diffuseColor.x;
        compiled.diffuseColor[1]      = material.diffuseColor.y;
        compiled.diffuseColor[2]      = material.diffuseColor.z;
        compiled.transparencyFactor   = material.transparencyFactor;
        compiled.metallicness         = material.metallicness;
        compiled.roughness            = material.roughness;
        compiled.clearcoat            = material.clearcoat;

        if (!CopyName(compiled.name, material.name))
            return SetError(error, TooLong("Material name", material.name));
        if (!CopyName(compiled.diffuseTexture, material.diffuseTexture))
            return SetError(error, TooLong("Texture name", material.diffuseTexture));
        if (!CopyName(compiled.normalTexture, material.normalTexture))
            return SetError(error, TooLong("Texture name", material.normalTexture));

        const uint8_t* bytes = (const uint8_t*)&compiled;
        out_data.assign(bytes, bytes + sizeof(compiled));
        return true;
    }

    // ---------------------------------------------------------------------------
    //                                  Model
    // ---------------------------------------------------------------------------

    bool ReadModel(std::span<const uint8_t> data, LoadedModel& out_model, std::string* error)
    {
        CompiledModelHeader header;
        if (!ReadHeader(data, kModelMagic, kModelVersion, "Model", header, error))
            return false;

        if (header.fileSize != data.size())
            return SetError(error, "Model file is truncated or corrupt");

        const CompiledModelMaterial* materials         = nullptr;
        const uint32_t*              submesh_materials = nullptr;

        if (!GetFileArray(data, header.materialsOffset,        header.materialCount, materials) ||
            !GetFileArray(data, header.submeshMaterialsOffset, header.submeshCount,  submesh_materials))
        {
            return SetError(error, "Model file is corrupt (tables are out of bounds)");
        }

        out_model = LoadedModel{};
        out_model.name     = ReadName(header.name);
        out_model.meshFile = ReadName(header.meshFile);

        out_model.materialFiles.resize(header.materialCount);
        for (uint32_t i = 0; i < header.materialCount; i++)
            out_model.materialFiles[i] = ReadName(materials[i].file);

        out_model.submeshMaterials.resize(header.submeshCount);
        for (uint32_t i = 0; i < header.submeshCount; i++)
        {
            const uint32_t index = submesh_materials[i];
            if (index != LoadedModel::kNoMaterial && index >= header.materialCount)
                return SetError(error, "Model file is corrupt (submesh " + std::to_string(i) + " has an invalid material)");

            out_model.submeshMaterials[i] = index;
        }

        return true;
    }

    bool WriteModel(const LoadedModel& model, std::vector<uint8_t>& out_data, std::string* error)
    {
        BlobWriter blob(sizeof(CompiledModelHeader));

        std::vector<CompiledModelMaterial> materials(model.materialFiles.size());
        for (size_t i = 0; i < model.materialFiles.size(); i++)
        {
            if (!CopyName(materials[i].file, model.materialFiles[i]))
                return SetError(error, TooLong("Material file name", model.materialFiles[i]));
        }

        std::vector<uint32_t> submesh_materials;
        submesh_materials.reserve(model.submeshMaterials.size());
        for (uint32_t index : model.submeshMaterials)
            submesh_materials.push_back(index < materials.size() ? index : LoadedModel::kNoMaterial);

        CompiledModelHeader header = {};
        header.magic   = kModelMagic;
        header.version = kModelVersion;
        if (!CopyName(header.name, model.name))
            return SetError(error, TooLong("Model name", model.name));
        if (!CopyName(header.meshFile, model.meshFile))
            return SetError(error, TooLong("Mesh file name", model.meshFile));

        header.materialCount          = (uint32_t)materials.size();
        header.submeshCount           = (uint32_t)submesh_materials.size();
        header.materialsOffset        = blob.Append(materials);
        header.submeshMaterialsOffset = blob.Append(submesh_materials);
        header.fileSize               = blob.Data().size();
        blob.WriteHeader(header);

        out_data = std::move(blob.Data());
        return true;
    }
}
