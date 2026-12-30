#pragma once

#include "../BaseCamera/BaseCamera.hpp"
#include "Core/Math/Math.hpp"

namespace RandomEngine::Render::Camera
{
    class UsageCamera : public BaseCamera
    {
    protected:
        BaseCamera *source = nullptr;
        Core::Math::Mat4f bias_matrix = Core::Math::Mat4f::MakeIdentity();
        bool inherit_projection = true;

    public:
        UsageCamera() = default;
        virtual ~UsageCamera() = default;

        void SetSource(BaseCamera *value) { source = value; }
        BaseCamera *GetSource() const { return source; }

        void SetBiasMatrix(const Core::Math::Mat4f &value) { bias_matrix = value; }
        const Core::Math::Mat4f &GetBiasMatrix() const { return bias_matrix; }

        void SetInheritProjection(bool value) { inherit_projection = value; }
        bool IsInheritingProjection() const { return inherit_projection; }

        void Update(float aspect) override
        {
            if (source != nullptr)
            {
                view_matrix = bias_matrix * source->GetViewMatrix();
                projection_matrix = inherit_projection ? source->GetProjectionMatrix() : ComputeProjection(aspect);
            }
            else
            {
                view_matrix = ComputeView();
                projection_matrix = ComputeProjection(aspect);
            }

            OnUpdated(aspect);
        }

    protected:
        virtual Core::Math::Mat4f ComputeView() { return view_matrix; }
        virtual Core::Math::Mat4f ComputeProjection(float) { return projection_matrix; }
        virtual void OnUpdated(float) {}

        void UpdateViewMatrix() override {}
        void UpdateProjectionMatrix(float) override {}
    };
}