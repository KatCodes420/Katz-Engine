#pragma once

#include <Katz/Math/Quaternion.hpp>
#include <Katz/Math/Vector3.hpp>

#include <array>
#include <cmath>
#include <cstddef>

namespace Katz::Math
{
    // Column-major storage with column vectors: result = matrix * vector.
    // Camera space is right-handed and looks down -Z.
    // Projection matrices use a 0-to-1 depth range.
    class Matrix4 final
    {
    public:
        constexpr Matrix4() noexcept = default;

        [[nodiscard]] static constexpr Matrix4 Identity() noexcept
        {
            Matrix4 result;
            result(0U, 0U) = 1.0F;
            result(1U, 1U) = 1.0F;
            result(2U, 2U) = 1.0F;
            result(3U, 3U) = 1.0F;
            return result;
        }

        [[nodiscard]] static constexpr Matrix4 Translation(
            const Vector3& translation
        ) noexcept
        {
            Matrix4 result = Identity();
            result(0U, 3U) = translation.x;
            result(1U, 3U) = translation.y;
            result(2U, 3U) = translation.z;
            return result;
        }

        [[nodiscard]] static constexpr Matrix4 Scale(
            const Vector3& scale
        ) noexcept
        {
            Matrix4 result = Identity();
            result(0U, 0U) = scale.x;
            result(1U, 1U) = scale.y;
            result(2U, 2U) = scale.z;
            return result;
        }

        [[nodiscard]] static Matrix4 Rotation(
            const Quaternion& quaternion
        ) noexcept
        {
            const Quaternion q = quaternion.Normalized();

            const float xx = q.x * q.x;
            const float yy = q.y * q.y;
            const float zz = q.z * q.z;
            const float xy = q.x * q.y;
            const float xz = q.x * q.z;
            const float yz = q.y * q.z;
            const float wx = q.w * q.x;
            const float wy = q.w * q.y;
            const float wz = q.w * q.z;

            Matrix4 result = Identity();

            result(0U, 0U) = 1.0F - 2.0F * (yy + zz);
            result(0U, 1U) = 2.0F * (xy - wz);
            result(0U, 2U) = 2.0F * (xz + wy);

            result(1U, 0U) = 2.0F * (xy + wz);
            result(1U, 1U) = 1.0F - 2.0F * (xx + zz);
            result(1U, 2U) = 2.0F * (yz - wx);

            result(2U, 0U) = 2.0F * (xz - wy);
            result(2U, 1U) = 2.0F * (yz + wx);
            result(2U, 2U) = 1.0F - 2.0F * (xx + yy);

            return result;
        }

        // Right-handed perspective projection, depth range [0, 1].
        [[nodiscard]] static Matrix4 PerspectiveRH_ZO(
            float verticalFovRadians,
            float aspectRatio,
            float nearPlane,
            float farPlane
        ) noexcept
        {
            Matrix4 result;

            const float focalLength =
                1.0F / std::tan(verticalFovRadians * 0.5F);

            result(0U, 0U) = focalLength / aspectRatio;
            result(1U, 1U) = focalLength;
            result(2U, 2U) = farPlane / (nearPlane - farPlane);
            result(2U, 3U) =
                (farPlane * nearPlane) / (nearPlane - farPlane);
            result(3U, 2U) = -1.0F;

            return result;
        }

        // Right-handed orthographic projection, depth range [0, 1].
        [[nodiscard]] static Matrix4 OrthographicRH_ZO(
            float width,
            float height,
            float nearPlane,
            float farPlane
        ) noexcept
        {
            Matrix4 result = Identity();

            result(0U, 0U) = 2.0F / width;
            result(1U, 1U) = 2.0F / height;
            result(2U, 2U) = 1.0F / (nearPlane - farPlane);
            result(2U, 3U) = nearPlane / (nearPlane - farPlane);

            return result;
        }

        [[nodiscard]] constexpr float& operator()(
            std::size_t row,
            std::size_t column
        ) noexcept
        {
            return m_values[column * 4U + row];
        }

        [[nodiscard]] constexpr float operator()(
            std::size_t row,
            std::size_t column
        ) const noexcept
        {
            return m_values[column * 4U + row];
        }

        [[nodiscard]] constexpr const std::array<float, 16U>& Data()
            const noexcept
        {
            return m_values;
        }

        [[nodiscard]] constexpr Matrix4 operator*(
            const Matrix4& rhs
        ) const noexcept
        {
            Matrix4 result;

            for (std::size_t row = 0U; row < 4U; ++row)
            {
                for (std::size_t column = 0U; column < 4U; ++column)
                {
                    for (std::size_t inner = 0U; inner < 4U; ++inner)
                    {
                        result(row, column) +=
                            (*this)(row, inner) * rhs(inner, column);
                    }
                }
            }

            return result;
        }

        [[nodiscard]] constexpr Vector4 Transform(
            const Vector4& vector
        ) const noexcept
        {
            return {
                (*this)(0U, 0U) * vector.x +
                    (*this)(0U, 1U) * vector.y +
                    (*this)(0U, 2U) * vector.z +
                    (*this)(0U, 3U) * vector.w,

                (*this)(1U, 0U) * vector.x +
                    (*this)(1U, 1U) * vector.y +
                    (*this)(1U, 2U) * vector.z +
                    (*this)(1U, 3U) * vector.w,

                (*this)(2U, 0U) * vector.x +
                    (*this)(2U, 1U) * vector.y +
                    (*this)(2U, 2U) * vector.z +
                    (*this)(2U, 3U) * vector.w,

                (*this)(3U, 0U) * vector.x +
                    (*this)(3U, 1U) * vector.y +
                    (*this)(3U, 2U) * vector.z +
                    (*this)(3U, 3U) * vector.w
            };
        }

        [[nodiscard]] Vector3 TransformPoint(
            const Vector3& point
        ) const noexcept
        {
            const Vector4 result = Transform({
                point.x, point.y, point.z, 1.0F
            });

            if (std::isfinite(result.w) &&
                std::abs(result.w) > 1.0e-6F &&
                std::abs(result.w - 1.0F) > 1.0e-6F)
            {
                return {
                    result.x / result.w,
                    result.y / result.w,
                    result.z / result.w
                };
            }

            return {result.x, result.y, result.z};
        }

        [[nodiscard]] bool IsFinite() const noexcept
        {
            for (float value : m_values)
            {
                if (!std::isfinite(value))
                {
                    return false;
                }
            }

            return true;
        }

    private:
        std::array<float, 16U> m_values{};
    };
}
