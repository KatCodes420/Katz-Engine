#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

struct GLFWwindow;

namespace Katz::Platform
{
    struct WindowDesc final
    {
        std::string title{"Katz Engine"};
        std::uint32_t width{1280U};
        std::uint32_t height{720U};
        bool resizable{true};
        bool visible{true};
    };

    struct WindowExtent final
    {
        int width{0};
        int height{0};
    };

    struct CursorPosition final
    {
        double x{0.0};
        double y{0.0};
    };

    struct CursorDelta final
    {
        double x{0.0};
        double y{0.0};
    };

    enum class KeyCode : int
    {
        Space = 32,
        A = 65,
        D = 68,
        E = 69,
        Q = 81,
        S = 83,
        W = 87,

        Escape = 256,
        Enter = 257,
        Tab = 258,
        Backspace = 259,
        Insert = 260,
        Delete = 261,
        Right = 262,
        Left = 263,
        Down = 264,
        Up = 265,
        PageUp = 266,
        PageDown = 267,
        Home = 268,
        End = 269,

        LeftShift = 340,
        LeftControl = 341,
        LeftAlt = 342,
        LeftSuper = 343,
        RightShift = 344,
        RightControl = 345,
        RightAlt = 346,
        RightSuper = 347
    };

    enum class MouseButton : int
    {
        Left = 0,
        Right = 1,
        Middle = 2,
        Button4 = 3,
        Button5 = 4,
        Button6 = 5,
        Button7 = 6,
        Button8 = 7
    };

    enum class CursorMode
    {
        Normal,
        Hidden,
        Disabled
    };

    // Owns one GLFW window. GLFW initialization is reference-counted across
    // Window instances. Create, PollEvents, and destruction must run on the
    // application's main thread, as required by GLFW on supported platforms.
    class Window final
    {
    public:
        Window() noexcept = default;
        ~Window();

        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        Window(Window&& other) noexcept;
        Window& operator=(Window&& other) noexcept;

        [[nodiscard]] static std::optional<Window> Create(
            const WindowDesc& desc,
            std::string& error
        );

        // Processes pending events for all GLFW windows.
        static void PollEvents() noexcept;

        // Waits for events or until the timeout expires.
        static void WaitEventsTimeout(double timeoutSeconds) noexcept;

        [[nodiscard]] bool IsValid() const noexcept;
        [[nodiscard]] bool ShouldClose() const noexcept;
        void RequestClose() noexcept;

        [[nodiscard]] WindowExtent GetSize() const noexcept;
        [[nodiscard]] WindowExtent GetFramebufferSize() const noexcept;
        [[nodiscard]] bool ConsumeFramebufferResize() noexcept;

        [[nodiscard]] bool IsKeyDown(KeyCode key) const noexcept;
        [[nodiscard]] bool IsMouseButtonDown(
            MouseButton button
        ) const noexcept;

        [[nodiscard]] CursorPosition GetCursorPosition() const noexcept;
        [[nodiscard]] CursorDelta ConsumeCursorDelta() noexcept;
        void SetCursorMode(CursorMode mode) noexcept;
        [[nodiscard]] CursorMode GetCursorMode() const noexcept;

        void SetSize(std::uint32_t width, std::uint32_t height) noexcept;
        void Iconify() noexcept;
        void Restore() noexcept;
        [[nodiscard]] bool IsIconified() const noexcept;

        void SetTitle(std::string_view title);

        // Opaque GLFW handle for integrations such as Vulkan surface creation.
        [[nodiscard]] GLFWwindow* GetNativeHandle() const noexcept;

    private:
        void Destroy() noexcept;
        void MoveFrom(Window&& other) noexcept;

        GLFWwindow* m_handle{nullptr};

        int m_framebufferWidth{0};
        int m_framebufferHeight{0};
        bool m_framebufferResized{false};

        CursorPosition m_lastCursorPosition{};
        CursorDelta m_cursorDelta{};
        bool m_hasCursorPosition{false};
    };
}
