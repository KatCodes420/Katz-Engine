#pragma once

#include <Katz/Math/Matrix4.hpp>

namespace Katz::Math
{
    struct Transform3D final
    {
        Vector3 position{};
        Quaternion rotation{};
        Vector3 scale{1.0F, 1.0F, 1.0F};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return IsFinite(position) &&
                   rotation.IsValid() &&
                   IsFinite(scale);
        }

        // Column-vector convention: model = T * R * S.
        [[nodiscard]] Matrix4 GetMatrix() const noexcept
        {
            return Matrix4::Translation(position) *
                   Matrix4::Rotation(rotation) *
                   Matrix4::Scale(scale);
        }
    };
}
