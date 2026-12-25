#include <Katz/Render/NullRenderDevice.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <stdexcept>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        bool IsValidSamplerFilter(SamplerFilter filter) noexcept
        {
            switch (filter)
            {
                case SamplerFilter::Nearest:
                case SamplerFilter::Linear:
                    return true;
            }

            return false;
        }

        bool IsValidSamplerAddressMode(
            SamplerAddressMode mode
        ) noexcept
        {
            switch (mode)
            {
                case SamplerAddressMode::Repeat:
                case SamplerAddressMode::MirroredRepeat:
                case SamplerAddressMode::ClampToEdge:
                case SamplerAddressMode::ClampToBorder:
                    return true;
            }

            return false;
        }

        std::uint32_t GetBytesPerPixel(TextureFormat format) noexcept
        {
            switch (format)
            {
                case TextureFormat::R8_UNorm:
                    return 1U;

                case TextureFormat::RG8_UNorm:
                    return 2U;

                case TextureFormat::RGBA8_UNorm:
                case TextureFormat::BGRA8_UNorm:
                    return 4U;
            }

            return 0U;
        }
    }
    NullRenderDevice::~NullRenderDevice()
    {
        Shutdown();
    }

    std::uint32_t NullRenderDevice::NextGeneration(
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

    bool NullRenderDevice::Initialize(
        const RenderDeviceDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (m_initialized)
        {
            error = "Render device is already initialized.";
            return false;
        }

        if (desc.applicationName.empty())
        {
            error = "Render device application name cannot be empty.";
            return false;
        }

        m_desc = desc;
        m_frameIndex = 0U;
        m_frameActive = false;
        m_initialized = true;

        return true;
    }

    void NullRenderDevice::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        m_frameActive = false;

        for (std::size_t index = 0;
             index < m_buffers.size();
             ++index)
        {
            if (m_buffers[index].active)
            {
                ReleaseBufferSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_textures.size();
             ++index)
        {
            if (m_textures[index].active)
            {
                ReleaseTextureSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_samplers.size();
             ++index)
        {
            if (m_samplers[index].active)
            {
                ReleaseSamplerSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        m_initialized = false;
        m_frameIndex = 0U;
    }

    bool NullRenderDevice::IsInitialized() const noexcept
    {
        return m_initialized;
    }

    RenderBackend NullRenderDevice::GetBackend() const noexcept
    {
        return RenderBackend::Null;
    }

    bool NullRenderDevice::BeginFrame(std::string& error)
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Cannot begin a frame before initialization.";
            return false;
        }

        if (m_frameActive)
        {
            error = "A render frame is already active.";
            return false;
        }

        m_frameActive = true;
        ++m_frameIndex;

        return true;
    }

    bool NullRenderDevice::EndFrame(std::string& error)
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Cannot end a frame before initialization.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "No render frame is currently active.";
            return false;
        }

        m_frameActive = false;

        return true;
    }

    std::uint64_t NullRenderDevice::FrameIndex() const noexcept
    {
        return m_frameIndex;
    }

    bool NullRenderDevice::IsHandleValid(
        BufferHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_buffers.size())
        {
            return false;
        }

        const BufferSlot& slot = m_buffers[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsSamplerHandleValid(
        SamplerHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_samplers.size())
        {
            return false;
        }

        const SamplerSlot& slot = m_samplers[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsTextureHandleValid(
        TextureHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_textures.size())
        {
            return false;
        }

        const TextureSlot& slot = m_textures[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    BufferCreateResult NullRenderDevice::CreateBuffer(
        const BufferDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (desc.sizeBytes == 0U)
        {
            return {{}, "Buffer size must be greater than zero."};
        }

        if (desc.sizeBytes >
            static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max()
            ))
        {
            return {{}, "Buffer size exceeds the platform size limit."};
        }

        if (m_desc.maximumBufferBytes != 0U &&
            desc.sizeBytes > m_desc.maximumBufferBytes)
        {
            return {{}, "Buffer exceeds the configured device limit."};
        }

        if (initialData.size() > desc.sizeBytes)
        {
            return {{}, "Initial buffer data exceeds buffer capacity."};
        }

        try
        {
            std::vector<std::byte> storage(
                static_cast<std::size_t>(desc.sizeBytes),
                std::byte{0}
            );

            std::copy(
                initialData.begin(),
                initialData.end(),
                storage.begin()
            );

            std::uint32_t index = BufferHandle::InvalidIndex;

            if (!m_freeSlots.empty())
            {
                index = m_freeSlots.back();
                m_freeSlots.pop_back();
            }
            else
            {
                if (m_buffers.size() >=
                    static_cast<std::size_t>(
                        BufferHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render buffer handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_buffers.size());
                m_buffers.emplace_back();
            }

            BufferSlot& slot = m_buffers[index];

            slot.desc = desc;
            slot.data = std::move(storage);
            slot.active = true;

            return {
                BufferHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Buffer creation failed: ") + exception.what()
            };
        }
    }

    bool NullRenderDevice::WriteBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale render buffer handle.";
            return false;
        }

        BufferSlot& slot = m_buffers[handle.index];

        if (offset > slot.desc.sizeBytes ||
            data.size() > slot.desc.sizeBytes - offset)
        {
            error = "Buffer write exceeds buffer capacity.";
            return false;
        }

        const auto start = slot.data.begin() +
            static_cast<std::ptrdiff_t>(offset);

        std::copy(data.begin(), data.end(), start);

        return true;
    }

    void NullRenderDevice::ReleaseBufferSlot(std::uint32_t index)
    {
        BufferSlot& slot = m_buffers[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.data.clear();
        slot.desc = {};

        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyBuffer(
        BufferHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale render buffer handle.";
            return false;
        }

        ReleaseBufferSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsBufferValid(
        BufferHandle handle
    ) const noexcept
    {
        return m_initialized && IsHandleValid(handle);
    }

    std::optional<BufferDesc> NullRenderDevice::GetBufferDesc(
        BufferHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_buffers[handle.index].desc;
    }


    SamplerCreateResult NullRenderDevice::CreateSampler(
        const SamplerDesc& desc
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (!IsValidSamplerFilter(desc.minFilter) ||
            !IsValidSamplerFilter(desc.magFilter))
        {
            return {{}, "Sampler contains an unsupported filter mode."};
        }

        if (!IsValidSamplerAddressMode(desc.addressU) ||
            !IsValidSamplerAddressMode(desc.addressV))
        {
            return {{}, "Sampler contains an unsupported address mode."};
        }

        try
        {
            std::uint32_t index = SamplerHandle::InvalidIndex;

            if (!m_freeSamplerSlots.empty())
            {
                index = m_freeSamplerSlots.back();
                m_freeSamplerSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumSamplerCount != 0U &&
                    m_samplers.size() >=
                        static_cast<std::size_t>(
                            m_desc.maximumSamplerCount
                        ))
                {
                    return {{}, "Configured sampler capacity exhausted."};
                }

                if (m_samplers.size() >=
                    static_cast<std::size_t>(
                        SamplerHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render sampler handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_samplers.size());
                m_samplers.emplace_back();
            }

            SamplerSlot& slot = m_samplers[index];

            slot.desc = desc;
            slot.active = true;

            return {
                SamplerHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Sampler creation failed: ") + exception.what()
            };
        }
    }

    void NullRenderDevice::ReleaseSamplerSlot(std::uint32_t index)
    {
        SamplerSlot& slot = m_samplers[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.desc = {};
        slot.generation = NextGeneration(slot.generation);

        m_freeSamplerSlots.push_back(index);
    }

    bool NullRenderDevice::DestroySampler(
        SamplerHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsSamplerHandleValid(handle))
        {
            error = "Invalid or stale render sampler handle.";
            return false;
        }

        ReleaseSamplerSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsSamplerValid(
        SamplerHandle handle
    ) const noexcept
    {
        return m_initialized && IsSamplerHandleValid(handle);
    }

    std::optional<SamplerDesc> NullRenderDevice::GetSamplerDesc(
        SamplerHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsSamplerHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_samplers[handle.index].desc;
    }

    TextureCreateResult NullRenderDevice::CreateTexture(
        const TextureDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (desc.width == 0U || desc.height == 0U)
        {
            return {{}, "Texture dimensions must be greater than zero."};
        }

        if (m_desc.maximumTextureDimension2D != 0U &&
            (desc.width > m_desc.maximumTextureDimension2D ||
             desc.height > m_desc.maximumTextureDimension2D))
        {
            return {{}, "Texture exceeds the configured dimension limit."};
        }

        const std::uint32_t bytesPerPixel =
            GetBytesPerPixel(desc.format);

        if (bytesPerPixel == 0U)
        {
            return {{}, "Unsupported texture format."};
        }

        constexpr std::uint64_t maxValue =
            std::numeric_limits<std::uint64_t>::max();

        const std::uint64_t width = desc.width;
        const std::uint64_t height = desc.height;

        if (width > maxValue / height)
        {
            return {{}, "Texture pixel count exceeds the size limit."};
        }

        const std::uint64_t pixelCount = width * height;

        if (pixelCount > maxValue / bytesPerPixel)
        {
            return {{}, "Texture byte size exceeds the size limit."};
        }

        const std::uint64_t totalBytes =
            pixelCount * bytesPerPixel;

        if (totalBytes >
            static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max()
            ))
        {
            return {{}, "Texture exceeds the platform size limit."};
        }

        if (m_desc.maximumTextureBytes != 0U &&
            totalBytes > m_desc.maximumTextureBytes)
        {
            return {{}, "Texture exceeds the configured device byte limit."};
        }

        if (initialData.size() > static_cast<std::size_t>(totalBytes))
        {
            return {{}, "Initial texture data exceeds texture capacity."};
        }

        try
        {
            std::vector<std::byte> storage(
                static_cast<std::size_t>(totalBytes),
                std::byte{0}
            );

            std::copy(
                initialData.begin(),
                initialData.end(),
                storage.begin()
            );

            std::uint32_t index = TextureHandle::InvalidIndex;

            if (!m_freeTextureSlots.empty())
            {
                index = m_freeTextureSlots.back();
                m_freeTextureSlots.pop_back();
            }
            else
            {
                if (m_textures.size() >=
                    static_cast<std::size_t>(
                        TextureHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render texture handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_textures.size());
                m_textures.emplace_back();
            }

            TextureSlot& slot = m_textures[index];

            slot.desc = desc;
            slot.data = std::move(storage);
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
                std::string("Texture creation failed: ") + exception.what()
            };
        }
    }

    bool NullRenderDevice::WriteTexture(
        TextureHandle handle,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsTextureHandleValid(handle))
        {
            error = "Invalid or stale render texture handle.";
            return false;
        }

        TextureSlot& slot = m_textures[handle.index];

        if (data.size() != slot.data.size())
        {
            error = "Texture update must provide exactly the texture data size.";
            return false;
        }

        std::copy(data.begin(), data.end(), slot.data.begin());

        return true;
    }

    void NullRenderDevice::ReleaseTextureSlot(std::uint32_t index)
    {
        TextureSlot& slot = m_textures[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.data.clear();
        slot.desc = {};

        slot.generation = NextGeneration(slot.generation);

        m_freeTextureSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyTexture(
        TextureHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsTextureHandleValid(handle))
        {
            error = "Invalid or stale render texture handle.";
            return false;
        }

        ReleaseTextureSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsTextureValid(
        TextureHandle handle
    ) const noexcept
    {
        return m_initialized && IsTextureHandleValid(handle);
    }

    std::optional<TextureDesc> NullRenderDevice::GetTextureDesc(
        TextureHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsTextureHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_textures[handle.index].desc;
    }

}
