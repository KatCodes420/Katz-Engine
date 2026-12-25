#include <Katz/Render/VulkanCommand.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <string>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string CommandVkError(
            const char* operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool GetIndexTypeInfo(
            IndexType type,
            VkIndexType& vkType,
            VkDeviceSize& byteSize
        ) noexcept
        {
            switch (type)
            {
            case IndexType::UInt16:
                vkType = VK_INDEX_TYPE_UINT16;
                byteSize = sizeof(std::uint16_t);
                return true;

            case IndexType::UInt32:
                vkType = VK_INDEX_TYPE_UINT32;
                byteSize = sizeof(std::uint32_t);
                return true;
            }

            return false;
        }
    }

    // VulkanCommandPool

    VulkanCommandPool::~VulkanCommandPool()
    {
        Shutdown();
    }

    VulkanCommandPool::VulkanCommandPool(
        VulkanCommandPool&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanCommandPool& VulkanCommandPool::operator=(
        VulkanCommandPool&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanCommandPool::MoveFrom(
        VulkanCommandPool&& other
    ) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_pool = std::exchange(other.m_pool, VK_NULL_HANDLE);
        m_flags = std::exchange(other.m_flags, 0U);
        m_commandBuffers = std::move(other.m_commandBuffers);
        other.m_commandBuffers.clear();

        m_commandBufferStates = std::move(other.m_commandBufferStates);
        other.m_commandBufferStates.clear();
    }

    bool VulkanCommandPool::Initialize(
        VulkanContext& context,
        VkCommandPoolCreateFlags flags,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan command pool is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a command pool from an uninitialized context.";
            return false;
        }

        VkCommandPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        info.flags = flags;
        info.queueFamilyIndex = context.GetGraphicsQueueFamilyIndex();

        VkCommandPool pool = VK_NULL_HANDLE;
        const VkResult result = vkCreateCommandPool(
            context.GetDevice(),
            &info,
            nullptr,
            &pool
        );

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkCreateCommandPool", result);
            return false;
        }

        m_context = &context;
        m_pool = pool;
        m_flags = flags;

        return true;
    }

    void VulkanCommandPool::Shutdown() noexcept
    {
        if (m_pool != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyCommandPool(
                m_context->GetDevice(),
                m_pool,
                nullptr
            );
        }

        m_pool = VK_NULL_HANDLE;
        m_context = nullptr;
        m_flags = 0U;
        m_commandBuffers.clear();
        m_commandBufferStates.clear();
    }

    bool VulkanCommandPool::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_pool != VK_NULL_HANDLE;
    }

    VkCommandPool VulkanCommandPool::GetHandle() const noexcept
    {
        return m_pool;
    }

    bool VulkanCommandPool::AllocatePrimary(
        std::uint32_t count,
        std::vector<VkCommandBuffer>& output,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot allocate command buffers from an uninitialized pool.";
            return false;
        }

        if (count == 0U)
        {
            error = "Command buffer allocation count must be greater than zero.";
            return false;
        }

        if (static_cast<std::size_t>(count) >
            std::numeric_limits<std::size_t>::max() -
                m_commandBuffers.size())
        {
            error = "Command buffer allocation count exceeds container capacity.";
            return false;
        }

        std::vector<VkCommandBuffer> buffers;

        try
        {
            buffers.resize(count, VK_NULL_HANDLE);

            // Reserve tracking storage before allocating Vulkan handles so
            // bookkeeping cannot fail after a successful Vulkan allocation.
            m_commandBuffers.reserve(
                m_commandBuffers.size() + static_cast<std::size_t>(count)
            );

            m_commandBufferStates.reserve(
                m_commandBufferStates.size() + static_cast<std::size_t>(count)
            );
        }
        catch (const std::exception& exception)
        {
            error = "Failed to prepare command buffer allocation: ";
            error += exception.what();
            return false;
        }

        VkCommandBufferAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        info.commandPool = m_pool;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        info.commandBufferCount = count;

        const VkResult result = vkAllocateCommandBuffers(
            m_context->GetDevice(),
            &info,
            buffers.data()
        );

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkAllocateCommandBuffers", result);
            return false;
        }

        m_commandBuffers.insert(
            m_commandBuffers.end(),
            buffers.begin(),
            buffers.end()
        );

        for (VkCommandBuffer buffer : buffers)
        {
            m_commandBufferStates.push_back(CommandBufferState{buffer});
        }

        output = std::move(buffers);
        return true;
    }

    bool VulkanCommandPool::Owns(
        VkCommandBuffer commandBuffer
    ) const noexcept
    {
        return commandBuffer != VK_NULL_HANDLE &&
            std::find(
                m_commandBuffers.begin(),
                m_commandBuffers.end(),
                commandBuffer
            ) != m_commandBuffers.end();
    }

    VulkanCommandPool::CommandBufferState* VulkanCommandPool::FindState(
        VkCommandBuffer commandBuffer
    ) noexcept
    {
        const auto iterator = std::find_if(
            m_commandBufferStates.begin(),
            m_commandBufferStates.end(),
            [commandBuffer](const CommandBufferState& state)
            {
                return state.commandBuffer == commandBuffer;
            }
        );

        return iterator == m_commandBufferStates.end()
            ? nullptr
            : &(*iterator);
    }

    const VulkanCommandPool::CommandBufferState*
    VulkanCommandPool::FindState(
        VkCommandBuffer commandBuffer
    ) const noexcept
    {
        const auto iterator = std::find_if(
            m_commandBufferStates.begin(),
            m_commandBufferStates.end(),
            [commandBuffer](const CommandBufferState& state)
            {
                return state.commandBuffer == commandBuffer;
            }
        );

        return iterator == m_commandBufferStates.end()
            ? nullptr
            : &(*iterator);
    }

    bool VulkanCommandPool::Begin(
        VkCommandBuffer commandBuffer,
        VkCommandBufferUsageFlags usage,
        std::string& error
    )
    {
        error.clear();

        CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr)
        {
            error = "Command buffer is invalid or does not belong to this pool.";
            return false;
        }

        if (state->recording)
        {
            error = "Command buffer is already recording.";
            return false;
        }

        VkCommandBufferBeginInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        info.flags = usage;

        const VkResult result = vkBeginCommandBuffer(commandBuffer, &info);

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkBeginCommandBuffer", result);
            return false;
        }

        *state = {};
        state->commandBuffer = commandBuffer;
        state->recording = true;

        return true;
    }

    bool VulkanCommandPool::End(
        VkCommandBuffer commandBuffer,
        std::string& error
    )
    {
        error.clear();

        CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr || !state->recording)
        {
            error = "Command buffer is not recording or does not belong to this pool.";
            return false;
        }

        const VkResult result = vkEndCommandBuffer(commandBuffer);

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkEndCommandBuffer", result);
            return false;
        }

        state->recording = false;
        return true;
    }

    bool VulkanCommandPool::ResetCommandBuffer(
        VkCommandBuffer commandBuffer,
        VkCommandBufferResetFlags flags,
        std::string& error
    )
    {
        error.clear();

        CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr)
        {
            error = "Command buffer is invalid or does not belong to this pool.";
            return false;
        }

        if ((m_flags & VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT) == 0U)
        {
            error = "Command pool was not created with individual command buffer reset enabled.";
            return false;
        }

        const VkResult result = vkResetCommandBuffer(commandBuffer, flags);

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkResetCommandBuffer", result);
            return false;
        }

        *state = {};
        state->commandBuffer = commandBuffer;

        return true;
    }

    bool VulkanCommandPool::Reset(
        VkCommandPoolResetFlags flags,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot reset an uninitialized command pool.";
            return false;
        }

        const VkResult result = vkResetCommandPool(
            m_context->GetDevice(),
            m_pool,
            flags
        );

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkResetCommandPool", result);
            return false;
        }

        for (CommandBufferState& state : m_commandBufferStates)
        {
            const VkCommandBuffer handle = state.commandBuffer;
            state = {};
            state.commandBuffer = handle;
        }

        return true;
    }

    bool VulkanCommandPool::BindVertexBuffer(
        VkCommandBuffer commandBuffer,
        const VulkanBuffer& buffer,
        VkDeviceSize offset,
        std::string& error
    )
    {
        error.clear();

        CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr || !state->recording)
        {
            error = "Vertex buffer binding requires a recording command buffer owned by this pool.";
            return false;
        }

        if (!buffer.IsInitialized() || !buffer.IsCompatibleWith(*m_context))
        {
            error = "Vertex buffer must be initialized and belong to the same Vulkan context.";
            return false;
        }

        if ((buffer.GetUsage() & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) == 0U)
        {
            error = "Bound buffer does not have vertex buffer usage.";
            return false;
        }

        if (offset >= buffer.GetSize())
        {
            error = "Vertex buffer offset must be inside the buffer.";
            return false;
        }

        const VkBuffer handle = buffer.GetHandle();

        vkCmdBindVertexBuffers(
            commandBuffer,
            0U,
            1U,
            &handle,
            &offset
        );

        state->vertexBufferBound = true;
        state->vertexBufferSize = buffer.GetSize();
        state->vertexBufferOffset = offset;

        return true;
    }

    bool VulkanCommandPool::BindIndexBuffer(
        VkCommandBuffer commandBuffer,
        const VulkanBuffer& buffer,
        VkDeviceSize offset,
        IndexType indexType,
        std::string& error
    )
    {
        error.clear();

        CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr || !state->recording)
        {
            error = "Index buffer binding requires a recording command buffer owned by this pool.";
            return false;
        }

        if (!buffer.IsInitialized() || !buffer.IsCompatibleWith(*m_context))
        {
            error = "Index buffer must be initialized and belong to the same Vulkan context.";
            return false;
        }

        if ((buffer.GetUsage() & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) == 0U)
        {
            error = "Bound buffer does not have index buffer usage.";
            return false;
        }

        VkIndexType vkIndexType = VK_INDEX_TYPE_UINT16;
        VkDeviceSize indexSize = 0U;

        if (!GetIndexTypeInfo(indexType, vkIndexType, indexSize))
        {
            error = "Unsupported index type.";
            return false;
        }

        if (offset >= buffer.GetSize())
        {
            error = "Index buffer offset must be inside the buffer.";
            return false;
        }

        if ((offset % indexSize) != 0U)
        {
            error = "Index buffer offset is not aligned to the index type.";
            return false;
        }

        vkCmdBindIndexBuffer(
            commandBuffer,
            buffer.GetHandle(),
            offset,
            vkIndexType
        );

        state->indexBufferBound = true;
        state->indexBufferSize = buffer.GetSize();
        state->indexBufferOffset = offset;
        state->indexType = vkIndexType;

        return true;
    }

    bool VulkanCommandPool::Draw(
        VkCommandBuffer commandBuffer,
        std::uint32_t vertexCount,
        std::uint32_t instanceCount,
        std::uint32_t firstVertex,
        std::uint32_t firstInstance,
        std::string& error
    )
    {
        error.clear();

        const CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr || !state->recording)
        {
            error = "Draw requires a recording command buffer owned by this pool.";
            return false;
        }

        if (vertexCount == 0U || instanceCount == 0U)
        {
            error = "Draw vertex and instance counts must be greater than zero.";
            return false;
        }

        if (!state->vertexBufferBound)
        {
            error = "Draw requires a bound vertex buffer.";
            return false;
        }

        constexpr std::uint32_t maxValue =
            std::numeric_limits<std::uint32_t>::max();

        if (firstVertex > maxValue - vertexCount ||
            firstInstance > maxValue - instanceCount)
        {
            error = "Draw range exceeds the supported integer range.";
            return false;
        }

        vkCmdDraw(
            commandBuffer,
            vertexCount,
            instanceCount,
            firstVertex,
            firstInstance
        );

        return true;
    }

    bool VulkanCommandPool::DrawIndexed(
        VkCommandBuffer commandBuffer,
        std::uint32_t indexCount,
        std::uint32_t instanceCount,
        std::uint32_t firstIndex,
        std::int32_t vertexOffset,
        std::uint32_t firstInstance,
        std::string& error
    )
    {
        error.clear();

        const CommandBufferState* state = FindState(commandBuffer);

        if (!IsInitialized() || state == nullptr || !state->recording)
        {
            error = "Indexed draw requires a recording command buffer owned by this pool.";
            return false;
        }

        if (indexCount == 0U || instanceCount == 0U)
        {
            error = "Indexed draw index and instance counts must be greater than zero.";
            return false;
        }

        if (!state->vertexBufferBound || !state->indexBufferBound)
        {
            error = "Indexed draw requires bound vertex and index buffers.";
            return false;
        }

        const VkDeviceSize indexSize =
            state->indexType == VK_INDEX_TYPE_UINT16
                ? sizeof(std::uint16_t)
                : sizeof(std::uint32_t);

        const VkDeviceSize availableBytes =
            state->indexBufferSize - state->indexBufferOffset;

        if (static_cast<VkDeviceSize>(firstIndex) >
            availableBytes / indexSize)
        {
            error = "Indexed draw start exceeds index buffer capacity.";
            return false;
        }

        const VkDeviceSize firstIndexBytes =
            static_cast<VkDeviceSize>(firstIndex) * indexSize;

        const VkDeviceSize remainingBytes =
            availableBytes - firstIndexBytes;

        if (static_cast<VkDeviceSize>(indexCount) >
            remainingBytes / indexSize)
        {
            error = "Indexed draw exceeds index buffer capacity.";
            return false;
        }

        constexpr std::uint32_t maxValue =
            std::numeric_limits<std::uint32_t>::max();

        if (firstIndex > maxValue - indexCount ||
            firstInstance > maxValue - instanceCount)
        {
            error = "Indexed draw range exceeds the supported integer range.";
            return false;
        }

        vkCmdDrawIndexed(
            commandBuffer,
            indexCount,
            instanceCount,
            firstIndex,
            vertexOffset,
            firstInstance
        );

        return true;
    }

    // VulkanFence

    VulkanFence::~VulkanFence()
    {
        Shutdown();
    }

    VulkanFence::VulkanFence(VulkanFence&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanFence& VulkanFence::operator=(VulkanFence&& other) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanFence::MoveFrom(VulkanFence&& other) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_fence = std::exchange(other.m_fence, VK_NULL_HANDLE);
    }

    bool VulkanFence::Initialize(
        VulkanContext& context,
        bool signaled,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan fence is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a fence from an uninitialized context.";
            return false;
        }

        VkFenceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        info.flags = signaled
            ? static_cast<VkFenceCreateFlags>(VK_FENCE_CREATE_SIGNALED_BIT)
            : VkFenceCreateFlags{0U};

        VkFence fence = VK_NULL_HANDLE;
        const VkResult result = vkCreateFence(
            context.GetDevice(),
            &info,
            nullptr,
            &fence
        );

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkCreateFence", result);
            return false;
        }

        m_context = &context;
        m_fence = fence;
        return true;
    }

    void VulkanFence::Shutdown() noexcept
    {
        if (m_fence != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyFence(
                m_context->GetDevice(),
                m_fence,
                nullptr
            );
        }

        m_fence = VK_NULL_HANDLE;
        m_context = nullptr;
    }

    bool VulkanFence::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_fence != VK_NULL_HANDLE;
    }

    VkFence VulkanFence::GetHandle() const noexcept
    {
        return m_fence;
    }

    bool VulkanFence::Wait(
        std::uint64_t timeoutNanoseconds,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot wait on an uninitialized Vulkan fence.";
            return false;
        }

        const VkResult result = vkWaitForFences(
            m_context->GetDevice(),
            1U,
            &m_fence,
            VK_TRUE,
            timeoutNanoseconds
        );

        if (result == VK_TIMEOUT)
        {
            error = "Timed out while waiting for a Vulkan fence.";
            return false;
        }

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkWaitForFences", result);
            return false;
        }

        return true;
    }

    bool VulkanFence::Reset(std::string& error) const
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot reset an uninitialized Vulkan fence.";
            return false;
        }

        const VkResult result = vkResetFences(
            m_context->GetDevice(),
            1U,
            &m_fence
        );

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkResetFences", result);
            return false;
        }

        return true;
    }

    bool VulkanFence::IsSignaled(
        bool& signaled,
        std::string& error
    ) const
    {
        error.clear();
        signaled = false;

        if (!IsInitialized())
        {
            error = "Cannot query an uninitialized Vulkan fence.";
            return false;
        }

        const VkResult result = vkGetFenceStatus(
            m_context->GetDevice(),
            m_fence
        );

        if (result == VK_NOT_READY)
        {
            return true;
        }

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkGetFenceStatus", result);
            return false;
        }

        signaled = true;
        return true;
    }

    // VulkanSemaphore

    VulkanSemaphore::~VulkanSemaphore()
    {
        Shutdown();
    }

    VulkanSemaphore::VulkanSemaphore(
        VulkanSemaphore&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanSemaphore& VulkanSemaphore::operator=(
        VulkanSemaphore&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanSemaphore::MoveFrom(
        VulkanSemaphore&& other
    ) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_semaphore = std::exchange(other.m_semaphore, VK_NULL_HANDLE);
    }

    bool VulkanSemaphore::Initialize(
        VulkanContext& context,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan semaphore is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a semaphore from an uninitialized context.";
            return false;
        }

        VkSemaphoreCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkSemaphore semaphore = VK_NULL_HANDLE;
        const VkResult result = vkCreateSemaphore(
            context.GetDevice(),
            &info,
            nullptr,
            &semaphore
        );

        if (result != VK_SUCCESS)
        {
            error = CommandVkError("vkCreateSemaphore", result);
            return false;
        }

        m_context = &context;
        m_semaphore = semaphore;
        return true;
    }

    void VulkanSemaphore::Shutdown() noexcept
    {
        if (m_semaphore != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroySemaphore(
                m_context->GetDevice(),
                m_semaphore,
                nullptr
            );
        }

        m_semaphore = VK_NULL_HANDLE;
        m_context = nullptr;
    }

    bool VulkanSemaphore::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_semaphore != VK_NULL_HANDLE;
    }

    VkSemaphore VulkanSemaphore::GetHandle() const noexcept
    {
        return m_semaphore;
    }
}
