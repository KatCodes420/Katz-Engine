#include <Katz/Render/VulkanTextureRegistry.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <exception>
#include <limits>
#include <utility>

namespace Katz::Render
{
    VulkanTextureRegistry::~VulkanTextureRegistry()
    {
        Shutdown();
    }

    bool VulkanTextureRegistry::Initialize(
        VulkanContext& context,
        std::uint64_t maximumTextureBytes,
        std::uint32_t maximumTextureDimension2D,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan texture registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot initialize a texture registry with an uninitialized Vulkan context.";
            return false;
        }

        m_context = &context;
        m_maximumTextureBytes = maximumTextureBytes;
        m_maximumTextureDimension2D = maximumTextureDimension2D;

        if (!m_uploadCommandPool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT |
                VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_uploadCommandPool.AllocatePrimary(
            1U,
            m_uploadCommandBuffers,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_uploadFence.Initialize(context, true, error))
        {
            Shutdown();
            return false;
        }

        return true;
    }

    void VulkanTextureRegistry::Shutdown() noexcept
    {
        if (m_context != nullptr && m_context->IsInitialized())
        {
            std::string ignoredError;
            (void)m_context->WaitGraphicsQueueIdle(ignoredError);
        }

        m_uploadPending = false;

        for (TextureSlot& slot : m_slots)
        {
            slot.image.Shutdown();
            slot.active = false;
            slot.referenceCount = 0U;
            slot.desc = {};
            slot.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        }

        m_slots.clear();
        m_freeSlots.clear();

        m_uploadCommandPool.Shutdown();
        m_uploadCommandBuffers.clear();
        m_uploadFence.Shutdown();

        m_context = nullptr;
        m_maximumTextureBytes = 0U;
        m_maximumTextureDimension2D = 0U;
    }

    bool VulkanTextureRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_uploadCommandPool.IsInitialized() &&
            m_uploadCommandBuffers.size() == 1U &&
            m_uploadFence.IsInitialized();
    }

    std::uint32_t VulkanTextureRegistry::NextGeneration(
        std::uint32_t generation
    ) noexcept
    {
        ++generation;

        if (generation == 0U)
        {
            generation = 1U;
        }

        return generation;
    }

    bool VulkanTextureRegistry::IsHandleValid(
        TextureHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_slots.size())
        {
            return false;
        }

        const TextureSlot& slot = m_slots[handle.index];

        return slot.active &&
            slot.generation == handle.generation &&
            slot.image.IsInitialized();
    }

    bool VulkanTextureRegistry::GetTextureByteSize(
        const TextureDesc& desc,
        std::uint64_t& byteSize,
        VkFormat& format,
        VkImageAspectFlags& aspect,
        std::string& error
    )
    {
        error.clear();
        byteSize = 0U;
        format = VK_FORMAT_UNDEFINED;
        aspect = 0U;

        std::uint32_t bytesPerPixel = 0U;

        switch (desc.format)
        {
        case TextureFormat::R8_UNorm:
            format = VK_FORMAT_R8_UNORM;
            aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            bytesPerPixel = 1U;
            break;

        case TextureFormat::RG8_UNorm:
            format = VK_FORMAT_R8G8_UNORM;
            aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            bytesPerPixel = 2U;
            break;

        case TextureFormat::RGBA8_UNorm:
            format = VK_FORMAT_R8G8B8A8_UNORM;
            aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            bytesPerPixel = 4U;
            break;

        case TextureFormat::BGRA8_UNorm:
            format = VK_FORMAT_B8G8R8A8_UNORM;
            aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            bytesPerPixel = 4U;
            break;

        case TextureFormat::RGBA8_SRGB:
            format = VK_FORMAT_R8G8B8A8_SRGB;
            aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            bytesPerPixel = 4U;
            break;

        case TextureFormat::BGRA8_SRGB:
            format = VK_FORMAT_B8G8R8A8_SRGB;
            aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            bytesPerPixel = 4U;
            break;

        case TextureFormat::Depth32_Float:
            format = VK_FORMAT_D32_SFLOAT;
            aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
            bytesPerPixel = 4U;
            break;

        default:
            error = "Unsupported Vulkan texture format.";
            return false;
        }

        if (desc.width == 0U || desc.height == 0U)
        {
            error = "Texture dimensions must be greater than zero.";
            return false;
        }

        constexpr std::uint64_t maxValue =
            std::numeric_limits<std::uint64_t>::max();

        const std::uint64_t width = desc.width;
        const std::uint64_t height = desc.height;

        if (width > maxValue / height)
        {
            error = "Texture pixel count exceeds the size limit.";
            return false;
        }

        const std::uint64_t pixelCount = width * height;

        if (pixelCount > maxValue / bytesPerPixel)
        {
            error = "Texture byte size exceeds the size limit.";
            return false;
        }

        byteSize = pixelCount * bytesPerPixel;

        if (byteSize > static_cast<std::uint64_t>(
            std::numeric_limits<std::size_t>::max()))
        {
            error = "Texture exceeds the platform memory size limit.";
            return false;
        }

        return true;
    }

    bool VulkanTextureRegistry::UploadPixels(
        VulkanImage& image,
        VkImageLayout& currentLayout,
        std::span<const std::byte> pixels,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan texture registry is not initialized.";
            return false;
        }

        if (pixels.empty())
        {
            error = "Texture upload data cannot be empty.";
            return false;
        }

        VulkanBuffer stagingBuffer;

        VulkanBufferDesc stagingDesc{};
        stagingDesc.size = static_cast<VkDeviceSize>(pixels.size());
        stagingDesc.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        stagingDesc.requiredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        stagingDesc.preferredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

        if (!stagingBuffer.Initialize(*m_context, stagingDesc, error))
        {
            return false;
        }

        if (!stagingBuffer.Write(0U, pixels, error))
        {
            return false;
        }

        if (m_uploadPending)
        {
            if (!m_uploadFence.Wait(
                std::numeric_limits<std::uint64_t>::max(),
                error
            ))
            {
                return false;
            }

            m_uploadPending = false;
        }

        if (!m_uploadCommandPool.Reset(0U, error))
        {
            return false;
        }

        const VkCommandBuffer commandBuffer =
            m_uploadCommandBuffers.front();

        if (!m_uploadCommandPool.Begin(
            commandBuffer,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ))
        {
            return false;
        }

        const auto resetRecordingCommands = [&]()
        {
            std::string ignoredError;
            (void)m_uploadCommandPool.Reset(0U, ignoredError);
        };

        if (!image.RecordLayoutTransition(
            commandBuffer,
            currentLayout,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            error
        ))
        {
            resetRecordingCommands();
            return false;
        }

        if (!image.RecordCopyFromBuffer(
            commandBuffer,
            stagingBuffer,
            0U,
            error
        ))
        {
            resetRecordingCommands();
            return false;
        }

        const VkImageLayout finalLayout =
            image.GetAspect() == VK_IMAGE_ASPECT_DEPTH_BIT
                ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        if (!image.RecordLayoutTransition(
            commandBuffer,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            finalLayout,
            error
        ))
        {
            resetRecordingCommands();
            return false;
        }

        if (!m_uploadCommandPool.End(commandBuffer, error))
        {
            resetRecordingCommands();
            return false;
        }

        if (!m_uploadFence.Reset(error))
        {
            resetRecordingCommands();
            return false;
        }

        const std::array<VkCommandBuffer, 1U> commandBuffers{
            commandBuffer
        };

        if (!m_context->Submit(
            commandBuffers,
            std::span<const VkSemaphore>{},
            std::span<const VkPipelineStageFlags>{},
            std::span<const VkSemaphore>{},
            m_uploadFence.GetHandle(),
            error
        ))
        {
            const std::string submitError = error;

            m_uploadFence.Shutdown();

            std::string recoveryError;
            const bool fenceRecovered =
                m_uploadFence.Initialize(*m_context, true, recoveryError);

            std::string resetError;
            const bool poolRecovered =
                m_uploadCommandPool.Reset(0U, resetError);

            error = submitError;

            if (!fenceRecovered)
            {
                error += " Upload fence recovery failed: " + recoveryError;
            }

            if (!poolRecovered)
            {
                error += " Upload command pool recovery failed: " + resetError;
            }

            return false;
        }

        m_uploadPending = true;

        if (!m_uploadFence.Wait(
            std::numeric_limits<std::uint64_t>::max(),
            error
        ))
        {
            std::string idleError;

            if (m_context->WaitGraphicsQueueIdle(idleError))
            {
                m_uploadPending = false;
                error.clear();
            }
            else
            {
                error += " Upload queue recovery failed: " + idleError;
                return false;
            }
        }

        m_uploadPending = false;
        currentLayout = finalLayout;

        return true;
    }

    TextureCreateResult VulkanTextureRegistry::CreateTexture(
        const TextureDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan texture registry is not initialized."};
        }

        std::uint64_t byteSize = 0U;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageAspectFlags aspect = 0U;
        std::string error;

        if (!GetTextureByteSize(desc, byteSize, format, aspect, error))
        {
            return {{}, std::move(error)};
        }

        if (m_maximumTextureDimension2D != 0U &&
            (desc.width > m_maximumTextureDimension2D ||
             desc.height > m_maximumTextureDimension2D))
        {
            return {{}, "Texture exceeds the configured dimension limit."};
        }

        if (m_maximumTextureBytes != 0U &&
            byteSize > m_maximumTextureBytes)
        {
            return {{}, "Texture exceeds the configured device byte limit."};
        }

        if (initialData.size() > static_cast<std::size_t>(byteSize))
        {
            return {{}, "Initial texture data exceeds texture capacity."};
        }

        if (m_freeSlots.empty() &&
            m_slots.size() >=
                static_cast<std::size_t>(TextureHandle::InvalidIndex))
        {
            return {{}, "Vulkan texture handle capacity exhausted."};
        }

        try
        {
            // Match Null backend semantics: unspecified initial bytes are zero.
            std::vector<std::byte> pixels(
                static_cast<std::size_t>(byteSize),
                std::byte{0}
            );

            std::copy(
                initialData.begin(),
                initialData.end(),
                pixels.begin()
            );

            const bool isDepth = aspect == VK_IMAGE_ASPECT_DEPTH_BIT;

            VulkanImageDesc imageDesc{};
            imageDesc.extent = {desc.width, desc.height, 1U};
            imageDesc.format = format;
            imageDesc.aspect = aspect;
            imageDesc.usage =
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                VK_IMAGE_USAGE_SAMPLED_BIT;

            if (isDepth)
            {
                imageDesc.usage |=
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            }
            else
            {
                VkFormatProperties formatProperties{};
                vkGetPhysicalDeviceFormatProperties(
                    m_context->GetPhysicalDevice(),
                    format,
                    &formatProperties
                );

                if ((formatProperties.optimalTilingFeatures &
                    VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) != 0U)
                {
                    imageDesc.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
                }
            }
            imageDesc.requiredMemoryProperties =
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
            imageDesc.preferredMemoryProperties =
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

            VulkanImage image;

            if (!image.Initialize(*m_context, imageDesc, error))
            {
                return {{}, std::move(error)};
            }

            VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;

            if (!UploadPixels(image, layout, pixels, error))
            {
                return {{}, std::move(error)};
            }

            std::uint32_t index = TextureHandle::InvalidIndex;

            if (!m_freeSlots.empty())
            {
                index = m_freeSlots.back();
                m_freeSlots.pop_back();
            }
            else
            {
                index = static_cast<std::uint32_t>(m_slots.size());
                m_slots.emplace_back();
            }

            TextureSlot& slot = m_slots[index];
            slot.desc = desc;
            slot.image = std::move(image);
            slot.layout = layout;
            slot.referenceCount = 0U;
            slot.active = true;

            return {
                TextureHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Vulkan texture creation failed: ") +
                    exception.what()
            };
        }
    }

    TextureCreateResult VulkanTextureRegistry::RegisterExternalTexture(
        const TextureDesc& desc,
        VkImage externalImage,
        const VulkanImageDesc& imageDesc,
        VkImageLayout initialLayout
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan texture registry is not initialized."};
        }

        if (externalImage == VK_NULL_HANDLE)
        {
            return {{}, "Cannot register a null external Vulkan image."};
        }

        std::uint64_t byteSize = 0U;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageAspectFlags aspect = 0U;
        std::string error;

        if (!GetTextureByteSize(desc, byteSize, format, aspect, error))
        {
            return {{}, std::move(error)};
        }

        if (m_maximumTextureDimension2D != 0U &&
            (desc.width > m_maximumTextureDimension2D ||
             desc.height > m_maximumTextureDimension2D))
        {
            return {{}, "External texture exceeds the configured dimension limit."};
        }

        if (m_maximumTextureBytes != 0U &&
            byteSize > m_maximumTextureBytes)
        {
            return {{}, "External texture exceeds the configured device byte limit."};
        }

        if (aspect != VK_IMAGE_ASPECT_COLOR_BIT)
        {
            return {{}, "External texture registration only supports color images."};
        }

        if (imageDesc.extent.width != desc.width ||
            imageDesc.extent.height != desc.height ||
            imageDesc.extent.depth != 1U)
        {
            return {{}, "External image extent does not match the texture description."};
        }

        if (imageDesc.format != format)
        {
            return {{}, "External image format does not match the texture description."};
        }

        if (imageDesc.aspect != aspect)
        {
            return {{}, "External image aspect does not match the texture format."};
        }

        if ((imageDesc.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0U)
        {
            return {{}, "External image must support color attachment usage."};
        }

        if (m_freeSlots.empty() &&
            m_slots.size() >=
                static_cast<std::size_t>(TextureHandle::InvalidIndex))
        {
            return {{}, "Vulkan texture handle capacity exhausted."};
        }

        try
        {
            VulkanImage image;

            if (!image.InitializeExternal(
                *m_context,
                externalImage,
                imageDesc,
                error
            ))
            {
                return {{}, std::move(error)};
            }

            std::uint32_t index = TextureHandle::InvalidIndex;

            if (!m_freeSlots.empty())
            {
                index = m_freeSlots.back();
                m_freeSlots.pop_back();
            }
            else
            {
                index = static_cast<std::uint32_t>(m_slots.size());
                m_slots.emplace_back();
            }

            TextureSlot& slot = m_slots[index];
            slot.desc = desc;
            slot.image = std::move(image);
            slot.layout = initialLayout;
            slot.referenceCount = 0U;
            slot.active = true;

            return {
                TextureHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("External Vulkan texture registration failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanTextureRegistry::WriteTexture(
        TextureHandle handle,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan texture registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan texture handle.";
            return false;
        }

        TextureSlot& slot = m_slots[handle.index];

        std::uint64_t expectedSize = 0U;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageAspectFlags aspect = 0U;

        if (!GetTextureByteSize(
            slot.desc,
            expectedSize,
            format,
            aspect,
            error
        ))
        {
            return false;
        }

        if (data.size() != static_cast<std::size_t>(expectedSize))
        {
            error = "Texture update must provide exactly the texture data size.";
            return false;
        }

        return UploadPixels(slot.image, slot.layout, data, error);
    }

    bool VulkanTextureRegistry::ReadTexture(
        TextureHandle handle,
        std::span<std::byte> output,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan texture registry is not initialized.";
            return false;
        }

        if (!IsTextureValid(handle))
        {
            error = "Invalid or stale Vulkan texture handle.";
            return false;
        }

        TextureSlot& slot = m_slots[handle.index];

        std::uint64_t byteSize = 0U;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageAspectFlags aspect = 0U;

        if (!GetTextureByteSize(
            slot.desc,
            byteSize,
            format,
            aspect,
            error
        ))
        {
            return false;
        }

        if (format == VK_FORMAT_UNDEFINED ||
            aspect != VK_IMAGE_ASPECT_COLOR_BIT ||
            slot.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        {
            error =
                "Vulkan readback currently supports shader-readable color textures only.";
            return false;
        }

        if (byteSize > std::numeric_limits<std::size_t>::max() ||
            output.size() != static_cast<std::size_t>(byteSize))
        {
            error = "Texture readback output must match the exact texture data size.";
            return false;
        }

        VulkanBufferDesc readbackDesc{};
        readbackDesc.size = static_cast<VkDeviceSize>(byteSize);
        readbackDesc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        readbackDesc.requiredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        readbackDesc.preferredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
            VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

        VulkanBuffer readbackBuffer;

        if (!readbackBuffer.Initialize(
            *m_context,
            readbackDesc,
            error
        ))
        {
            return false;
        }

        if (m_uploadPending)
        {
            if (!m_uploadFence.Wait(
                std::numeric_limits<std::uint64_t>::max(),
                error
            ))
            {
                return false;
            }

            m_uploadPending = false;
        }

        if (!m_uploadCommandPool.Reset(0U, error))
        {
            return false;
        }

        const VkCommandBuffer commandBuffer =
            m_uploadCommandBuffers.front();

        if (!m_uploadCommandPool.Begin(
            commandBuffer,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ))
        {
            return false;
        }

        const auto resetRecordingCommands = [&]()
        {
            std::string ignoredError;
            (void)m_uploadCommandPool.Reset(0U, ignoredError);
        };

        if (!slot.image.RecordLayoutTransition(
            commandBuffer,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            error
        ))
        {
            resetRecordingCommands();
            return false;
        }

        if (!slot.image.RecordCopyToBuffer(
            commandBuffer,
            readbackBuffer,
            0U,
            error
        ))
        {
            resetRecordingCommands();
            return false;
        }

        VkBufferMemoryBarrier hostReadBarrier{};
        hostReadBarrier.sType =
            VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        hostReadBarrier.srcAccessMask =
            VK_ACCESS_TRANSFER_WRITE_BIT;
        hostReadBarrier.dstAccessMask =
            VK_ACCESS_HOST_READ_BIT;
        hostReadBarrier.srcQueueFamilyIndex =
            VK_QUEUE_FAMILY_IGNORED;
        hostReadBarrier.dstQueueFamilyIndex =
            VK_QUEUE_FAMILY_IGNORED;
        hostReadBarrier.buffer = readbackBuffer.GetHandle();
        hostReadBarrier.offset = 0U;
        hostReadBarrier.size = VK_WHOLE_SIZE;

        vkCmdPipelineBarrier(
            commandBuffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_HOST_BIT,
            0U,
            0U,
            nullptr,
            1U,
            &hostReadBarrier,
            0U,
            nullptr
        );

        if (!slot.image.RecordLayoutTransition(
            commandBuffer,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            error
        ))
        {
            resetRecordingCommands();
            return false;
        }

        if (!m_uploadCommandPool.End(commandBuffer, error))
        {
            resetRecordingCommands();
            return false;
        }

        if (!m_uploadFence.Reset(error))
        {
            resetRecordingCommands();
            return false;
        }

        const std::array<VkCommandBuffer, 1U> commandBuffers{
            commandBuffer
        };

        if (!m_context->Submit(
            commandBuffers,
            std::span<const VkSemaphore>{},
            std::span<const VkPipelineStageFlags>{},
            std::span<const VkSemaphore>{},
            m_uploadFence.GetHandle(),
            error
        ))
        {
            const std::string submitError = error;

            m_uploadFence.Shutdown();

            std::string recoveryError;
            const bool fenceRecovered =
                m_uploadFence.Initialize(
                    *m_context,
                    true,
                    recoveryError
                );

            std::string resetError;
            const bool poolRecovered =
                m_uploadCommandPool.Reset(0U, resetError);

            error = submitError;

            if (!fenceRecovered)
            {
                error += " Readback fence recovery failed: " +
                    recoveryError;
            }

            if (!poolRecovered)
            {
                error += " Readback command pool recovery failed: " +
                    resetError;
            }

            return false;
        }

        m_uploadPending = true;

        if (!m_uploadFence.Wait(
            std::numeric_limits<std::uint64_t>::max(),
            error
        ))
        {
            const std::string waitError = error;
            std::string idleError;

            if (!m_context->WaitGraphicsQueueIdle(idleError))
            {
                error = waitError +
                    " Readback queue recovery failed: " + idleError;
                return false;
            }

            m_uploadPending = false;
            m_uploadFence.Shutdown();

            std::string recoveryError;
            if (!m_uploadFence.Initialize(
                *m_context,
                true,
                recoveryError
            ))
            {
                error = waitError +
                    " Readback fence recovery failed: " + recoveryError;
                return false;
            }
        }
        else
        {
            m_uploadPending = false;
        }

        return readbackBuffer.Read(0U, output, error);
    }

    bool VulkanTextureRegistry::DestroyTexture(
        TextureHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan texture registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan texture handle.";
            return false;
        }

        TextureSlot& slot = m_slots[handle.index];

        if (slot.referenceCount != 0U)
        {
            error = "Cannot destroy a texture while it is referenced by another resource.";
            return false;
        }

        try
        {
            m_freeSlots.reserve(m_freeSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare texture slot release: ") +
                exception.what();
            return false;
        }

        slot.image.Shutdown();
        slot.desc = {};
        slot.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        slot.active = false;
        slot.referenceCount = 0U;
        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(handle.index);

        return true;
    }

    bool VulkanTextureRegistry::IsTextureValid(
        TextureHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsHandleValid(handle);
    }

    std::optional<TextureDesc> VulkanTextureRegistry::GetTextureDesc(
        TextureHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_slots[handle.index].desc;
    }

    VulkanImage* VulkanTextureRegistry::GetNativeImage(
        TextureHandle handle
    ) noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].image;
    }

    const VulkanImage* VulkanTextureRegistry::GetNativeImage(
        TextureHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].image;
    }

    VkImageLayout VulkanTextureRegistry::GetCurrentLayout(
        TextureHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return VK_IMAGE_LAYOUT_UNDEFINED;
        }

        return m_slots[handle.index].layout;
    }

    bool VulkanTextureRegistry::SetCurrentLayout(
        TextureHandle handle,
        VkImageLayout layout,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot update the layout of an invalid or stale Vulkan texture handle.";
            return false;
        }

        m_slots[handle.index].layout = layout;
        return true;
    }

    bool VulkanTextureRegistry::AcquireReference(
        TextureHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot reference an invalid or stale Vulkan texture handle.";
            return false;
        }

        TextureSlot& slot = m_slots[handle.index];

        if (slot.referenceCount == std::numeric_limits<std::uint32_t>::max())
        {
            error = "Vulkan texture reference count capacity exhausted.";
            return false;
        }

        ++slot.referenceCount;
        return true;
    }

    bool VulkanTextureRegistry::ReleaseReference(
        TextureHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot release a reference to an invalid or stale Vulkan texture.";
            return false;
        }

        TextureSlot& slot = m_slots[handle.index];

        if (slot.referenceCount == 0U)
        {
            error = "Vulkan texture has no external references to release.";
            return false;
        }

        --slot.referenceCount;
        return true;
    }

    std::uint32_t VulkanTextureRegistry::GetReferenceCount(
        TextureHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return 0U;
        }

        return m_slots[handle.index].referenceCount;
    }

    std::size_t VulkanTextureRegistry::GetActiveTextureCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_slots.begin(),
                m_slots.end(),
                [](const TextureSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }
}
