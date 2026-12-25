#pragma once

#include <Katz/Math/Vector3.hpp>

#include <cmath>

namespace Katz::Math
{
    struct Quaternion final
    {
        float x{0.0F};
        float y{0.0F};
        float z{0.0F};
        float w{1.0F};

        friend constexpr bool operator==(
            const Quaternion&,
            const Quaternion&
        ) = default;

        [[nodiscard]] static constexpr Quaternion Identity() noexcept
        {
            return {};
        }

        [[nodiscard]] static Quaternion FromAxisAngle(
            const Vector3& axis,
            float angleRadians
        ) noexcept
        {
            Vector3 normalizedAxis{};

            if (!TryNormalize(axis, normalizedAxis) ||
                !std::isfinite(angleRadians))
            {
                return Identity();
            }

            const float halfAngle = angleRadians * 0.5F;
            const float sine = std::sin(halfAngle);

            return {
                normalizedAxis.x * sine,
                normalizedAxis.y * sine,
                normalizedAxis.z * sine,
                std::cos(halfAngle)
            };
        }

        // Applies intrinsic XYZ Euler rotations.
        [[nodiscard]] static Quaternion FromEulerRadians(
            const Vector3& radians
        ) noexcept
        {
            if (!IsFinite(radians))
            {
                return Identity();
            }

            const Quaternion rotationX{
                std::sin(radians.x * 0.5F),
                0.0F,
                0.0F,
                std::cos(radians.x * 0.5F)
            };

            const Quaternion rotationY{
                0.0F,
                std::sin(radians.y * 0.5F),
                0.0F,
                std::cos(radians.y * 0.5F)
            };

            const Quaternion rotationZ{
                0.0F,
                0.0F,
                std::sin(radians.z * 0.5F),
                std::cos(radians.z * 0.5F)
            };

            return (rotationZ * rotationY * rotationX).Normalized();
        }

        [[nodiscard]] bool IsValid() const noexcept
        {
            if (!std::isfinite(x) ||
                !std::isfinite(y) ||
                !std::isfinite(z) ||
                !std::isfinite(w))
            {
                return false;
            }

            const float normSquared =
                x * x + y * y + z * z + w * w;

            return std::isfinite(normSquared) &&
                   normSquared > 1.0e-12F;
        }

        [[nodiscard]] Quaternion Normalized() const noexcept
        {
            if (!IsValid())
            {
                return Identity();
            }

            const float inverseLength =
                1.0F / std::sqrt(x * x + y * y + z * z + w * w);

            return {
                x * inverseLength,
                y * inverseLength,
                z * inverseLength,
                w * inverseLength
            };
        }

        [[nodiscard]] constexpr Quaternion Conjugate() const noexcept
        {
            return {-x, -y, -z, w};
        }

        [[nodiscard]] constexpr Quaternion operator*(
            const Quaternion& rhs
        ) const noexcept
        {
            return {
                w * rhs.x + x * rhs.w + y * rhs.z - z * rhs.y,
                w * rhs.y - x * rhs.z + y * rhs.w + z * rhs.x,
                w * rhs.z + x * rhs.y - y * rhs.x + z * rhs.w,
                w * rhs.w - x * rhs.x - y * rhs.y - z * rhs.z
            };
        }

        [[nodiscard]] Vector3 Rotate(
            const Vector3& value
        ) const noexcept
        {
            const Quaternion rotation = Normalized();
            const Quaternion vector{
                value.x, value.y, value.z, 0.0F
            };

            const Quaternion result =
                rotation * vector * rotation.Conjugate();

            return {result.x, result.y, result.z};
        }
    };
}
