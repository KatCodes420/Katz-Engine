#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanCommand.hpp>
#include <Katz/Render/VulkanImage.hpp>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns Vulkan images behind generation-checked RHI texture handles.
    // The VulkanContext must outlive this registry.
    class VulkanTextureRegistry final
    {
    public:
        VulkanTextureRegistry() noexcept = default;
        ~VulkanTextureRegistry();

        VulkanTextureRegistry(const VulkanTextureRegistry&) = delete;
        VulkanTextureRegistry& operator=(const VulkanTextureRegistry&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            std::uint64_t maximumTextureBytes,
            std::uint32_t maximumTextureDimension2D,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] TextureCreateResult CreateTexture(
            const TextureDesc& desc,
            std::span<const std::byte> initialData = {}
        );

        [[nodiscard]] TextureCreateResult RegisterExternalTexture(
            const TextureDesc& desc,
            VkImage externalImage,
            const VulkanImageDesc& imageDesc,
            VkImageLayout initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
        );

        [[nodiscard]] bool WriteTexture(
            TextureHandle handle,
            std::span<const std::byte> data,
            std::string& error
        );

        [[nodiscard]] bool ReadTexture(
            TextureHandle handle,
            std::span<std::byte> output,
            std::string& error
        );

        [[nodiscard]] bool DestroyTexture(
            TextureHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsTextureValid(
            TextureHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<TextureDesc> GetTextureDesc(
            TextureHandle handle
        ) const noexcept;

        [[nodiscard]] VulkanImage* GetNativeImage(
            TextureHandle handle
        ) noexcept;

        [[nodiscard]] const VulkanImage* GetNativeImage(
            TextureHandle handle
        ) const noexcept;

        [[nodiscard]] VkImageLayout GetCurrentLayout(
            TextureHandle handle
        ) const noexcept;

        [[nodiscard]] bool SetCurrentLayout(
            TextureHandle handle,
            VkImageLayout layout,
            std::string& error
        );

        // External owners (render targets and descriptor sets) use these
        // methods to prevent destruction of referenced textures.
        [[nodiscard]] bool AcquireReference(
            TextureHandle handle,
            std::string& error
        );

        [[nodiscard]] bool ReleaseReference(
            TextureHandle handle,
            std::string& error
        );

        [[nodiscard]] std::uint32_t GetReferenceCount(
            TextureHandle handle
        ) const noexcept;

        [[nodiscard]] std::size_t GetActiveTextureCount() const noexcept;

    private:
        struct TextureSlot final
        {
            std::uint32_t generation{1U};
            std::uint32_t referenceCount{0U};
            bool active{false};
            TextureDesc desc{};
            VulkanImage image;
            VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsHandleValid(
            TextureHandle handle
        ) const noexcept;

        [[nodiscard]] static bool GetTextureByteSize(
            const TextureDesc& desc,
            std::uint64_t& byteSize,
            VkFormat& format,
            VkImageAspectFlags& aspect,
            std::string& error
        );

        [[nodiscard]] bool UploadPixels(
            VulkanImage& image,
            VkImageLayout& currentLayout,
            std::span<const std::byte> pixels,
            std::string& error
        );

        VulkanContext* m_context{nullptr};

        std::uint64_t m_maximumTextureBytes{0U};
        std::uint32_t m_maximumTextureDimension2D{0U};

        VulkanCommandPool m_uploadCommandPool;
        std::vector<VkCommandBuffer> m_uploadCommandBuffers;
        VulkanFence m_uploadFence;

        bool m_uploadPending{false};

        std::vector<TextureSlot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
    };
}
