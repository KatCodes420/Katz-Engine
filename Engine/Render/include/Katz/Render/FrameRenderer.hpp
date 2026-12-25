#pragma once

#include <Katz/Math/Camera.hpp>
#include <Katz/Render/RenderUniforms.hpp>
#include <Katz/Render/Scene.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace Katz::Render
{
    struct FrameRenderDesc final
    {
        RenderTargetHandle renderTarget{};

        RenderViewport viewport{};
        ScissorRect scissor{};

        ClearColorValue colorClearValue{};
        float depthClearValue{1.0F};

        bool clearColorEnabled{true};
        bool clearDepthEnabled{false};

        bool useCurrentBackbuffer{false};
    };

    // Coordinates one frame. All resources are borrowed, not owned.
    class FrameRenderer final
    {
    public:
        [[nodiscard]] static std::optional<FrameRenderer> Create(
            IRenderDevice& device,
            BufferHandle cameraUniformBuffer,
            std::uint64_t cameraUniformBufferOffset,
            std::string& error
        );

        [[nodiscard]] bool IsValid() const;

        // Returns false with an empty error when the device is suspended.
        // The caller can query IsFrameSuspended() and retry on a later frame.
        [[nodiscard]] bool Render(
            const Scene& scene,
            const Math::Camera& camera,
            const FrameRenderDesc& desc,
            std::string& error
        ) const;

    private:
        IRenderDevice* m_device{nullptr};
        BufferHandle m_cameraUniformBuffer{};
        std::uint64_t m_cameraUniformBufferOffset{0U};
    };
}
