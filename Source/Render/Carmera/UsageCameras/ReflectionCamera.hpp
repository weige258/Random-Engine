#pragma once

#include "UsageCamera.hpp"

namespace RandomEngine::Render::Camera
{
    class ReflectionCamera : public UsageCamera
    {
    protected:
        Core::Math::Vec3f plane_point{0.f, 0.f, 0.f};
        Core::Math::Vec3f plane_normal{0.f, 1.f, 0.f};

        float clip_bias = 0.01f;

    public:
        ReflectionCamera() = default;

        ReflectionCamera(BaseCamera *source_camera, const Core::Math::Vec3f &point, const Core::Math::Vec3f &normal)
        {
            source = source_camera;
            inherit_projection = true;
            SetPlane(point, normal);
        }

        virtual ~ReflectionCamera() = default;

        void SetPlane(const Core::Math::Vec3f &point, const Core::Math::Vec3f &normal)
        {
            plane_point = point;
            plane_normal = Core::Math::Normalize(normal);
        }

        void SetPlanePoint(const Core::Math::Vec3f &point) { plane_point = point; }
        const Core::Math::Vec3f &GetPlanePoint() const { return plane_point; }

        void SetPlaneNormal(const Core::Math::Vec3f &normal)
        {
            plane_normal = Core::Math::Normalize(normal);
        }

        const Core::Math::Vec3f &GetPlaneNormal() const { return plane_normal; }

        void SetClipBias(float value) { clip_bias = value; }
        float GetClipBias() const { return clip_bias; }

        Core::Math::Mat4f ComputeReflection() const
        {
            const Core::Math::Vec3f n = Core::Math::Normalize(plane_normal);
            const float plane_distance = Core::Math::Dot(n, plane_point);

            Core::Math::Mat4f reflection = Core::Math::Mat4f::MakeIdentity();
            for (std::size_t row = 0; row < 3; ++row)
            {
                for (std::size_t col = 0; col < 3; ++col)
                {
                    const float identity = (row == col) ? 1.f : 0.f;
                    reflection[row, col] = identity - 2.f * n[row] * n[col];
                }
                reflection[row, 3] = 2.f * plane_distance * n[row];
            }
            return reflection;
        }

        void Update(float aspect) override
        {
            bias_matrix = ComputeReflection();
            UsageCamera::Update(aspect);
        }
    };
}