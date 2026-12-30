#pragma once

#include <cmath>
#include "UsageCamera.hpp"

namespace RandomEngine::Render::Camera
{
    enum class StereoEye
    {
        Mono,
        Left,
        Right
    };

    class StereoCamera : public UsageCamera
    {
    protected:
        float eye_separation = 0.064f;
        float convergence_distance = 20.f;

        StereoEye eye = StereoEye::Mono;
        bool toe_in = true;

    public:
        StereoCamera() = default;

        StereoCamera(BaseCamera *source_camera, StereoEye target_eye)
        {
            source = source_camera;
            inherit_projection = true;
            eye = target_eye;
        }

        virtual ~StereoCamera() = default;

        void SetEyeSeparation(float meters)
        {
            eye_separation = meters > 0.f ? meters : 0.f;
        }

        float GetEyeSeparation() const { return eye_separation; }

        void SetConvergence(float distance)
        {
            convergence_distance = distance > 1e-3f ? distance : 1e-3f;
        }

        float GetConvergence() const { return convergence_distance; }

        void SetEye(StereoEye value) { eye = value; }
        StereoEye GetEye() const { return eye; }

        void SetToeIn(bool value) { toe_in = value; }
        bool IsToeIn() const { return toe_in; }

        float EyeSign() const
        {
            switch (eye)
            {
            case StereoEye::Left:
                return -1.f;
            case StereoEye::Right:
                return 1.f;
            default:
                return 0.f;
            }
        }

        Core::Math::Vec3f ComputeWorldOffset(const Core::Math::Mat4f &source_view) const
        {
            const float sign = EyeSign();
            if (sign == 0.f || eye_separation <= 0.f)
            {
                return Core::Math::Vec3f{0.f, 0.f, 0.f};
            }

            const Core::Math::Vec3f right = Core::Math::Normalize(
                Core::Math::Vec3f{source_view[0, 0], source_view[0, 1], source_view[0, 2]});
            const Core::Math::Vec3f forward = Core::Math::Normalize(
                Core::Math::Vec3f{-source_view[2, 0], -source_view[2, 1], -source_view[2, 2]});

            float convergence_angle = 0.f;
            if (toe_in)
            {
                convergence_angle = std::atan((eye_separation * 0.5f) / convergence_distance);
            }

            const Core::Math::Vec3f direction = Core::Math::Normalize(
                right * std::cos(convergence_angle) + forward * std::sin(convergence_angle));

            return direction * (eye_separation * 0.5f * sign);
        }

        void Update(float aspect) override
        {
            if (source != nullptr)
            {
                const Core::Math::Mat4f source_view = source->GetViewMatrix();
                const Core::Math::Vec3f offset = ComputeWorldOffset(source_view);
                view_matrix = source_view * Core::Math::Mat4f::MakeTranslation(offset * -1.f);
                projection_matrix = inherit_projection ? source->GetProjectionMatrix() : ComputeProjection(aspect);
            }
            else
            {
                view_matrix = ComputeView();
                projection_matrix = ComputeProjection(aspect);
            }

            OnUpdated(aspect);
        }
    };
}