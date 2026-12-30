#pragma once

#include <cmath>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    enum class EditorCameraMode
    {
        Orbit,
        Pan,
        Zoom,
        Fly
    };

    class EditorCamera : public BaseCamera3D
    {
    protected:
        Core::Math::Vec3f pivot{0.f, 0.f, 0.f};

        float yaw_radians = 0.6f;
        float pitch_radians = 0.45f;
        float distance = 12.f;

        float min_distance = 0.05f;
        float max_distance = 100000.f;
        float min_pitch = -1.5533430f;
        float max_pitch = 1.5533430f;

        float orbit_sensitivity = 0.005f;
        float pan_sensitivity = 0.002f;
        float zoom_sensitivity = 1.1f;
        float fly_speed = 6.f;

        EditorCameraMode mode = EditorCameraMode::Orbit;
        bool dragging = false;

    public:
        EditorCamera() = default;
        virtual ~EditorCamera() = default;

        void SetMode(EditorCameraMode value) { mode = value; }
        EditorCameraMode GetMode() const { return mode; }

        void BeginDrag(EditorCameraMode drag_mode)
        {
            mode = drag_mode;
            dragging = true;
        }

        void EndDrag() { dragging = false; }
        bool IsDragging() const { return dragging; }

        void SetPivot(const Core::Math::Vec3f &value)
        {
            pivot = value;
            RefreshFromState();
        }

        const Core::Math::Vec3f &GetPivot() const { return pivot; }

        void SetYaw(float radians)
        {
            yaw_radians = radians;
            RefreshFromState();
        }

        float GetYaw() const { return yaw_radians; }

        void SetPitch(float radians)
        {
            pitch_radians = Core::Math::Clamp(radians, min_pitch, max_pitch);
            RefreshFromState();
        }

        float GetPitch() const { return pitch_radians; }

        void SetYawPitch(float yaw, float pitch)
        {
            yaw_radians = yaw;
            SetPitch(pitch);
        }

        void SetDistance(float value)
        {
            distance = Core::Math::Clamp(value, min_distance, max_distance);
            RefreshFromState();
        }

        float GetDistance() const { return distance; }

        void SetSensitivities(float orbit, float pan, float zoom)
        {
            orbit_sensitivity = orbit;
            pan_sensitivity = pan;
            zoom_sensitivity = zoom > 1.f ? zoom : 1.01f;
        }

        void SetFlySpeed(float value) { fly_speed = value; }
        float GetFlySpeed() const { return fly_speed; }

        void Drag(const Core::Math::Vec2f &pixel_delta)
        {
            switch (mode)
            {
            case EditorCameraMode::Orbit:
                yaw_radians -= pixel_delta.X() * orbit_sensitivity;
                SetPitch(pitch_radians - pixel_delta.Y() * orbit_sensitivity);
                break;
            case EditorCameraMode::Pan:
                PanPixels(pixel_delta);
                break;
            case EditorCameraMode::Zoom:
                Zoom(-pixel_delta.Y() * 0.05f);
                break;
            case EditorCameraMode::Fly:
                yaw_radians -= pixel_delta.X() * orbit_sensitivity;
                SetPitch(pitch_radians - pixel_delta.Y() * orbit_sensitivity);
                break;
            default:
                break;
            }
        }

        void PanPixels(const Core::Math::Vec2f &pixel_delta)
        {
            const Core::Math::Vec3f axis_right = Core::Math::Normalize(front ^ Core::Math::Vec3f{0.f, 1.f, 0.f});
            const Core::Math::Vec3f axis_up = Core::Math::Normalize(axis_right ^ front);
            const float scale = pan_sensitivity * distance;

            pivot = pivot - axis_right * (pixel_delta.X() * scale) + axis_up * (pixel_delta.Y() * scale);
            RefreshFromState();
        }

        void Zoom(float amount)
        {
            distance = Core::Math::Clamp(distance * std::pow(zoom_sensitivity, -amount), min_distance, max_distance);
            RefreshFromState();
        }

        void Tick(const Core::Math::Vec3f &local_input, float delta_seconds)
        {
            if (mode != EditorCameraMode::Fly || Core::Math::LengthSquared(local_input) <= 0.f)
            {
                return;
            }

            const Core::Math::Vec3f axis_forward = Core::Math::Normalize(pivot - position);
            const Core::Math::Vec3f axis_right = Core::Math::Normalize(axis_forward ^ Core::Math::Vec3f{0.f, 1.f, 0.f});
            const Core::Math::Vec3f axis_up = Core::Math::Normalize(axis_right ^ axis_forward);

            const float scale = fly_speed * delta_seconds;
            pivot = pivot + axis_forward * (local_input.Z() * scale) +
                    axis_right * (local_input.X() * scale) +
                    axis_up * (local_input.Y() * scale);
            RefreshFromState();
        }

        void Focus(const Core::Math::Vec3f &center, float radius)
        {
            pivot = center;
            const float fit = (radius > 1e-4f ? radius : 1e-4f) / std::sin(fov_radians * 0.5f);
            distance = Core::Math::Clamp(fit, min_distance, max_distance);
            RefreshFromState();
        }

        void Reset()
        {
            pivot = Core::Math::Vec3f{0.f, 0.f, 0.f};
            yaw_radians = 0.6f;
            pitch_radians = 0.45f;
            distance = 12.f;
            RefreshFromState();
        }

    protected:
        void RefreshFromState()
        {
            const float cp = std::cos(pitch_radians);
            const Core::Math::Vec3f offset{
                cp * std::sin(yaw_radians),
                std::sin(pitch_radians),
                cp * std::cos(yaw_radians)};

            position = pivot + offset * distance;
            front = Core::Math::Normalize(pivot - position);
            up = Core::Math::Vec3f{0.f, 1.f, 0.f};
        }

        void UpdateViewMatrix() override
        {
            RefreshFromState();
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}