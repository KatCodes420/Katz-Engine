#include <Katz/Render/RenderQueue.hpp>

#include <exception>

namespace Katz::Render
{
    RenderQueue::RenderQueue(IRenderDevice& device) noexcept
        : m_device(&device)
    {
    }

    bool RenderQueue::Submit(
        const Renderable& renderable,
        std::string& error
    )
    {
        error.clear();

        if (m_device == nullptr || !m_device->IsInitialized())
        {
            error = "Render queue device is not initialized.";
            return false;
        }

        if (!renderable.IsCompatibleWith(*m_device))
        {
            error = "Renderable belongs to a different render device.";
            return false;
        }

        if (!renderable.IsValid())
        {
            error = "Cannot submit an invalid renderable.";
            return false;
        }

        try
        {
            m_renderables.push_back(&renderable);
        }
        catch (const std::exception& exception)
        {
            error = "Failed to add renderable to queue: ";
            error += exception.what();
            return false;
        }

        return true;
    }

    bool RenderQueue::Execute(std::string& error) const
    {
        error.clear();

        if (m_device == nullptr || !m_device->IsInitialized())
        {
            error = "Render queue device is not initialized.";
            return false;
        }

        // Preflight every entry before recording any draw commands.
        for (const Renderable* renderable : m_renderables)
        {
            if (renderable == nullptr)
            {
                error = "Render queue contains a null renderable reference.";
                return false;
            }

            if (!renderable->IsCompatibleWith(*m_device))
            {
                error = "Render queue contains a renderable from another device.";
                return false;
            }

            if (!renderable->IsValid())
            {
                error = "Render queue contains an invalid renderable.";
                return false;
            }
        }

        for (const Renderable* renderable : m_renderables)
        {
            if (!renderable->Draw(error))
            {
                return false;
            }
        }

        return true;
    }

    void RenderQueue::Clear() noexcept
    {
        m_renderables.clear();
    }

    std::size_t RenderQueue::Size() const noexcept
    {
        return m_renderables.size();
    }

    bool RenderQueue::IsEmpty() const noexcept
    {
        return m_renderables.empty();
    }
}
