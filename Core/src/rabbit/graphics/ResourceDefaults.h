#pragma once

#include "RenderResource.h"

namespace RB::Graphics
{
    extern Shared<Texture2D> g_TexDefaultError;
    extern Shared<Texture2D> g_TexDefaultWhite;
    extern Shared<Texture2D> g_TexDefaultBlack;

    extern Shared<VertexBuffer> g_FullscreenTriangle;

    extern Shared<VertexBuffer> g_CubeVertexBuffer;
    extern Shared<IndexBuffer>  g_CubeIndexBuffer;
    extern Shared<VertexBuffer> g_SphereVertexBuffer;
    extern Shared<IndexBuffer>  g_SphereIndexBuffer;

    void InitResourceDefaults();
    void DeleteResourceDefaults();
}