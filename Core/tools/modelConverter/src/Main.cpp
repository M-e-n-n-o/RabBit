#ifdef RB_MODELCONVERTER_EXECUTABLE

#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "Log.h"
#include "ArgParsing.h"
#include "ModelConverter.h"

using namespace RB::ModelConverter;
namespace fs = std::filesystem;

// ------------------------------------------------------------------------------------------------
//                                              File IO
// ------------------------------------------------------------------------------------------------

static bool ReadFile(const fs::path& file, std::vector<uint8_t>& out_data)
{
    std::ifstream stream(file, std::ios::binary | std::ios::ate);
    if (!stream.is_open())
        return false;

    // One bulk read. Reading through istreambuf_iterator goes byte by byte and is very slow (especially in Debug)
    out_data.resize((size_t)stream.tellg());
    stream.seekg(0, std::ios::beg);
    stream.read((char*)out_data.data(), (std::streamsize)out_data.size());
    return stream.good();
}

static bool WriteFile(const fs::path& file, const std::vector<uint8_t>& data)
{
    std::ofstream stream(file, std::ios::binary);
    if (!stream.is_open())
        return false;

    stream.write((const char*)data.data(), (std::streamsize)data.size());
    return stream.good();
}

// True if the file exists and its contents differ from data
static bool FileDiffers(const fs::path& file, const std::vector<uint8_t>& data)
{
    std::error_code ec;
    if (!fs::exists(file, ec))
        return false;

    std::vector<uint8_t> existing;
    return !ReadFile(file, existing) || existing != data;
}

// ------------------------------------------------------------------------------------------------
//                                          Naming
// ------------------------------------------------------------------------------------------------

static std::string SanitizeName(const std::string& name)
{
    std::string out = name;
    for (char& c : out)
    {
        if (!std::isalnum((unsigned char)c) && c != '_' && c != '-')
            c = '_';
    }
    return out;
}

static std::string ToLower(std::string s)
{
    for (char& c : s)
        c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::string FitNameWithWarning(const std::string& name, const char* what)
{
    if (name.size() <= kMaxNameLength)
        return name;

    LOG("Warning: " << what << " name \"" << name << "\" is longer than " << kMaxNameLength << " characters and will be truncated");
    return name.substr(0, kMaxNameLength);
}

static std::vector<std::string> MakeMaterialNames(const std::vector<LoadedMaterial>& materials, const std::string& model_name)
{
    std::vector<std::string> names;
    std::set<std::string> used; // Lower case, file names are case insensitive on Windows

    for (size_t i = 0; i < materials.size(); i++)
    {
        std::string base = SanitizeName(materials[i].name);
        if (base.empty())
            base = SanitizeName(model_name) + "_material" + std::to_string(i);

        base = FitNameWithWarning(base, "material");

        std::string name = base;
        for (int suffix = 2; used.count(ToLower(name)) != 0; suffix++)
        {
            const std::string postfix = "_" + std::to_string(suffix);
            name = base.substr(0, std::min(base.size(), kMaxNameLength - postfix.size())) + postfix;
        }

        if (name != base)
            LOG("Warning: material name \"" << base << "\" is already used, renamed to \"" << name << "\"");

        used.insert(ToLower(name));
        names.push_back(name);
    }

    return names;
}

static std::string ApplyExtension(const std::string& texture, const std::string& extension)
{
    if (texture.empty() || extension.empty())
        return texture;

    return fs::path(texture).replace_extension(extension).string();
}

static const char* ToString(LoadedMaterial::BlendMode mode)
{
    switch (mode)
    {
    case LoadedMaterial::BlendMode::Opaque:  return "opaque";
    case LoadedMaterial::BlendMode::Blended: return "blended";
    }
    return "unknown";
}

// ------------------------------------------------------------------------------------------------
//                                      Entry point
// ------------------------------------------------------------------------------------------------

int main(int argc, char* argv[])
{
    LOGW(L"---------------- Starting RabBit's model converter ----------------");

    auto start_time = std::chrono::high_resolution_clock::now();
    auto now = std::chrono::system_clock::now();
    std::time_t time = std::chrono::system_clock::to_time_t(now);

    std::tm local_time{};
#ifdef _WIN32
    localtime_s(&local_time, &time);
#else
    localtime_r(&time, &local_time);
#endif

    LOG("Start time: " << std::put_time(&local_time, "%d-%m-%Y %H:%M:%S"));
    LOG("");

    DEFINE_FIND_LAUNCH_ARG(argc, argv);
    DEFINE_HAS_LAUNCH_ARG(argc, argv);

    const char* input_arg = FindLaunchArg("-input");
    EXIT_ON_FAIL(input_arg != nullptr, "No -input file specified");
    const fs::path input_file = input_arg;
    LOG("Input file: " << input_file.string());

    const char* output_arg = FindLaunchArg("-output");
    EXIT_ON_FAIL(output_arg != nullptr, "No -output directory specified");
    const fs::path output_dir = output_arg;
    LOG("Output directory: " << output_dir.string());

    ImportOptions options;
    options.importAnimations = !HasLaunchArg("-noAnims");
    LOG("Export animations: " << options.importAnimations);

    const char* anim_rate_arg = FindLaunchArg("-animRate");
    options.animationSampleRate = anim_rate_arg ? std::atof(anim_rate_arg) : 30.0;
    EXIT_ON_FAIL(options.animationSampleRate > 0.0, "Invalid -animRate");
    LOG("Animation sample rate: " << options.animationSampleRate << " Hz");

    // Optional: rewrite texture extensions so they point at the compiled textures, e.g. -textureExt .rbtx
    const char* texture_ext_arg = FindLaunchArg("-textureExt");
    const std::string texture_extension = texture_ext_arg ? texture_ext_arg : "";
    LOG("Texture extension: " << (texture_ext_arg ? texture_ext_arg : "unchanged"));

    LOG("");

    // Import
    SourceFormat format;
    EXIT_ON_FAIL(GetSourceFormat(input_file.extension().string(), format), "Unsupported input format: " << input_file.extension().string().c_str());

    std::vector<uint8_t> source_data;
    EXIT_ON_FAIL(ReadFile(input_file, source_data), "Could not read the input file");

    std::string error;
    LoadedMesh mesh;
    std::vector<LoadedMaterial> materials;
    LoadedModel model;
    EXIT_ON_FAIL(ImportModel(source_data, format, options, mesh, materials, model, &error), "Failed to import the input file: " << error.c_str());

    size_t total_vertices = 0, total_indices = 0, skinned = 0;
    for (const LoadedMesh::Submesh& s : mesh.submeshes)
    {
        total_vertices += s.positions.size();
        total_indices  += s.indices.size();
        skinned        += s.isSkinned ? 1 : 0;
    }
    LOG("Imported " << mesh.submeshes.size() << " submeshes (" << skinned << " skinned), " << mesh.nodes.size() << " nodes, " << total_vertices << " vertices, "
        << total_indices << " indices, " << materials.size() << " materials, " << mesh.animations.size() << " animations");
    for (const LoadedMesh::Animation& anim : mesh.animations)
        LOG("  Animation \"" << anim.name << "\": " << anim.duration << " s, " << anim.channels.size() << " animated nodes");
    LOG("");

    // Write
    std::error_code ec;
    fs::create_directories(output_dir, ec);
    EXIT_ON_FAIL(!ec, "Could not create the output directory");

    const std::string model_name = input_file.stem().string();
    const std::string mesh_file  = model_name + ".rbms";
    std::vector<uint8_t> data;

    // Mesh
    mesh.name = FitNameWithWarning(model_name, "mesh");
    EXIT_ON_FAIL(WriteMesh(mesh, data, &error), "Failed to write the mesh: " << error.c_str());
    EXIT_ON_FAIL(WriteFile(output_dir / mesh_file, data), "Could not write mesh file: " << (output_dir / mesh_file).string().c_str());
    LOG("Wrote mesh: " << mesh_file << " (" << (data.size() / (1024.0f * 1024.0f)) << " MiB)");

    // Materials
    const std::vector<std::string> material_names = MakeMaterialNames(materials, model_name);
    for (size_t i = 0; i < materials.size(); i++)
    {
        LoadedMaterial& material = materials[i];
        material.name           = material_names[i];
        material.diffuseTexture = ApplyExtension(material.diffuseTexture, texture_extension);
        material.normalTexture  = ApplyExtension(material.normalTexture, texture_extension);

        const std::string material_file = material_names[i] + ".rbmt";
        const fs::path material_path = output_dir / material_file;

        EXIT_ON_FAIL(WriteMaterial(material, data, &error), "Failed to write material \"" << material.name.c_str() << "\": " << error.c_str());

        // Materials of different models share a folder, warn when one replaces a different material with the same name
        if (FileDiffers(material_path, data))
            LOG("Warning: overwriting existing material file with different contents: " << material_file);

        EXIT_ON_FAIL(WriteFile(material_path, data), "Could not write material file: " << material_path.string().c_str());
        LOG("Wrote material: " << material_file << " (" << ToString(material.blendMode) << ", diffuse \"" << material.diffuseTexture << "\", normal \"" << material.normalTexture << "\")");

        model.materialFiles.push_back(material_file);
    }

    // Model
    const std::string model_file = model_name + ".rbmd";
    model.name     = mesh.name;
    model.meshFile = mesh_file;
    EXIT_ON_FAIL(WriteModel(model, data, &error), "Failed to write the model: " << error.c_str());
    EXIT_ON_FAIL(WriteFile(output_dir / model_file, data), "Could not write model file: " << (output_dir / model_file).string().c_str());
    LOG("Wrote model: " << model_file << " (" << model.materialFiles.size() << " materials, " << model.submeshMaterials.size() << " submeshes)");

    auto end_time = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> delta = end_time - start_time;

    LOGW(L"");
    LOGW(L"Conversion time: " << delta.count() << " ms");
    LOGW(L"---------------------------------------------------------------------");
    LOGW(L"Succesfully finished writing the output files");

    return 0;
}

#endif // RB_MODELCONVERTER_EXECUTABLE
