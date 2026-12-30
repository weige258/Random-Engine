#pragma once

#include "Core/Math/Vec.hpp"
#include "VertexAttrib.hpp"
#include <vector>

namespace RandomEngine::Core::Objects::RenderObject {
      
    using Color8 = std::array<std::uint8_t, 4>;
    using BoneIndices = std::array<std::uint16_t, 4>;

    struct Vertex {
       

        static constexpr std::vector<VertexAttrib> GetAttributes() noexcept;
    };
}