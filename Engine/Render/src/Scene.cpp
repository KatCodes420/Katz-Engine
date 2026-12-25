#include <Katz/Render/Scene.hpp>

namespace Katz::Render
{
    Scene::Scene(IRenderDevice& device) noexcept
        : m_device(&device),
          m_queue(device)
    {
    }

    bool Scene::Submit(
        const Renderable& renderable,
        std::string& error
    )
    {
        if (m_device == nullptr)
        {
            error = "Scene has no render device.";
            return false;
        }

        return m_queue.Submit(renderable, error);
    }

    void Scene::Clear() noexcept
    {
        m_queue.Clear();
    }

    std::size_t Scene::Size() const noexcept
    {
        return m_queue.Size();
    }

    bool Scene::IsEmpty() const noexcept
    {
        return m_queue.IsEmpty();
    }

    bool Scene::IsCompatibleWith(
        const IRenderDevice& device
    ) const noexcept
    {
        return m_device == &device;
    }

    bool Scene::Execute(std::string& error) const
    {
        if (m_device == nullptr)
        {
            error = "Scene has no render device.";
            return false;
        }

        return m_queue.Execute(error);
    }
}
