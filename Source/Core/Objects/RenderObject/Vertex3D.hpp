#pragma once

#include "Core/Math/Vec.hpp"
#include "VertexAttrib.hpp"


namespace RandomEngine::Core::Objects::RenderObject
{
    struct Vertex3D final
    {
        Core::Math::Vec3f  position;
        Core::Math::Vec2f  uv;
        Core::Math::Vec3f  normal;
        Core::Math::Vec3f  tangent;
        Core::Math::Vec4f  color;
    };
}