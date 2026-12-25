#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanShaderModule.hpp>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns Vulkan shader modules behind generation-checked RHI handles.
    // The VulkanContext must outlive this registry.
    class VulkanShaderRegistry final
    {
    public:
        VulkanShaderRegistry() noexcept = default;
        ~VulkanShaderRegistry();

        VulkanShaderRegistry(const VulkanShaderRegistry&) = delete;
        VulkanShaderRegistry& operator=(const VulkanShaderRegistry&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            std::uint64_t maximumShaderBytes,
            std::uint32_t maximumShaderCount,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] ShaderCreateResult CreateShader(
            const ShaderDesc& desc,
            std::span<const std::byte> bytecode
        );

        [[nodiscard]] bool DestroyShader(
            ShaderHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsShaderValid(
            ShaderHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<ShaderDesc> GetShaderDesc(
            ShaderHandle handle
        ) const noexcept;

        // Non-owning access for graphics pipeline creation.
        // The pointer remains valid until the registry is modified.
        [[nodiscard]] VulkanShaderModule* GetNativeShader(
            ShaderHandle handle
        ) noexcept;

        [[nodiscard]] const VulkanShaderModule* GetNativeShader(
            ShaderHandle handle
        ) const noexcept;

        // The returned view remains valid until this registry is modified.
        [[nodiscard]] std::span<const std::byte> GetShaderBytecode(
            ShaderHandle handle
        ) const noexcept;

        [[nodiscard]] std::size_t GetActiveShaderCount() const noexcept;

    private:
        struct ShaderSlot final
        {
            std::uint32_t generation{1U};
            bool active{false};
            ShaderDesc desc{};
            std::vector<std::byte> bytecode;
            VulkanShaderModule module;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsHandleValid(
            ShaderHandle handle
        ) const noexcept;

        VulkanContext* m_context{nullptr};
        std::uint64_t m_maximumShaderBytes{0U};
        std::uint32_t m_maximumShaderCount{0U};

        std::vector<ShaderSlot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
    };
}
