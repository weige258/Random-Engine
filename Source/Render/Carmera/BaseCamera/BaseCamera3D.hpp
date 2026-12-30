#pragma once

#include "BaseCamera.hpp"
#include "Core/Math/Math.hpp"

namespace RandomEngine::Render::Camera
{
    class BaseCamera3D : public BaseCamera
    {
    protected:
        Core::Math::Vec3f position{0.f, 0.f, 0.f};
        Core::Math::Vec3f front{0.f, 0.f, -1.f};
        Core::Math::Vec3f up{0.f, 1.f, 0.f};

        float fov_radians = 1.0471976f;
        float near_plane = 0.1f;
        float far_plane = 1000.f;

    public:
        BaseCamera3D() = default;
        virtual ~BaseCamera3D() = default;

        void SetPosition(const Core::Math::Vec3f &value) { position = value; }
        const Core::Math::Vec3f &GetPosition() const { return position; }

        void SetFront(const Core::Math::Vec3f &value) { front = value; }
        const Core::Math::Vec3f &GetFront() const { return front; }

        void SetUp(const Core::Math::Vec3f &value) { up = value; }
        const Core::Math::Vec3f &GetUp() const { return up; }

        void SetFov(float radians) { fov_radians = radians; }
        float GetFov() const { return fov_radians; }

        void SetClipPlanes(float near_clip, float far_clip)
        {
            near_plane = near_clip;
            far_plane = far_clip;
        }

        float GetNearPlane() const { return near_plane; }
        float GetFarPlane() const { return far_plane; }

        void LookAt(const Core::Math::Vec3f &target, const Core::Math::Vec3f &world_up)
        {
            front = target - position;
            up = world_up;
        }

        Core::Math::Vec3f GetRight() const
        {
            return Core::Math::Normalize(Core::Math::Normalize(front) ^ up);
        }

        Core::Math::Vec3f GetUpVector() const
        {
            const Core::Math::Vec3f f = Core::Math::Normalize(front);
            const Core::Math::Vec3f r = Core::Math::Normalize(f ^ up);
            return r ^ f;
        }

    protected:
        Core::Math::Vec3f StableUp() const
        {
            const Core::Math::Vec3f f = Core::Math::Normalize(front);
            Core::Math::Vec3f candidate = up;
            if (Core::Math::LengthSquared(f ^ candidate) < 1e-8f)
            {
                candidate = Core::Math::Vec3f{0.f, 0.f, 1.f};
                if (Core::Math::LengthSquared(f ^ candidate) < 1e-8f)
                {
                    candidate = Core::Math::Vec3f{1.f, 0.f, 0.f};
                }
            }
            return candidate;
        }

        void UpdateViewMatrix() override
        {
            const Core::Math::Vec3f f = Core::Math::Normalize(front);
            view_matrix = Core::Math::Mat4f::MakeLookAt(position, position + f, StableUp());
        }

        void UpdateProjectionMatrix(float aspect) override
        {
            const float safe_aspect = aspect > 1e-5f ? aspect : 1e-5f;
            projection_matrix = Core::Math::Mat4f::MakeProjection(fov_radians, safe_aspect, near_plane, far_plane);
        }
    };
}