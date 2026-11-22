#pragma once

#include "Importer.h"

namespace RB::ModelConverter
{
    class FbxImporter : public Importer
    {
    public:
        bool Import(std::span<const uint8_t> data, const ImportOptions& options, ImportedScene& out, std::string* error) override;
    };
}
