#pragma once

#include "Core/Math/Vec.hpp"
#include "Vertex.hpp"

namespace RandomEngine::Core::Objects::RenderObject
{

    struct Vertex2D : public Vertex
    {
        Core::Math::Vec2f position;
        Core::Math::Vec2f uv;
        Core::Math::Vec4f color;
    };

}