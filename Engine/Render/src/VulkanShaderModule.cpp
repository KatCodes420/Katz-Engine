#include <Katz/Render/VulkanShaderModule.hpp>

#include <string>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        constexpr std::uint32_t SpirvMagic = 0x07230203U;

        [[nodiscard]] std::string ShaderVkError(VkResult result)
        {
            return "vkCreateShaderModule failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }
    }

    VulkanShaderModule::~VulkanShaderModule()
    {
        Shutdown();
    }

    VulkanShaderModule::VulkanShaderModule(
        VulkanShaderModule&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanShaderModule& VulkanShaderModule::operator=(
        VulkanShaderModule&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanShaderModule::MoveFrom(
        VulkanShaderModule&& other
    ) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_module = std::exchange(other.m_module, VK_NULL_HANDLE);
    }

    bool VulkanShaderModule::Initialize(
        VulkanContext& context,
        std::span<const std::uint32_t> spirv,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan shader module is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a shader module from an uninitialized context.";
            return false;
        }

        if (spirv.size() < 5U || spirv.front() != SpirvMagic)
        {
            error = "Shader bytecode is not a valid SPIR-V module.";
            return false;
        }

        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = spirv.size_bytes();
        info.pCode = spirv.data();

        VkShaderModule module = VK_NULL_HANDLE;
        const VkResult result = vkCreateShaderModule(
            context.GetDevice(),
            &info,
            nullptr,
            &module
        );

        if (result != VK_SUCCESS)
        {
            error = ShaderVkError(result);
            return false;
        }

        m_context = &context;
        m_module = module;
        return true;
    }

    void VulkanShaderModule::Shutdown() noexcept
    {
        if (m_module != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyShaderModule(
                m_context->GetDevice(),
                m_module,
                nullptr
            );
        }

        m_context = nullptr;
        m_module = VK_NULL_HANDLE;
    }

    bool VulkanShaderModule::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_module != VK_NULL_HANDLE;
    }

    bool VulkanShaderModule::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return m_context == &context;
    }

    VkShaderModule VulkanShaderModule::GetHandle() const noexcept
    {
        return m_module;
    }
}
