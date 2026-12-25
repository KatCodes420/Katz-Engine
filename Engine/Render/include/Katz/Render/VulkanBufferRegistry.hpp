#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanBuffer.hpp>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns Vulkan buffers behind generation-checked RHI handles.
    // The VulkanContext must outlive this registry.
    class VulkanBufferRegistry final
    {
    public:
        VulkanBufferRegistry() noexcept = default;
        ~VulkanBufferRegistry();

        VulkanBufferRegistry(const VulkanBufferRegistry&) = delete;
        VulkanBufferRegistry& operator=(const VulkanBufferRegistry&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            std::uint64_t maximumBufferBytes,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] BufferCreateResult CreateBuffer(
            const BufferDesc& desc,
            std::span<const std::byte> initialData = {}
        );

        [[nodiscard]] bool WriteBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            std::span<const std::byte> data,
            std::string& error
        );

        [[nodiscard]] bool DestroyBuffer(
            BufferHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsBufferValid(
            BufferHandle handle
        ) const noexcept;

        [[nodiscard]] bool AcquireReference(
            BufferHandle handle,
            std::string& error
        );

        [[nodiscard]] bool ReleaseReference(
            BufferHandle handle,
            std::string& error
        );

        [[nodiscard]] std::uint32_t GetReferenceCount(
            BufferHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<BufferDesc> GetBufferDesc(
            BufferHandle handle
        ) const noexcept;

        // Non-owning access for other Vulkan backend components.
        // The pointer remains valid until the registry is modified.
        [[nodiscard]] VulkanBuffer* GetNativeBuffer(
            BufferHandle handle
        ) noexcept;

        [[nodiscard]] const VulkanBuffer* GetNativeBuffer(
            BufferHandle handle
        ) const noexcept;

        [[nodiscard]] std::size_t GetActiveBufferCount() const noexcept;

    private:
        struct BufferSlot final
        {
            std::uint32_t generation{1U};
            bool active{false};
            std::uint32_t referenceCount{0U};
            BufferDesc desc{};
            VulkanBuffer buffer;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsHandleValid(
            BufferHandle handle
        ) const noexcept;

        VulkanContext* m_context{nullptr};
        std::uint64_t m_maximumBufferBytes{0U};

        std::vector<BufferSlot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
    };
}
