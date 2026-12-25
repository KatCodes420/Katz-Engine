#include <Katz/Render/VulkanShaderRegistry.hpp>

#include <algorithm>
#include <cstring>
#include <exception>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        bool IsSupportedShaderStage(ShaderStage stage) noexcept
        {
            switch (stage)
            {
            case ShaderStage::Vertex:
            case ShaderStage::Fragment:
            case ShaderStage::Compute:
                return true;
            }

            return false;
        }
    }

    VulkanShaderRegistry::~VulkanShaderRegistry()
    {
        Shutdown();
    }

    bool VulkanShaderRegistry::Initialize(
        VulkanContext& context,
        std::uint64_t maximumShaderBytes,
        std::uint32_t maximumShaderCount,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan shader registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot initialize a shader registry with an uninitialized Vulkan context.";
            return false;
        }

        m_context = &context;
        m_maximumShaderBytes = maximumShaderBytes;
        m_maximumShaderCount = maximumShaderCount;

        return true;
    }

    void VulkanShaderRegistry::Shutdown() noexcept
    {
        for (ShaderSlot& slot : m_slots)
        {
            slot.module.Shutdown();
            slot.active = false;
            slot.desc = {};
            slot.bytecode.clear();
        }

        m_slots.clear();
        m_freeSlots.clear();

        m_context = nullptr;
        m_maximumShaderBytes = 0U;
        m_maximumShaderCount = 0U;
    }

    bool VulkanShaderRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr && m_context->IsInitialized();
    }

    std::uint32_t VulkanShaderRegistry::NextGeneration(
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

    bool VulkanShaderRegistry::IsHandleValid(
        ShaderHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_slots.size())
        {
            return false;
        }

        const ShaderSlot& slot = m_slots[handle.index];

        return slot.active &&
            slot.generation == handle.generation &&
            slot.module.IsInitialized();
    }

    ShaderCreateResult VulkanShaderRegistry::CreateShader(
        const ShaderDesc& desc,
        std::span<const std::byte> bytecode
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan shader registry is not initialized."};
        }

        if (!IsSupportedShaderStage(desc.stage))
        {
            return {{}, "Unsupported Vulkan shader stage."};
        }

        if (desc.binaryFormat != ShaderBinaryFormat::SPIRV)
        {
            return {
                {},
                "Vulkan shader registry currently supports SPIR-V only."
            };
        }

        if (desc.entryPoint.empty())
        {
            return {{}, "Shader entry point cannot be empty."};
        }

        if (bytecode.empty())
        {
            return {{}, "Shader bytecode cannot be empty."};
        }

        if (bytecode.size() % sizeof(std::uint32_t) != 0U)
        {
            return {
                {},
                "SPIR-V bytecode size must be a multiple of four bytes."
            };
        }

        if (m_maximumShaderBytes != 0U &&
            static_cast<std::uint64_t>(bytecode.size()) >
                m_maximumShaderBytes)
        {
            return {
                {},
                "Shader exceeds the configured binary size limit."
            };
        }

        if (m_freeSlots.empty() &&
            m_maximumShaderCount != 0U &&
            m_slots.size() >=
                static_cast<std::size_t>(m_maximumShaderCount))
        {
            return {{}, "Configured Vulkan shader capacity exhausted."};
        }

        if (m_freeSlots.empty() &&
            m_slots.size() >=
                static_cast<std::size_t>(ShaderHandle::InvalidIndex))
        {
            return {{}, "Vulkan shader handle capacity exhausted."};
        }

        try
        {
            // Retain the original bytes so graphics pipelines can snapshot
            // their shader inputs independently of shader-handle lifetime.
            std::vector<std::byte> storedBytecode(
                bytecode.begin(),
                bytecode.end()
            );

            // Copy to aligned storage before interpreting bytecode as SPIR-V.
            std::vector<std::uint32_t> words(
                bytecode.size() / sizeof(std::uint32_t)
            );

            std::memcpy(
                words.data(),
                bytecode.data(),
                bytecode.size()
            );

            ShaderDesc storedDesc = desc;

            VulkanShaderModule module;

            std::string error;

            if (!module.Initialize(*m_context, words, error))
            {
                return {{}, std::move(error)};
            }

            std::uint32_t index = ShaderHandle::InvalidIndex;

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

            ShaderSlot& slot = m_slots[index];

            slot.desc = std::move(storedDesc);
            slot.bytecode = std::move(storedBytecode);
            slot.module = std::move(module);
            slot.active = true;

            return {
                ShaderHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Vulkan shader creation failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanShaderRegistry::DestroyShader(
        ShaderHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan shader registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan shader handle.";
            return false;
        }

        // Reserve before releasing the Vulkan module.
        try
        {
            m_freeSlots.reserve(m_freeSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare shader slot release: ") +
                exception.what();
            return false;
        }

        ShaderSlot& slot = m_slots[handle.index];

        slot.module.Shutdown();
        slot.desc = {};
        slot.bytecode.clear();
        slot.active = false;
        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(handle.index);

        return true;
    }

    bool VulkanShaderRegistry::IsShaderValid(
        ShaderHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsHandleValid(handle);
    }

    std::optional<ShaderDesc> VulkanShaderRegistry::GetShaderDesc(
        ShaderHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_slots[handle.index].desc;
    }

    VulkanShaderModule* VulkanShaderRegistry::GetNativeShader(
        ShaderHandle handle
    ) noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].module;
    }

    const VulkanShaderModule* VulkanShaderRegistry::GetNativeShader(
        ShaderHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].module;
    }

    std::span<const std::byte> VulkanShaderRegistry::GetShaderBytecode(
        ShaderHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return {};
        }

        return m_slots[handle.index].bytecode;
    }

    std::size_t VulkanShaderRegistry::GetActiveShaderCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_slots.begin(),
                m_slots.end(),
                [](const ShaderSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }
}
