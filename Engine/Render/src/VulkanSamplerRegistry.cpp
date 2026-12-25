#include <Katz/Render/VulkanSamplerRegistry.hpp>

#include <algorithm>
#include <exception>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        bool ConvertFilter(
            SamplerFilter filter,
            VkFilter& output
        ) noexcept
        {
            switch (filter)
            {
            case SamplerFilter::Nearest:
                output = VK_FILTER_NEAREST;
                return true;
            case SamplerFilter::Linear:
                output = VK_FILTER_LINEAR;
                return true;
            }

            return false;
        }

        bool ConvertAddressMode(
            SamplerAddressMode mode,
            VkSamplerAddressMode& output
        ) noexcept
        {
            switch (mode)
            {
            case SamplerAddressMode::Repeat:
                output = VK_SAMPLER_ADDRESS_MODE_REPEAT;
                return true;
            case SamplerAddressMode::MirroredRepeat:
                output = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
                return true;
            case SamplerAddressMode::ClampToEdge:
                output = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                return true;
            case SamplerAddressMode::ClampToBorder:
                output = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
                return true;
            }

            return false;
        }
    }

    VulkanSamplerRegistry::~VulkanSamplerRegistry()
    {
        Shutdown();
    }

    bool VulkanSamplerRegistry::Initialize(
        VulkanContext& context,
        std::uint32_t maximumSamplerCount,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan sampler registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot initialize a sampler registry with an uninitialized Vulkan context.";
            return false;
        }

        m_context = &context;
        m_maximumSamplerCount = maximumSamplerCount;
        return true;
    }

    void VulkanSamplerRegistry::Shutdown() noexcept
    {
        for (SamplerSlot& slot : m_slots)
        {
            slot.sampler.Shutdown();
            slot.active = false;
            slot.referenceCount = 0U;
            slot.desc = {};
        }

        m_slots.clear();
        m_freeSlots.clear();

        m_context = nullptr;
        m_maximumSamplerCount = 0U;
    }

    bool VulkanSamplerRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr && m_context->IsInitialized();
    }

    std::uint32_t VulkanSamplerRegistry::NextGeneration(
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

    bool VulkanSamplerRegistry::IsHandleValid(
        SamplerHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_slots.size())
        {
            return false;
        }

        const SamplerSlot& slot = m_slots[handle.index];

        return slot.active &&
            slot.generation == handle.generation &&
            slot.sampler.IsInitialized();
    }

    SamplerCreateResult VulkanSamplerRegistry::CreateSampler(
        const SamplerDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan sampler registry is not initialized."};
        }

        VulkanSamplerDesc nativeDesc{};

        if (!ConvertFilter(desc.minFilter, nativeDesc.minFilter) ||
            !ConvertFilter(desc.magFilter, nativeDesc.magFilter))
        {
            return {{}, "Sampler contains an unsupported filter mode."};
        }

        if (!ConvertAddressMode(desc.addressU, nativeDesc.addressU) ||
            !ConvertAddressMode(desc.addressV, nativeDesc.addressV))
        {
            return {{}, "Sampler contains an unsupported address mode."};
        }

        nativeDesc.addressW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        nativeDesc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        nativeDesc.minLod = 0.0F;
        nativeDesc.maxLod = 0.0F;

        if (m_freeSlots.empty() &&
            m_maximumSamplerCount != 0U &&
            m_slots.size() >= static_cast<std::size_t>(m_maximumSamplerCount))
        {
            return {{}, "Configured Vulkan sampler capacity exhausted."};
        }

        if (m_freeSlots.empty() &&
            m_slots.size() >= static_cast<std::size_t>(SamplerHandle::InvalidIndex))
        {
            return {{}, "Vulkan sampler handle capacity exhausted."};
        }

        try
        {
            VulkanSampler sampler;
            std::string error;

            if (!sampler.Initialize(*m_context, nativeDesc, error))
            {
                return {{}, std::move(error)};
            }

            const bool reusingSlot = !m_freeSlots.empty();
            const std::uint32_t index = reusingSlot
                ? m_freeSlots.back()
                : static_cast<std::uint32_t>(m_slots.size());

            if (!reusingSlot)
            {
                m_slots.emplace_back();
            }

            SamplerSlot& slot = m_slots[index];
            slot.desc = desc;
            slot.referenceCount = 0U;
            slot.sampler = std::move(sampler);
            slot.active = true;

            if (reusingSlot)
            {
                m_freeSlots.pop_back();
            }

            return {
                SamplerHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Vulkan sampler creation failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanSamplerRegistry::DestroySampler(
        SamplerHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan sampler registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan sampler handle.";
            return false;
        }

        SamplerSlot& slot = m_slots[handle.index];

        if (slot.referenceCount != 0U)
        {
            error = "Cannot destroy a sampler while it is referenced by a descriptor set.";
            return false;
        }

        try
        {
            m_freeSlots.reserve(m_freeSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare sampler slot release: ") +
                exception.what();
            return false;
        }

        slot.sampler.Shutdown();
        slot.desc = {};
        slot.referenceCount = 0U;
        slot.active = false;
        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(handle.index);
        return true;
    }

    bool VulkanSamplerRegistry::IsSamplerValid(
        SamplerHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsHandleValid(handle);
    }

    std::optional<SamplerDesc> VulkanSamplerRegistry::GetSamplerDesc(
        SamplerHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_slots[handle.index].desc;
    }

    VulkanSampler* VulkanSamplerRegistry::GetNativeSampler(
        SamplerHandle handle
    ) noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].sampler;
    }

    const VulkanSampler* VulkanSamplerRegistry::GetNativeSampler(
        SamplerHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].sampler;
    }

    bool VulkanSamplerRegistry::AcquireReference(
        SamplerHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot reference an invalid or stale Vulkan sampler handle.";
            return false;
        }

        SamplerSlot& slot = m_slots[handle.index];

        if (slot.referenceCount == std::numeric_limits<std::uint32_t>::max())
        {
            error = "Vulkan sampler reference count capacity exhausted.";
            return false;
        }

        ++slot.referenceCount;
        return true;
    }

    bool VulkanSamplerRegistry::ReleaseReference(
        SamplerHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot release a reference to an invalid or stale Vulkan sampler.";
            return false;
        }

        SamplerSlot& slot = m_slots[handle.index];

        if (slot.referenceCount == 0U)
        {
            error = "Vulkan sampler has no external references to release.";
            return false;
        }

        --slot.referenceCount;
        return true;
    }

    std::uint32_t VulkanSamplerRegistry::GetReferenceCount(
        SamplerHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return 0U;
        }

        return m_slots[handle.index].referenceCount;
    }

    std::size_t VulkanSamplerRegistry::GetActiveSamplerCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_slots.begin(),
                m_slots.end(),
                [](const SamplerSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }
}
