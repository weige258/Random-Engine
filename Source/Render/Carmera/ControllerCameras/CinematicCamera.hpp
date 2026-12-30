#pragma once

#include <cmath>
#include <vector>
#include "../BaseCamera/BaseCamera3D.hpp"

namespace RandomEngine::Render::Camera
{
    class CinematicCamera : public BaseCamera3D
    {
    public:
        struct Keyframe
        {
            Core::Math::Vec3f position{0.f, 0.f, 0.f};
            Core::Math::Vec3f look_at{0.f, 0.f, -1.f};
            float fov_radians = 1.0471976f;
        };

    protected:
        std::vector<Keyframe> keyframes;
        Core::Math::Vec3f world_up{0.f, 1.f, 0.f};

        float duration = 5.f;
        float time = 0.f;
        float playback_speed = 1.f;

        bool playing = false;
        bool looping = false;

    public:
        CinematicCamera() = default;
        virtual ~CinematicCamera() = default;

        void AddKeyframe(const Keyframe &value)
        {
            keyframes.push_back(value);
            Evaluate(NormalizedTime());
        }

        void SetKeyframes(const std::vector<Keyframe> &value)
        {
            keyframes = value;
            time = 0.f;
            Evaluate(0.f);
        }

        void ClearKeyframes()
        {
            keyframes.clear();
            time = 0.f;
            playing = false;
        }

        const std::vector<Keyframe> &GetKeyframes() const { return keyframes; }
        std::size_t GetKeyframeCount() const { return keyframes.size(); }

        void SetWorldUp(const Core::Math::Vec3f &value) { world_up = Core::Math::Normalize(value); }

        void SetDuration(float seconds) { duration = seconds > 1e-4f ? seconds : 1e-4f; }
        float GetDuration() const { return duration; }

        void SetPlaybackSpeed(float value) { playback_speed = value; }
        float GetPlaybackSpeed() const { return playback_speed; }

        void SetLoop(bool value) { looping = value; }
        bool IsLooping() const { return looping; }

        void Play()
        {
            if (keyframes.empty())
            {
                return;
            }
            playing = true;
        }

        void Pause() { playing = false; }

        void Stop()
        {
            playing = false;
            time = 0.f;
            Evaluate(0.f);
        }

        bool IsPlaying() const { return playing; }

        float GetTime() const { return time; }

        float NormalizedTime() const
        {
            if (duration <= 0.f)
            {
                return 0.f;
            }
            return Core::Math::Clamp(time / duration, 0.f, 1.f);
        }

        void Seek(float seconds)
        {
            time = Core::Math::Clamp(seconds, 0.f, duration);
            Evaluate(NormalizedTime());
        }

        void SeekNormalized(float normalized)
        {
            time = Core::Math::Clamp(normalized, 0.f, 1.f) * duration;
            Evaluate(NormalizedTime());
        }

        void Tick(float delta_seconds)
        {
            if (!playing || keyframes.empty())
            {
                return;
            }

            time += delta_seconds * playback_speed;

            if (time >= duration)
            {
                if (looping)
                {
                    if (duration > 0.f)
                    {
                        time = std::fmod(time, duration);
                    }
                }
                else
                {
                    time = duration;
                    playing = false;
                }
            }
            else if (time < 0.f)
            {
                time = 0.f;
            }

            Evaluate(NormalizedTime());
        }

        void Evaluate(float normalized)
        {
            const std::size_t count = keyframes.size();
            if (count == 0)
            {
                return;
            }

            if (count == 1)
            {
                ApplyKeyframe(keyframes.front());
                return;
            }

            const float clamped = Core::Math::Clamp(normalized, 0.f, 1.f);
            const float scaled = clamped * static_cast<float>(count - 1);

            std::size_t index = static_cast<std::size_t>(std::floor(scaled));
            if (index >= count - 1)
            {
                index = count - 2;
            }
            const float local = scaled - static_cast<float>(index);

            const std::size_t i0 = index > 0 ? index - 1 : index;
            const std::size_t i1 = index;
            const std::size_t i2 = index + 1;
            const std::size_t i3 = (index + 2 < count) ? index + 2 : index + 1;

            const Core::Math::Vec3f camera_position = CatmullRom(
                keyframes[i0].position, keyframes[i1].position,
                keyframes[i2].position, keyframes[i3].position, local);

            const Core::Math::Vec3f look_at = CatmullRom(
                keyframes[i0].look_at, keyframes[i1].look_at,
                keyframes[i2].look_at, keyframes[i3].look_at, local);

            fov_radians = Core::Math::Lerp(keyframes[i1].fov_radians, keyframes[i2].fov_radians, local);

            position = camera_position;
            front = look_at - camera_position;
            up = world_up;
        }

    protected:
        static Core::Math::Vec3f CatmullRom(const Core::Math::Vec3f &p0, const Core::Math::Vec3f &p1,
                                            const Core::Math::Vec3f &p2, const Core::Math::Vec3f &p3, float t)
        {
            const float t2 = t * t;
            const float t3 = t2 * t;
            return (p1 * 2.f +
                    (p2 - p0) * t +
                    (p0 * 2.f - p1 * 5.f + p2 * 4.f - p3) * t2 +
                    (p1 * 3.f - p0 - p2 * 3.f + p3) * t3) * 0.5f;
        }

        void ApplyKeyframe(const Keyframe &frame)
        {
            position = frame.position;
            front = frame.look_at - frame.position;
            up = world_up;
            fov_radians = frame.fov_radians;
        }

        void UpdateViewMatrix() override
        {
            BaseCamera3D::UpdateViewMatrix();
        }
    };
}