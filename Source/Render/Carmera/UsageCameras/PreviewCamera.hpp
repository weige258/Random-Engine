#pragma once

#include <cstdint>
#include "UsageCamera.hpp"

namespace RandomEngine::Render::Camera
{
    class PreviewCamera : public UsageCamera
    {
    protected:
        std::uint32_t target_width = 256;
        std::uint32_t target_height = 256;

        Core::Math::Vec4f clear_color{0.08f, 0.09f, 0.11f, 1.f};

        bool enabled = true;
        bool flip_vertical = false;
        std::uint32_t layer_mask = 0xFFFFFFFFu;

    public:
        PreviewCamera() = default;

        PreviewCamera(BaseCamera *source_camera, std::uint32_t width, std::uint32_t height)
        {
            source = source_camera;
            inherit_projection = true;
            SetResolution(width, height);
        }

        virtual ~PreviewCamera() = default;

        void SetResolution(std::uint32_t width, std::uint32_t height)
        {
            target_width = width > 0 ? width : 1;
            target_height = height > 0 ? height : 1;
        }

        std::uint32_t GetTargetWidth() const { return target_width; }
        std::uint32_t GetTargetHeight() const { return target_height; }

        float GetAspect() const
        {
            return static_cast<float>(target_width) / static_cast<float>(target_height);
        }

        void SetClearColor(const Core::Math::Vec4f &value) { clear_color = value; }
        const Core::Math::Vec4f &GetClearColor() const { return clear_color; }

        void SetEnabled(bool value) { enabled = value; }
        bool IsEnabled() const { return enabled; }

        void SetFlipVertical(bool value) { flip_vertical = value; }
        bool IsFlipVertical() const { return flip_vertical; }

        void SetLayerMask(std::uint32_t value) { layer_mask = value; }
        std::uint32_t GetLayerMask() const { return layer_mask; }

        void Update(float) override
        {
            UsageCamera::Update(GetAspect());
        }
    };
}