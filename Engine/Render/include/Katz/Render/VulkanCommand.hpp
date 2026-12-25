#pragma once

#include <Katz/Render/VulkanContext.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns command buffers allocated from one Vulkan command pool.
    // The VulkanContext must outlive this object.
    class VulkanCommandPool final
    {
    public:
        VulkanCommandPool() noexcept = default;
        ~VulkanCommandPool();

        VulkanCommandPool(const VulkanCommandPool&) = delete;
        VulkanCommandPool& operator=(const VulkanCommandPool&) = delete;

        VulkanCommandPool(VulkanCommandPool&& other) noexcept;
        VulkanCommandPool& operator=(VulkanCommandPool&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            VkCommandPoolCreateFlags flags,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] VkCommandPool GetHandle() const noexcept;

        // Allocated buffers remain owned by this pool and are freed when it
        // is destroyed. They must not be used after pool destruction.
        [[nodiscard]] bool AllocatePrimary(
            std::uint32_t count,
            std::vector<VkCommandBuffer>& output,
            std::string& error
        );

        [[nodiscard]] bool Begin(
            VkCommandBuffer commandBuffer,
            VkCommandBufferUsageFlags usage,
            std::string& error
        ) const;

        [[nodiscard]] bool End(
            VkCommandBuffer commandBuffer,
            std::string& error
        ) const;

        [[nodiscard]] bool ResetCommandBuffer(
            VkCommandBuffer commandBuffer,
            VkCommandBufferResetFlags flags,
            std::string& error
        ) const;

        // All command buffers must no longer be pending when the pool resets.
        [[nodiscard]] bool Reset(
            VkCommandPoolResetFlags flags,
            std::string& error
        ) const;

    private:
        void MoveFrom(VulkanCommandPool&& other) noexcept;

        [[nodiscard]] bool Owns(VkCommandBuffer commandBuffer) const noexcept;

        VulkanContext* m_context{nullptr};
        VkCommandPool m_pool{VK_NULL_HANDLE};
        VkCommandPoolCreateFlags m_flags{0U};
        std::vector<VkCommandBuffer> m_commandBuffers;
    };

    // Owns one Vulkan fence. The context must outlive this object.
    class VulkanFence final
    {
    public:
        VulkanFence() noexcept = default;
        ~VulkanFence();

        VulkanFence(const VulkanFence&) = delete;
        VulkanFence& operator=(const VulkanFence&) = delete;

        VulkanFence(VulkanFence&& other) noexcept;
        VulkanFence& operator=(VulkanFence&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            bool signaled,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] VkFence GetHandle() const noexcept;

        [[nodiscard]] bool Wait(
            std::uint64_t timeoutNanoseconds,
            std::string& error
        ) const;

        [[nodiscard]] bool Reset(std::string& error) const;

        // Returns false on query errors; signaled is set to the fence state
        // when the query succeeds.
        [[nodiscard]] bool IsSignaled(
            bool& signaled,
            std::string& error
        ) const;

    private:
        void MoveFrom(VulkanFence&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkFence m_fence{VK_NULL_HANDLE};
    };

    // Owns one binary Vulkan semaphore. The context must outlive this object.
    class VulkanSemaphore final
    {
    public:
        VulkanSemaphore() noexcept = default;
        ~VulkanSemaphore();

        VulkanSemaphore(const VulkanSemaphore&) = delete;
        VulkanSemaphore& operator=(const VulkanSemaphore&) = delete;

        VulkanSemaphore(VulkanSemaphore&& other) noexcept;
        VulkanSemaphore& operator=(VulkanSemaphore&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] VkSemaphore GetHandle() const noexcept;

    private:
        void MoveFrom(VulkanSemaphore&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkSemaphore m_semaphore{VK_NULL_HANDLE};
    };
}
