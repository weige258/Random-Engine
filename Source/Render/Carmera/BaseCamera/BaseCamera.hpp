#pragma once
#include "Core/Math/Mat.hpp"

namespace RandomEngine::Render::Camera
{
    class BaseCamera
    {
    protected:
        Core::Math::Mat4f view_matrix;
        Core::Math::Mat4f projection_matrix;

    public:
        BaseCamera() = default;

        virtual ~BaseCamera() = default;

    protected:
        virtual void UpdateViewMatrix() = 0;

        virtual void UpdateProjectionMatrix(float aspect) = 0;

    public:
        virtual void Update(float aspect)
        {
            UpdateViewMatrix();
            UpdateProjectionMatrix(aspect);
        }

        Core::Math::Mat4f GetViewProjectionMatrix() const
        {
            return projection_matrix * view_matrix;
        }

        void SetViewMatrix(const Core::Math::Mat4f &view)
        {
            view_matrix = view;
        }

        void SetProjectionMatrix(const Core::Math::Mat4f &projection)
        {
            projection_matrix = projection;
        }

        Core::Math::Mat4f GetViewMatrix() const
        {
            return view_matrix;
        }

        Core::Math::Mat4f GetProjectionMatrix() const
        {
            return projection_matrix;
        }
    };
}