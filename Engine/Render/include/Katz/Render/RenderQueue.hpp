#pragma once

#include <Katz/Render/Renderable.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace Katz::Render
{
    // A non-owning submission queue. Renderables are stored as lightweight
    // wrapper copies and remain owned by their respective render resources.
    class RenderQueue final
    {
    public:
        // The render device must outlive the queue.
        explicit RenderQueue(IRenderDevice& device) noexcept;

        // Adds a valid renderable belonging to this queue's device.
        // Duplicate submissions are permitted and preserve insertion order.
        [[nodiscard]] bool Submit(
            const Renderable& renderable,
            std::string& error
        );

        // Preflights all queued renderables, then draws them in insertion order.
        // Device/frame-state failures can still stop execution after earlier
        // renderables have recorded their commands.
        [[nodiscard]] bool Execute(std::string& error) const;

        void Clear() noexcept;

        [[nodiscard]] std::size_t Size() const noexcept;

        [[nodiscard]] bool IsEmpty() const noexcept;

    private:
        IRenderDevice* m_device{nullptr};
        std::vector<Renderable> m_renderables;
    };
}
