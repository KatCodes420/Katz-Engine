#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanBufferRegistry.hpp>
#include <Katz/Render/VulkanDescriptor.hpp>
#include <Katz/Render/VulkanSamplerRegistry.hpp>
#include <Katz/Render/VulkanTextureRegistry.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Katz::Render
{
    class VulkanDescriptorRegistry final
    {
    public:
        VulkanDescriptorRegistry() noexcept = default;
        ~VulkanDescriptorRegistry();

        VulkanDescriptorRegistry(const VulkanDescriptorRegistry&) = delete;
        VulkanDescriptorRegistry& operator=(const VulkanDescriptorRegistry&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            VulkanBufferRegistry& buffers,
            VulkanTextureRegistry& textures,
            VulkanSamplerRegistry& samplers,
            std::uint32_t maximumLayoutCount,
            std::uint32_t maximumSetCount,
            std::uint32_t maximumBindingsPerSet,
            std::uint32_t maximumElementsPerSet,
            std::string& error
        );

        void Shutdown() noexcept;
        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] DescriptorSetLayoutCreateResult CreateDescriptorSetLayout(
            const DescriptorSetLayoutDesc& desc
        );

        [[nodiscard]] bool DestroyDescriptorSetLayout(
            DescriptorSetLayoutHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsDescriptorSetLayoutValid(
            DescriptorSetLayoutHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<DescriptorSetLayoutDesc>
        GetDescriptorSetLayoutDesc(
            DescriptorSetLayoutHandle handle
        ) const;

        [[nodiscard]] DescriptorSetCreateResult CreateDescriptorSet(
            DescriptorSetLayoutHandle layout
        );

        [[nodiscard]] bool DestroyDescriptorSet(
            DescriptorSetHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsDescriptorSetValid(
            DescriptorSetHandle handle
        ) const noexcept;

        [[nodiscard]] bool IsDescriptorSetComplete(
            DescriptorSetHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<DescriptorSetLayoutHandle>
        GetDescriptorSetLayout(
            DescriptorSetHandle handle
        ) const noexcept;

        [[nodiscard]] bool WriteDescriptorBuffer(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            BufferHandle buffer,
            std::uint64_t offset,
            std::uint64_t range,
            std::string& error
        );

        [[nodiscard]] bool WriteDescriptorTexture(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            TextureHandle texture,
            std::string& error
        );

        [[nodiscard]] bool WriteDescriptorSampler(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            SamplerHandle sampler,
            std::string& error
        );

        [[nodiscard]] bool AcquireLayoutReference(
            DescriptorSetLayoutHandle handle,
            std::string& error
        );

        [[nodiscard]] bool ReleaseLayoutReference(
            DescriptorSetLayoutHandle handle,
            std::string& error
        );

        [[nodiscard]] std::uint32_t GetLayoutReferenceCount(
            DescriptorSetLayoutHandle handle
        ) const noexcept;

        [[nodiscard]] const VulkanDescriptorSetLayout* GetNativeLayout(
            DescriptorSetLayoutHandle handle
        ) const noexcept;

        [[nodiscard]] const VulkanDescriptorSet* GetNativeSet(
            DescriptorSetHandle handle
        ) const noexcept;

        [[nodiscard]] std::size_t GetActiveLayoutCount() const noexcept;
        [[nodiscard]] std::size_t GetActiveSetCount() const noexcept;

    private:
        struct DescriptorElement final
        {
            std::uint32_t binding{0U};
            std::uint32_t arrayElement{0U};
            DescriptorResourceType resourceType{
                DescriptorResourceType::UniformBuffer
            };
            bool initialized{false};

            BufferHandle buffer{};
            TextureHandle texture{};
            SamplerHandle sampler{};

            std::uint64_t offset{0U};
            std::uint64_t range{0U};
        };

        struct LayoutSlot final
        {
            std::uint32_t generation{1U};
            std::uint32_t referenceCount{0U};
            bool active{false};
            DescriptorSetLayoutDesc desc;
            std::unique_ptr<VulkanDescriptorSetLayout> native;
        };

        struct SetSlot final
        {
            std::uint32_t generation{1U};
            bool active{false};
            DescriptorSetLayoutHandle layout{};
            std::vector<DescriptorElement> elements;
            std::unique_ptr<VulkanDescriptorPool> pool;
            VulkanDescriptorSet native;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsLayoutHandleValid(
            DescriptorSetLayoutHandle handle
        ) const noexcept;

        [[nodiscard]] bool IsSetHandleValid(
            DescriptorSetHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<std::size_t> FindElement(
            const SetSlot& slot,
            std::uint32_t binding,
            std::uint32_t arrayElement
        ) const noexcept;

        [[nodiscard]] bool ReleaseElementReference(
            const DescriptorElement& element,
            std::string& error
        );

        VulkanContext* m_context{nullptr};
        VulkanBufferRegistry* m_buffers{nullptr};
        VulkanTextureRegistry* m_textures{nullptr};
        VulkanSamplerRegistry* m_samplers{nullptr};

        std::uint32_t m_maximumLayoutCount{0U};
        std::uint32_t m_maximumSetCount{0U};
        std::uint32_t m_maximumBindingsPerSet{0U};
        std::uint32_t m_maximumElementsPerSet{0U};

        std::vector<LayoutSlot> m_layoutSlots;
        std::vector<std::uint32_t> m_freeLayoutSlots;

        std::vector<SetSlot> m_setSlots;
        std::vector<std::uint32_t> m_freeSetSlots;
    };
}
