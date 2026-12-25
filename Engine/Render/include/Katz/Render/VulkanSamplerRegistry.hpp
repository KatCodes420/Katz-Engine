#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanSampler.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns Vulkan samplers behind generation-checked RHI handles.
    // Descriptor sets can retain references to prevent premature destruction.
    class VulkanSamplerRegistry final
    {
    public:
        VulkanSamplerRegistry() noexcept = default;
        ~VulkanSamplerRegistry();

        VulkanSamplerRegistry(const VulkanSamplerRegistry&) = delete;
        VulkanSamplerRegistry& operator=(const VulkanSamplerRegistry&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            std::uint32_t maximumSamplerCount,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] SamplerCreateResult CreateSampler(
            const SamplerDesc& desc
        );

        [[nodiscard]] bool DestroySampler(
            SamplerHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsSamplerValid(
            SamplerHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<SamplerDesc> GetSamplerDesc(
            SamplerHandle handle
        ) const noexcept;

        [[nodiscard]] VulkanSampler* GetNativeSampler(
            SamplerHandle handle
        ) noexcept;

        [[nodiscard]] const VulkanSampler* GetNativeSampler(
            SamplerHandle handle
        ) const noexcept;

        [[nodiscard]] bool AcquireReference(
            SamplerHandle handle,
            std::string& error
        );

        [[nodiscard]] bool ReleaseReference(
            SamplerHandle handle,
            std::string& error
        );

        [[nodiscard]] std::uint32_t GetReferenceCount(
            SamplerHandle handle
        ) const noexcept;

        [[nodiscard]] std::size_t GetActiveSamplerCount() const noexcept;

    private:
        struct SamplerSlot final
        {
            std::uint32_t generation{1U};
            std::uint32_t referenceCount{0U};
            bool active{false};
            SamplerDesc desc{};
            VulkanSampler sampler;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsHandleValid(
            SamplerHandle handle
        ) const noexcept;

        VulkanContext* m_context{nullptr};
        std::uint32_t m_maximumSamplerCount{0U};

        std::vector<SamplerSlot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
    };
}
