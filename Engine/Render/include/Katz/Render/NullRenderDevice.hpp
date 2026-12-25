#pragma once

#include <Katz/Render/RenderDevice.hpp>

#include <cstdint>
#include <vector>

namespace Katz::Render
{
    class NullRenderDevice final : public IRenderDevice
    {
    public:
        NullRenderDevice() = default;
        ~NullRenderDevice() override;

        NullRenderDevice(const NullRenderDevice&) = delete;
        NullRenderDevice& operator=(const NullRenderDevice&) = delete;

        bool Initialize(
            const RenderDeviceDesc& desc,
            std::string& error
        ) override;

        void Shutdown() override;

        [[nodiscard]] bool IsInitialized() const noexcept override;

        [[nodiscard]] RenderBackend GetBackend() const noexcept override;

        bool BeginFrame(std::string& error) override;

        bool EndFrame(std::string& error) override;

        [[nodiscard]] std::uint64_t FrameIndex() const noexcept override;

        [[nodiscard]] BufferCreateResult CreateBuffer(
            const BufferDesc& desc,
            std::span<const std::byte> initialData = {}
        ) override;

        bool WriteBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            std::span<const std::byte> data,
            std::string& error
        ) override;

        bool DestroyBuffer(
            BufferHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsBufferValid(
            BufferHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<BufferDesc> GetBufferDesc(
            BufferHandle handle
        ) const noexcept override;

    private:
        struct BufferSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            BufferDesc desc{};
            std::vector<std::byte> data;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        void ReleaseBufferSlot(std::uint32_t index);

        [[nodiscard]] bool IsHandleValid(
            BufferHandle handle
        ) const noexcept;

        RenderDeviceDesc m_desc{};

        std::vector<BufferSlot> m_buffers;
        std::vector<std::uint32_t> m_freeSlots;

        bool m_initialized{false};
        bool m_frameActive{false};

        std::uint64_t m_frameIndex{0};
    };
}
