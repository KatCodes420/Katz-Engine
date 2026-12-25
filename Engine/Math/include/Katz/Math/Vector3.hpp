#pragma once

#include <cmath>

namespace Katz::Math
{
    struct Vector3 final
    {
        float x{0.0F};
        float y{0.0F};
        float z{0.0F};

        friend constexpr bool operator==(
            const Vector3&,
            const Vector3&
        ) = default;

        [[nodiscard]] constexpr Vector3 operator+(
            const Vector3& rhs
        ) const noexcept
        {
            return {x + rhs.x, y + rhs.y, z + rhs.z};
        }

        [[nodiscard]] constexpr Vector3 operator-(
            const Vector3& rhs
        ) const noexcept
        {
            return {x - rhs.x, y - rhs.y, z - rhs.z};
        }

        [[nodiscard]] constexpr Vector3 operator*(
            float scalar
        ) const noexcept
        {
            return {x * scalar, y * scalar, z * scalar};
        }

        [[nodiscard]] constexpr Vector3 operator/(
            float scalar
        ) const noexcept
        {
            return {x / scalar, y / scalar, z / scalar};
        }
    };

    struct Vector4 final
    {
        float x{0.0F};
        float y{0.0F};
        float z{0.0F};
        float w{0.0F};
    };

    [[nodiscard]] constexpr Vector3 operator*(
        float scalar,
        const Vector3& value
    ) noexcept
    {
        return value * scalar;
    }

    [[nodiscard]] constexpr float Dot(
        const Vector3& lhs,
        const Vector3& rhs
    ) noexcept
    {
        return lhs.x * rhs.x +
               lhs.y * rhs.y +
               lhs.z * rhs.z;
    }

    [[nodiscard]] constexpr Vector3 Cross(
        const Vector3& lhs,
        const Vector3& rhs
    ) noexcept
    {
        return {
            lhs.y * rhs.z - lhs.z * rhs.y,
            lhs.z * rhs.x - lhs.x * rhs.z,
            lhs.x * rhs.y - lhs.y * rhs.x
        };
    }

    [[nodiscard]] constexpr float LengthSquared(
        const Vector3& value
    ) noexcept
    {
        return Dot(value, value);
    }

    [[nodiscard]] inline float Length(
        const Vector3& value
    ) noexcept
    {
        return std::sqrt(LengthSquared(value));
    }

    [[nodiscard]] inline bool IsFinite(
        const Vector3& value
    ) noexcept
    {
        return std::isfinite(value.x) &&
               std::isfinite(value.y) &&
               std::isfinite(value.z);
    }

    [[nodiscard]] inline bool TryNormalize(
        const Vector3& value,
        Vector3& normalized,
        float minimumLength = 1.0e-6F
    ) noexcept
    {
        if (!IsFinite(value) ||
            !std::isfinite(minimumLength) ||
            minimumLength <= 0.0F)
        {
            return false;
        }

        const float lengthSquared = LengthSquared(value);
        const float minimumSquared = minimumLength * minimumLength;

        if (!std::isfinite(lengthSquared) ||
            lengthSquared <= minimumSquared)
        {
            return false;
        }

        normalized = value / std::sqrt(lengthSquared);
        return IsFinite(normalized);
    }

    [[nodiscard]] inline Vector3 Normalize(
        const Vector3& value
    ) noexcept
    {
        Vector3 normalized{};

        if (!TryNormalize(value, normalized))
        {
            return {};
        }

        return normalized;
    }
}
