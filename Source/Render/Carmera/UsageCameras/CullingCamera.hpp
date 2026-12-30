#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include "UsageCamera.hpp"

namespace RandomEngine::Render::Camera
{
    struct FrustumPlane
    {
        Core::Math::Vec3f normal{0.f, 0.f, 1.f};
        float distance = 0.f;

        float SignedDistance(const Core::Math::Vec3f &point) const
        {
            return Core::Math::Dot(normal, point) + distance;
        }
    };

    class CullingCamera : public UsageCamera
    {
    protected:
        std::array<FrustumPlane, 6> planes{};
        Core::Math::Vec3f eye_position{0.f, 0.f, 0.f};

        bool culling_enabled = true;
        std::uint32_t culling_mask = 0xFFFFFFFFu;

    public:
        CullingCamera() = default;

        CullingCamera(BaseCamera *source_camera)
        {
            source = source_camera;
            inherit_projection = true;
        }

        virtual ~CullingCamera() = default;

        void SetCullingEnabled(bool value) { culling_enabled = value; }
        bool IsCullingEnabled() const { return culling_enabled; }

        void SetCullingMask(std::uint32_t value) { culling_mask = value; }
        std::uint32_t GetCullingMask() const { return culling_mask; }

        const std::array<FrustumPlane, 6> &GetPlanes() const { return planes; }
        const FrustumPlane &GetPlane(std::size_t index) const { return planes[index < 6 ? index : 0]; }

        const Core::Math::Vec3f &GetEyePosition() const { return eye_position; }

        bool TestPoint(const Core::Math::Vec3f &point) const
        {
            for (const FrustumPlane &plane : planes)
            {
                if (plane.SignedDistance(point) < 0.f)
                {
                    return false;
                }
            }
            return true;
        }

        bool TestSphere(const Core::Math::Vec3f &center, float radius) const
        {
            for (const FrustumPlane &plane : planes)
            {
                if (plane.SignedDistance(center) < -radius)
                {
                    return false;
                }
            }
            return true;
        }

        bool TestAABB(const Core::Math::Vec3f &min_bounds, const Core::Math::Vec3f &max_bounds) const
        {
            for (const FrustumPlane &plane : planes)
            {
                const Core::Math::Vec3f n_vertex{
                    plane.normal.X() >= 0.f ? min_bounds.X() : max_bounds.X(),
                    plane.normal.Y() >= 0.f ? min_bounds.Y() : max_bounds.Y(),
                    plane.normal.Z() >= 0.f ? min_bounds.Z() : max_bounds.Z()};

                if (plane.SignedDistance(n_vertex) < 0.f)
                {
                    return false;
                }
            }
            return true;
        }

        void Update(float aspect) override
        {
            UsageCamera::Update(aspect);
            RebuildPlanes();
        }

    protected:
        template <typename RowMat>
        static FrustumPlane MakePlane(const RowMat &row)
        {
            const float a = row[0];
            const float b = row[1];
            const float c = row[2];
            const float d = row[3];

            const float length = std::sqrt(a * a + b * b + c * c);
            if (length < 1e-6f)
            {
                return FrustumPlane{Core::Math::Vec3f{0.f, 0.f, 1.f}, 0.f};
            }

            const float inv_length = 1.f / length;
            return FrustumPlane{
                Core::Math::Vec3f{a * inv_length, b * inv_length, c * inv_length},
                d * inv_length};
        }

        Core::Math::Vec3f ComputeEyePosition(const Core::Math::Mat4f &view) const
        {
            return Core::Math::Vec3f{
                -(view[0, 0] * view[0, 3] + view[1, 0] * view[1, 3] + view[2, 0] * view[2, 3]),
                -(view[0, 1] * view[0, 3] + view[1, 1] * view[1, 3] + view[2, 1] * view[2, 3]),
                -(view[0, 2] * view[0, 3] + view[1, 2] * view[1, 3] + view[2, 2] * view[2, 3])};
        }

        void RebuildPlanes()
        {
            const Core::Math::Mat4f view_projection = projection_matrix * view_matrix;
            const auto row0 = view_projection.GetRow(0);
            const auto row1 = view_projection.GetRow(1);
            const auto row2 = view_projection.GetRow(2);
            const auto row3 = view_projection.GetRow(3);

            planes[0] = MakePlane(row3 + row0);
            planes[1] = MakePlane(row3 - row0);
            planes[2] = MakePlane(row3 + row1);
            planes[3] = MakePlane(row3 - row1);
            planes[4] = MakePlane(row3 + row2);
            planes[5] = MakePlane(row3 - row2);

            eye_position = ComputeEyePosition(view_matrix);
        }
    };
}