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

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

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
    case LoadedMaterial::BlendMode::Cutout:  return "cutout";
    case LoadedMaterial::BlendMode::Blended: return "blended";
    }
    return "unknown";
}

// ------------------------------------------------------------------------------------------------
//                                      Texture conversion
// ------------------------------------------------------------------------------------------------

static constexpr const char* kCompiledTextureExtension = ".rbtx";

struct TextureJob
{
    std::string sourceName;  // File name as referenced by the material
    bool        isNormal;    // Slot it is converted for, the first slot that references it wins
    bool        needsAlpha;  // Used by a blended material
};

// Each output file is converted once, even when several materials reference it
static void AddTextureJob(std::vector<TextureJob>& jobs, const std::string& name, bool is_normal, bool needs_alpha)
{
    if (name.empty())
        return;

    const std::string output_name = ToLower(ApplyExtension(name, kCompiledTextureExtension));
    for (TextureJob& job : jobs)
    {
        if (ToLower(ApplyExtension(job.sourceName, kCompiledTextureExtension)) != output_name)
            continue;

        if (ToLower(job.sourceName) != ToLower(name))
            LOG("Warning: textures \"" << job.sourceName << "\" and \"" << name << "\" convert to the same file, only \"" << job.sourceName << "\" is converted");
        else if (job.isNormal != is_normal)
            LOG("Warning: texture \"" << name << "\" is used as both a diffuse and a normal texture, converting it as a " << (job.isNormal ? "normal" : "diffuse") << " texture");

        job.needsAlpha |= needs_alpha;
        return;
    }

    jobs.push_back({ name, is_normal, needs_alpha });
}

// Runs the TextureConverter executable and waits for it to finish, its output goes to our console
static bool RunTextureConverter(const std::string& args)
{
    std::string command_line = std::string("\"") + RB_TEXTURECONVERTER_PATH + "\" " + args;

    STARTUPINFOA startup_info = {};
    startup_info.cb         = sizeof(startup_info);
    startup_info.dwFlags    = STARTF_USESTDHANDLES;
    startup_info.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);
    startup_info.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup_info.hStdError  = GetStdHandle(STD_ERROR_HANDLE);

    // Keep the log in order
    std::cout.flush();
    std::wcout.flush();

    PROCESS_INFORMATION process_info = {};
    if (!CreateProcessA(nullptr, command_line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup_info, &process_info))
    {
        LOG("Warning: could not start the texture converter (" << RB_TEXTURECONVERTER_PATH << "), error " << GetLastError());
        return false;
    }

    WaitForSingleObject(process_info.hProcess, INFINITE);

    DWORD exit_code = 1;
    GetExitCodeProcess(process_info.hProcess, &exit_code);

    CloseHandle(process_info.hThread);
    CloseHandle(process_info.hProcess);

    return exit_code == 0;
}

static void ConvertTextures(const std::vector<TextureJob>& jobs, const fs::path& source_dir, const fs::path& output_dir)
{
    size_t converted = 0;
    for (const TextureJob& job : jobs)
    {
        const fs::path source_path = source_dir / job.sourceName;
        const fs::path output_path = output_dir / ApplyExtension(job.sourceName, kCompiledTextureExtension);

        std::error_code ec;
        if (!fs::exists(source_path, ec))
        {
            LOG("Warning: texture not found, skipping it: " << source_path.string());
            continue;
        }

        // Normals: BC5, the shader rebuilds z. Diffuse: BC1 has 1 bit alpha which is enough for cutout, blended needs BC3
        const char* format = job.isNormal ? "BC5" : (job.needsAlpha ? "BC3SRGB" : "BC1SRGB");

        std::string args = "-input \"" + source_path.string() + "\" -output \"" + output_path.string() + "\" -format " + format + " -mips max";
        if (job.isNormal)
            args += " -normal";

        LOG("Converting texture: " << job.sourceName);
        if (RunTextureConverter(args))
            converted++;
        else
            LOG("Warning: failed to convert texture: " << source_path.string());
        LOG("");
    }

    LOG("Converted " << converted << " of " << jobs.size() << " textures");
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

    // -convertTextures converts the referenced textures with the TextureConverter, -textureExtRbtx only points the materials at already compiled textures
    const bool convert_textures = HasLaunchArg("-convertTextures");
    const bool rbtx_extension   = convert_textures || HasLaunchArg("-textureExtRbtx");
    const std::string texture_extension = rbtx_extension ? kCompiledTextureExtension : "";
    LOG("Convert textures: " << convert_textures);

    // -convertTextures takes an optional directory relative to the input file where the source textures are, e.g. -convertTextures textures
    fs::path texture_source_dir = input_file.parent_path();
    const char* texture_dir_arg = FindLaunchArg("-convertTextures");
    if (texture_dir_arg && texture_dir_arg[0] != '-') // The next arg can also be another flag
    {
        EXIT_ON_FAIL(fs::path(texture_dir_arg).is_relative(), "The -convertTextures directory has to be relative to the input file");
        texture_source_dir /= texture_dir_arg;
    }
    if (convert_textures)
        LOG("Texture source directory: " << texture_source_dir.string());

    LOG("Texture extension: " << (rbtx_extension ? kCompiledTextureExtension : "unchanged"));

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
    std::vector<TextureJob> texture_jobs;
    for (size_t i = 0; i < materials.size(); i++)
    {
        LoadedMaterial& material = materials[i];
        material.name           = material_names[i];

        if (convert_textures)
        {
            const bool blended = material.blendMode == LoadedMaterial::BlendMode::Blended;
            AddTextureJob(texture_jobs, material.diffuseTexture, false, blended);
            AddTextureJob(texture_jobs, material.normalTexture, true, false);
        }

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

    // Textures
    if (convert_textures)
    {
        LOG("");
        ConvertTextures(texture_jobs, texture_source_dir, output_dir);
        LOG("");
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
