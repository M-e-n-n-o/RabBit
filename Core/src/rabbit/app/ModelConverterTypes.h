#pragma once

// Maps the model converter's math types to the engine's, so the loaded structs can be used directly by the engine.
// Included by LoadedTypes.h through RB_MODELCONVERTER_TYPES_HEADER (set in Core/CMakeLists.txt)
#include "math/Vector.h"
#include "math/Matrix.h"
#include "math/Quaternion.h"

namespace RB::ModelConverter
{
    using Float2     = Math::Float2;
    using Float3     = Math::Float3;
    using Quaternion = Math::Quaternion;
    using Float4x4   = Math::Float4x4;
}
