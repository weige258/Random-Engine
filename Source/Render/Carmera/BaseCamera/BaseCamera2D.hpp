#pragma once
#include "BaseCamera.hpp"
#include "Core/Math/Math.hpp"

namespace RandomEngine::Render::Camera
{

    class BaseCamera2D : public BaseCamera
    {
    protected:
        Core::Math::Vec2f position;
        float rotation_radians = 0.f;
        float zoom = 1.f;
        Core::Math::Vec2f pixel_size{1280.f, 720.f};
        bool y_down = false;

    public:
        BaseCamera2D() = default;
        virtual ~BaseCamera2D() = default;

    protected:
        virtual void UpdateViewMatrix() override
        {
            const float c = std::cos(-rotation_radians);
            const float s = std::sin(-rotation_radians);
            const float inv_zoom = 1.f / zoom;

            const float tx = -(c * position.X() - s * position.Y());
            const float ty = -(s * position.X() + c * position.Y());

            view_matrix = Core::Math::Mat4f::MakeIdentity();
            view_matrix[0, 0] = c * inv_zoom;
            view_matrix[0, 1] = -s * inv_zoom;
            view_matrix[1, 0] = s * inv_zoom;
            view_matrix[1, 1] = c * inv_zoom;
            view_matrix[0, 3] = tx * inv_zoom;
            view_matrix[1, 3] = ty * inv_zoom;
        };

        virtual void UpdateProjectionMatrix(float aspect) override
        {
            const float halfH = pixel_size.Y() * 0.5f;
            const float halfW = halfH * aspect;

            const float invW = 1.f / (halfW > 1e-5f ? halfW : 1e-5f);
            const float invH = 1.f / (halfH > 1e-5f ? halfH : 1e-5f);

            projection_matrix = Core::Math::Mat4f::MakeIdentity();
            projection_matrix[0, 0] = invW;
            projection_matrix[1, 1] = y_down ? -invH : invH;

            projection_matrix[2, 2] = 1.f;
            projection_matrix[2, 3] = 0.f;
            projection_matrix[3, 2] = 0.f;
            projection_matrix[3, 3] = 1.f;
        };
    };
}