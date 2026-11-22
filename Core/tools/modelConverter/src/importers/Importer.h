#pragma once

#include <memory>
#include <span>
#include <string>

#include "ModelConverter.h"
#include "ImportedScene.h"

namespace RB::ModelConverter
{
    // Base for every source format. To add a format: derive from this, add it to SourceFormat and register it in ImporterRegistry.cpp
    class Importer
    {
    public:
        virtual ~Importer() = default;

        virtual bool Import(std::span<const uint8_t> data, const ImportOptions& options, ImportedScene& out, std::string* error) = 0;
    };

    // nullptr if the format has no importer
    std::unique_ptr<Importer> CreateImporter(SourceFormat format);
}
