#include <Katz/Render/VulkanPipelineLayout.hpp>

#include <algorithm>
#include <limits>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        constexpr VkShaderStageFlags SupportedPushConstantStages =
            VK_SHADER_STAGE_VERTEX_BIT |
            VK_SHADER_STAGE_FRAGMENT_BIT |
            VK_SHADER_STAGE_COMPUTE_BIT;

        bool ValidatePushConstantRanges(
            const VulkanContext& context,
            const std::vector<VkPushConstantRange>& ranges,
            std::string& error
        )
        {
            const std::uint32_t maxSize =
                context.GetPhysicalDeviceProperties().limits.maxPushConstantsSize;

            for (std::size_t i = 0; i < ranges.size(); ++i)
            {
                const VkPushConstantRange& range = ranges[i];

                if (range.stageFlags == 0U ||
                    (range.stageFlags & ~SupportedPushConstantStages) != 0U)
                {
                    error = "Push constant range contains unsupported or empty shader stage flags.";
                    return false;
                }

                if (range.size == 0U)
                {
                    error = "Push constant range size must be greater than zero.";
                    return false;
                }

                if ((range.offset % 4U) != 0U || (range.size % 4U) != 0U)
                {
                    error = "Push constant range offset and size must be multiples of four bytes.";
                    return false;
                }

                if (range.offset > maxSize || range.size > maxSize - range.offset)
                {
                    error = "Push constant range exceeds maxPushConstantsSize.";
                    return false;
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    const VkPushConstantRange& previous = ranges[j];

                    const std::uint64_t rangeEnd =
                        static_cast<std::uint64_t>(range.offset) + range.size;

                    const std::uint64_t previousEnd =
                        static_cast<std::uint64_t>(previous.offset) + previous.size;

                    const bool overlaps =
                        static_cast<std::uint64_t>(range.offset) < previousEnd &&
                        static_cast<std::uint64_t>(previous.offset) < rangeEnd;

                    const bool sharesStages =
                        (range.stageFlags & previous.stageFlags) != 0U;

                    if (overlaps && sharesStages)
                    {
                        error = "Push constant ranges overlap for one or more shader stages.";
                        return false;
                    }
                }
            }

            return true;
        }
    }

    VulkanPipelineLayout::~VulkanPipelineLayout()
    {
        Shutdown();
    }

    VulkanPipelineLayout::VulkanPipelineLayout(
        VulkanPipelineLayout&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanPipelineLayout& VulkanPipelineLayout::operator=(
        VulkanPipelineLayout&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    bool VulkanPipelineLayout::Initialize(
        VulkanContext& context,
        const VulkanPipelineLayoutDesc& desc,
        std::string& error
    )
    {
        if (IsInitialized())
        {
            error = "Vulkan pipeline layout is already initialized.";
            return false;
        }

        if (!context.IsInitialized())
        {
            error = "Cannot create a pipeline layout with an uninitialized Vulkan context.";
            return false;
        }

        const VkPhysicalDeviceLimits& limits =
            context.GetPhysicalDeviceProperties().limits;

        if (desc.setLayouts.size() > limits.maxBoundDescriptorSets)
        {
            error = "Pipeline layout contains more descriptor set layouts than the device supports.";
            return false;
        }

        std::vector<VkDescriptorSetLayout> nativeLayouts;
        nativeLayouts.reserve(desc.setLayouts.size());

        for (const VulkanDescriptorSetLayout* layout : desc.setLayouts)
        {
            if (layout == nullptr || !layout->IsInitialized())
            {
                error = "Pipeline layout contains a null or uninitialized descriptor set layout.";
                return false;
            }

            if (!layout->IsCompatibleWith(context))
            {
                error = "All descriptor set layouts must belong to the same Vulkan context.";
                return false;
            }

            nativeLayouts.push_back(layout->GetHandle());
        }

        if (!ValidatePushConstantRanges(context, desc.pushConstantRanges, error))
        {
            return false;
        }

        VkPipelineLayoutCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        createInfo.setLayoutCount =
            static_cast<std::uint32_t>(nativeLayouts.size());
        createInfo.pSetLayouts =
            nativeLayouts.empty() ? nullptr : nativeLayouts.data();
        createInfo.pushConstantRangeCount =
            static_cast<std::uint32_t>(desc.pushConstantRanges.size());
        createInfo.pPushConstantRanges =
            desc.pushConstantRanges.empty()
                ? nullptr
                : desc.pushConstantRanges.data();

        VkPipelineLayout layout = VK_NULL_HANDLE;

        const VkResult result = vkCreatePipelineLayout(
            context.GetDevice(),
            &createInfo,
            nullptr,
            &layout
        );

        if (result != VK_SUCCESS)
        {
            error = "vkCreatePipelineLayout failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
            return false;
        }

        m_context = &context;
        m_layout = layout;
        m_setLayouts = desc.setLayouts;
        m_pushConstantRanges = desc.pushConstantRanges;

        return true;
    }

    void VulkanPipelineLayout::Shutdown() noexcept
    {
        if (m_context != nullptr &&
            m_layout != VK_NULL_HANDLE &&
            m_context->GetDevice() != VK_NULL_HANDLE)
        {
            vkDestroyPipelineLayout(
                m_context->GetDevice(),
                m_layout,
                nullptr
            );
        }

        m_context = nullptr;
        m_layout = VK_NULL_HANDLE;
        m_setLayouts.clear();
        m_pushConstantRanges.clear();
    }

    bool VulkanPipelineLayout::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_layout != VK_NULL_HANDLE;
    }

    bool VulkanPipelineLayout::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return IsInitialized() && m_context == &context;
    }

    VkPipelineLayout VulkanPipelineLayout::GetHandle() const noexcept
    {
        return m_layout;
    }

    std::uint32_t VulkanPipelineLayout::GetSetLayoutCount() const noexcept
    {
        return static_cast<std::uint32_t>(m_setLayouts.size());
    }

    std::uint32_t VulkanPipelineLayout::GetPushConstantRangeCount() const noexcept
    {
        return static_cast<std::uint32_t>(m_pushConstantRanges.size());
    }

    void VulkanPipelineLayout::MoveFrom(
        VulkanPipelineLayout&& other
    ) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_layout = std::exchange(other.m_layout, VK_NULL_HANDLE);

        m_setLayouts = std::move(other.m_setLayouts);
        m_pushConstantRanges = std::move(other.m_pushConstantRanges);

        other.m_setLayouts.clear();
        other.m_pushConstantRanges.clear();
    }
}
