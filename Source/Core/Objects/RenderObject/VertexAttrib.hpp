#pragma once
#include <cstdint>

namespace RandomEngine::Core::Objects::RenderObject
{
    enum class VertexSemantic : std::uint8_t
    {
        Position,
        UV,
        Normal,
        Tangent,  
        Color,
        BoneIndex,
        BoneWeight,
        Count
    };

    enum class VertexFormat : std::uint8_t
    {
        R32G32_SFLOAT,
        R32G32B32_SFLOAT,
        R32G32B32A32_SFLOAT,
        R8G8B8A8_UNORM,
        R8G8B8A8_SNORM,
        R16G16B16A16_UINT,
        Count
    };

    struct VertexAttrib
    {
        VertexSemantic semantic;
        VertexFormat format{};
        std::uint32_t offset = 0;        // 必须来自 offsetof
        std::uint8_t stream = 0;         // → binding / InputSlot / bufferIndex
        std::uint8_t location = 0;       // → location / attributes[i] / index
        std::uint8_t semantic_index = 0; // → D3D12 SemanticIndex；UV0/UV1 靠它
    };
}