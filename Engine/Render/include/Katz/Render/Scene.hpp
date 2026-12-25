#pragma once

#include <Katz/Render/RenderQueue.hpp>

#include <cstddef>
#include <string>

namespace Katz::Render
{
    // A non-owning collection of renderables belonging to one device.
    class Scene final
    {
    public:
        explicit Scene(IRenderDevice& device) noexcept;

        [[nodiscard]] bool Submit(
            const Renderable& renderable,
            std::string& error
        );

        void Clear() noexcept;

        [[nodiscard]] std::size_t Size() const noexcept;
        [[nodiscard]] bool IsEmpty() const noexcept;

        [[nodiscard]] bool IsCompatibleWith(
            const IRenderDevice& device
        ) const noexcept;

        [[nodiscard]] bool Execute(std::string& error) const;

    private:
        IRenderDevice* m_device{nullptr};
        RenderQueue m_queue;
    };
}
