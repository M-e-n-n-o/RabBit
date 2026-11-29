#include "RabBitCommon.h"
#include "ResourceDefaults.h"

namespace RB::Graphics
{
    // ---------------------------------------------------------------------------
    //							    Defines
    // ---------------------------------------------------------------------------

    Shared<Texture2D> g_TexDefaultError = nullptr;
    Shared<Texture2D> g_TexDefaultWhite = nullptr;
    Shared<Texture2D> g_TexDefaultBlack = nullptr;

    Shared<VertexBuffer> g_FullscreenTriangle = nullptr;

    Shared<VertexBuffer> g_CubeVertexBuffer   = nullptr;
    Shared<IndexBuffer>  g_CubeIndexBuffer    = nullptr;
    Shared<VertexBuffer> g_SphereVertexBuffer = nullptr;
    Shared<IndexBuffer>  g_SphereIndexBuffer  = nullptr;

    // ---------------------------------------------------------------------------
    //							     Data
    // ---------------------------------------------------------------------------

    #define RGBA8(r,g,b,a)  ( (uint32_t)( ((a)<<24) | ((b)<<16) | ((g)<<8) | (r) ) )

    uint32_t g_TexDefaultErrorData[] =
    {
        RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF),
        RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF),
        RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF),
        RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF), RGBA8(0xFF, 0x00, 0x00, 0xFF),
    };

    uint32_t g_TexDefaultWhiteData[] =
    {
        RGBA8(0xFF, 0xFF, 0xFF, 0xFF)
    };

    uint32_t g_TexDefaultBlackData[] =
    {
        RGBA8(0x00, 0x00, 0x00, 0xFF)
    };

    static const float g_FullscreenTriangleData[] =
    {
        // Pos          UV
        -1.0f, -1.0f,   0.0f,  1.0f,
        -1.0f,  3.0f,   0.0f, -1.0f,
         3.0f, -1.0f,   2.0f,  1.0f
    };

    static const float g_CubeVertexData[] =
    {
        // Pos                  Normal                  UV
        // +X
         0.5f,  0.5f, -0.5f,    1.0f,  0.0f,  0.0f,     0.0f, 0.0f,
         0.5f,  0.5f,  0.5f,    1.0f,  0.0f,  0.0f,     1.0f, 0.0f,
         0.5f, -0.5f, -0.5f,    1.0f,  0.0f,  0.0f,     0.0f, 1.0f,
         0.5f, -0.5f,  0.5f,    1.0f,  0.0f,  0.0f,     1.0f, 1.0f,
        // -X
        -0.5f,  0.5f,  0.5f,   -1.0f,  0.0f,  0.0f,     0.0f, 0.0f,
        -0.5f,  0.5f, -0.5f,   -1.0f,  0.0f,  0.0f,     1.0f, 0.0f,
        -0.5f, -0.5f,  0.5f,   -1.0f,  0.0f,  0.0f,     0.0f, 1.0f,
        -0.5f, -0.5f, -0.5f,   -1.0f,  0.0f,  0.0f,     1.0f, 1.0f,
        // +Y
        -0.5f,  0.5f,  0.5f,    0.0f,  1.0f,  0.0f,     0.0f, 0.0f,
         0.5f,  0.5f,  0.5f,    0.0f,  1.0f,  0.0f,     1.0f, 0.0f,
        -0.5f,  0.5f, -0.5f,    0.0f,  1.0f,  0.0f,     0.0f, 1.0f,
         0.5f,  0.5f, -0.5f,    0.0f,  1.0f,  0.0f,     1.0f, 1.0f,
        // -Y
        -0.5f, -0.5f, -0.5f,    0.0f, -1.0f,  0.0f,     0.0f, 0.0f,
         0.5f, -0.5f, -0.5f,    0.0f, -1.0f,  0.0f,     1.0f, 0.0f,
        -0.5f, -0.5f,  0.5f,    0.0f, -1.0f,  0.0f,     0.0f, 1.0f,
         0.5f, -0.5f,  0.5f,    0.0f, -1.0f,  0.0f,     1.0f, 1.0f,
        // +Z
         0.5f,  0.5f,  0.5f,    0.0f,  0.0f,  1.0f,     0.0f, 0.0f,
        -0.5f,  0.5f,  0.5f,    0.0f,  0.0f,  1.0f,     1.0f, 0.0f,
         0.5f, -0.5f,  0.5f,    0.0f,  0.0f,  1.0f,     0.0f, 1.0f,
        -0.5f, -0.5f,  0.5f,    0.0f,  0.0f,  1.0f,     1.0f, 1.0f,
        // -Z
        -0.5f,  0.5f, -0.5f,    0.0f,  0.0f, -1.0f,     0.0f, 0.0f,
         0.5f,  0.5f, -0.5f,    0.0f,  0.0f, -1.0f,     1.0f, 0.0f,
        -0.5f, -0.5f, -0.5f,    0.0f,  0.0f, -1.0f,     0.0f, 1.0f,
         0.5f, -0.5f, -0.5f,    0.0f,  0.0f, -1.0f,     1.0f, 1.0f,
    };

    static const uint32_t g_CubeIndexData[] =
    {
         0,  1,  3,      0,  3,  2,
         4,  5,  7,      4,  7,  6,
         8,  9, 11,      8, 11, 10,
        12, 13, 15,     12, 15, 14,
        16, 17, 19,     16, 19, 18,
        20, 21, 23,     20, 23, 22,
    };

    // UV sphere with radius 0.5
    static void CreateSphereBuffers(uint32_t segments, uint32_t rings)
    {
        const float radius = 0.5f;

        List<float> vertices;
        vertices.reserve((rings + 1) * (segments + 1) * 8);

        // Seam and pole vertices are duplicated so every vertex gets a unique UV
        for (uint32_t ring = 0; ring <= rings; ++ring)
        {
            const float v     = (float)ring / rings;
            const float theta = v * (float)kPI;

            for (uint32_t segment = 0; segment <= segments; ++segment)
            {
                const float u   = (float)segment / segments;
                const float phi = u * 2.0f * (float)kPI;

                const float nx = Math::Sin(theta) * Math::Cos(phi);
                const float ny = Math::Cos(theta);
                const float nz = Math::Sin(theta) * Math::Sin(phi);

                vertices.insert(vertices.end(), { nx * radius, ny * radius, nz * radius, nx, ny, nz, u, v });
            }
        }

        List<uint32_t> indices;
        indices.reserve(rings * segments * 6);

        for (uint32_t ring = 0; ring < rings; ++ring)
        {
            for (uint32_t segment = 0; segment < segments; ++segment)
            {
                const uint32_t top_left     = ring * (segments + 1) + segment;
                const uint32_t top_right    = top_left + 1;
                const uint32_t bottom_left  = top_left + segments + 1;
                const uint32_t bottom_right = bottom_left + 1;

                indices.insert(indices.end(), { top_left, top_right, bottom_right, top_left, bottom_right, bottom_left });
            }
        }

        g_SphereVertexBuffer = VertexBuffer::Create("Default sphere", TopologyType::TriangleList, vertices.data(), sizeof(float) * 8, sizeof(float) * vertices.size());
        g_SphereIndexBuffer  = IndexBuffer::Create("Default sphere index", indices.data(), indices.size());
    }

    // ---------------------------------------------------------------------------
    //							Initialization
    // ---------------------------------------------------------------------------

    void InitResourceDefaults()
    {
        g_TexDefaultError = Texture2D::Create("Default error texture 2D", g_TexDefaultErrorData, sizeof(g_TexDefaultErrorData), RenderResourceFormat::RGBA8_UNORM, 4, 4, false, false);
        g_TexDefaultWhite = Texture2D::Create("Default white texture 2D", g_TexDefaultWhiteData, sizeof(g_TexDefaultWhiteData), RenderResourceFormat::RGBA8_UNORM, 1, 1, false, false);
        g_TexDefaultBlack = Texture2D::Create("Default black texture 2D", g_TexDefaultBlackData, sizeof(g_TexDefaultBlackData), RenderResourceFormat::RGBA8_UNORM, 1, 1, false, false);

        g_FullscreenTriangle = VertexBuffer::Create("Text Element", TopologyType::TriangleList, g_FullscreenTriangleData, sizeof(float) * 4, sizeof(g_FullscreenTriangleData));

        g_CubeVertexBuffer = VertexBuffer::Create("Default cube", TopologyType::TriangleList, g_CubeVertexData, sizeof(float) * 8, sizeof(g_CubeVertexData));
        g_CubeIndexBuffer  = IndexBuffer::Create("Default cube index", g_CubeIndexData, sizeof(g_CubeIndexData) / sizeof(uint32_t));

        CreateSphereBuffers(64, 32);
    }

    void DeleteResourceDefaults()
    {
        g_TexDefaultError.reset();
        g_TexDefaultWhite.reset();
        g_TexDefaultBlack.reset();

        g_FullscreenTriangle.reset();

        g_CubeVertexBuffer.reset();
        g_CubeIndexBuffer.reset();
        g_SphereVertexBuffer.reset();
        g_SphereIndexBuffer.reset();
    }
}