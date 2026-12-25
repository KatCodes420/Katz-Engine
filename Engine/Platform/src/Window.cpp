#include <Katz/Platform/Window.hpp>

#include <GLFW/glfw3.h>

#include <limits>
#include <string>
#include <utility>

namespace
{
    std::size_t g_windowReferenceCount = 0U;
    bool g_glfwInitialized = false;

    std::string GetGlfwError(const char* operation)
    {
        const char* description = nullptr;
        const int code = glfwGetError(&description);

        std::string message(operation);

        if (code != GLFW_NO_ERROR)
        {
            message += " (GLFW error ";
            message += std::to_string(code);
            message += ")";
        }

        if (description != nullptr && description[0] != '\0')
        {
            message += ": ";
            message += description;
        }

        return message;
    }

    bool AcquireGlfw(std::string& error)
    {
        if (!g_glfwInitialized)
        {
            if (glfwInit() != GLFW_TRUE)
            {
                error = GetGlfwError("GLFW initialization failed");
                return false;
            }

            g_glfwInitialized = true;
        }

        ++g_windowReferenceCount;
        return true;
    }

    void ReleaseGlfw() noexcept
    {
        if (g_windowReferenceCount == 0U)
        {
            return;
        }

        --g_windowReferenceCount;

        if (g_windowReferenceCount == 0U && g_glfwInitialized)
        {
            glfwTerminate();
            g_glfwInitialized = false;
        }
    }
}

namespace Katz::Platform
{
    Window::~Window()
    {
        Destroy();
    }

    Window::Window(Window&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    Window& Window::operator=(Window&& other) noexcept
    {
        if (this != &other)
        {
            Destroy();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    std::optional<Window> Window::Create(
        const WindowDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (desc.title.empty())
        {
            error = "Window title cannot be empty.";
            return std::nullopt;
        }

        if (desc.width == 0U || desc.height == 0U ||
            desc.width >
                static_cast<std::uint32_t>(
                    std::numeric_limits<int>::max()
                ) ||
            desc.height >
                static_cast<std::uint32_t>(
                    std::numeric_limits<int>::max()
                ))
        {
            error = "Window dimensions must be positive and fit in an int.";
            return std::nullopt;
        }

        if (!AcquireGlfw(error))
        {
            return std::nullopt;
        }

        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(
            GLFW_RESIZABLE,
            desc.resizable ? GLFW_TRUE : GLFW_FALSE
        );
        glfwWindowHint(
            GLFW_VISIBLE,
            desc.visible ? GLFW_TRUE : GLFW_FALSE
        );

        GLFWwindow* handle = glfwCreateWindow(
            static_cast<int>(desc.width),
            static_cast<int>(desc.height),
            desc.title.c_str(),
            nullptr,
            nullptr
        );

        if (handle == nullptr)
        {
            error = GetGlfwError("GLFW window creation failed");
            ReleaseGlfw();
            return std::nullopt;
        }

        Window window;
        window.m_handle = handle;

        glfwSetWindowUserPointer(handle, &window);

        glfwSetFramebufferSizeCallback(
            handle,
            [](GLFWwindow* nativeWindow, int width, int height)
            {
                auto* self = static_cast<Window*>(
                    glfwGetWindowUserPointer(nativeWindow)
                );

                if (self != nullptr)
                {
                    self->m_framebufferWidth = width;
                    self->m_framebufferHeight = height;
                    self->m_framebufferResized = true;
                }
            }
        );

        glfwSetCursorPosCallback(
            handle,
            [](GLFWwindow* nativeWindow, double x, double y)
            {
                auto* self = static_cast<Window*>(
                    glfwGetWindowUserPointer(nativeWindow)
                );

                if (self == nullptr)
                {
                    return;
                }

                if (self->m_hasCursorPosition)
                {
                    self->m_cursorDelta.x +=
                        x - self->m_lastCursorPosition.x;
                    self->m_cursorDelta.y +=
                        y - self->m_lastCursorPosition.y;
                }

                self->m_lastCursorPosition = {x, y};
                self->m_hasCursorPosition = true;
            }
        );

        glfwGetFramebufferSize(
            handle,
            &window.m_framebufferWidth,
            &window.m_framebufferHeight
        );

        glfwGetCursorPos(
            handle,
            &window.m_lastCursorPosition.x,
            &window.m_lastCursorPosition.y
        );
        window.m_hasCursorPosition = true;

        // Transfer the GLFW reference to the returned Window object.
        return std::optional<Window>(std::move(window));
    }

    void Window::PollEvents() noexcept
    {
        if (g_glfwInitialized)
        {
            glfwPollEvents();
        }
    }

    void Window::WaitEventsTimeout(double timeoutSeconds) noexcept
    {
        if (g_glfwInitialized && timeoutSeconds > 0.0)
        {
            glfwWaitEventsTimeout(timeoutSeconds);
        }
    }

    bool Window::IsValid() const noexcept
    {
        return m_handle != nullptr;
    }

    bool Window::ShouldClose() const noexcept
    {
        return
            m_handle != nullptr &&
            glfwWindowShouldClose(m_handle) == GLFW_TRUE;
    }

    void Window::RequestClose() noexcept
    {
        if (m_handle != nullptr)
        {
            glfwSetWindowShouldClose(m_handle, GLFW_TRUE);
        }
    }

    WindowExtent Window::GetSize() const noexcept
    {
        WindowExtent extent{};

        if (m_handle != nullptr)
        {
            glfwGetWindowSize(
                m_handle,
                &extent.width,
                &extent.height
            );
        }

        return extent;
    }

    WindowExtent Window::GetFramebufferSize() const noexcept
    {
        WindowExtent extent{};

        if (m_handle != nullptr)
        {
            glfwGetFramebufferSize(
                m_handle,
                &extent.width,
                &extent.height
            );
        }

        return extent;
    }

    bool Window::ConsumeFramebufferResize() noexcept
    {
        const bool resized = m_framebufferResized;
        m_framebufferResized = false;
        return resized;
    }

    bool Window::IsKeyDown(KeyCode key) const noexcept
    {
        if (m_handle == nullptr)
        {
            return false;
        }

        const int keyValue = static_cast<int>(key);

        if (keyValue < GLFW_KEY_SPACE || keyValue > GLFW_KEY_LAST)
        {
            return false;
        }

        return glfwGetKey(m_handle, keyValue) == GLFW_PRESS;
    }

    bool Window::IsMouseButtonDown(MouseButton button) const noexcept
    {
        if (m_handle == nullptr)
        {
            return false;
        }

        const int buttonValue = static_cast<int>(button);

        if (buttonValue < GLFW_MOUSE_BUTTON_1 ||
            buttonValue > GLFW_MOUSE_BUTTON_LAST)
        {
            return false;
        }

        return glfwGetMouseButton(m_handle, buttonValue) == GLFW_PRESS;
    }

    CursorPosition Window::GetCursorPosition() const noexcept
    {
        CursorPosition position{};

        if (m_handle != nullptr)
        {
            glfwGetCursorPos(
                m_handle,
                &position.x,
                &position.y
            );
        }

        return position;
    }

    CursorDelta Window::ConsumeCursorDelta() noexcept
    {
        const CursorDelta delta = m_cursorDelta;
        m_cursorDelta = {};
        return delta;
    }

    void Window::SetCursorMode(CursorMode mode) noexcept
    {
        if (m_handle == nullptr)
        {
            return;
        }

        // GLFW may reposition the cursor when changing modes.
        // Discard the first callback after every transition so that
        // the repositioning is never interpreted as camera movement.
        m_hasCursorPosition = false;
        m_cursorDelta = {};

        int glfwMode = GLFW_CURSOR_NORMAL;

        switch (mode)
        {
        case CursorMode::Normal:
            glfwMode = GLFW_CURSOR_NORMAL;
            break;

        case CursorMode::Hidden:
            glfwMode = GLFW_CURSOR_HIDDEN;
            break;

        case CursorMode::Disabled:
            glfwMode = GLFW_CURSOR_DISABLED;
            break;
        }

        glfwSetInputMode(m_handle, GLFW_CURSOR, glfwMode);
    }

    CursorMode Window::GetCursorMode() const noexcept
    {
        if (m_handle == nullptr)
        {
            return CursorMode::Normal;
        }

        switch (glfwGetInputMode(m_handle, GLFW_CURSOR))
        {
        case GLFW_CURSOR_HIDDEN:
            return CursorMode::Hidden;

        case GLFW_CURSOR_DISABLED:
            return CursorMode::Disabled;

        case GLFW_CURSOR_NORMAL:
        default:
            return CursorMode::Normal;
        }
    }

    void Window::SetSize(
        std::uint32_t width,
        std::uint32_t height
    ) noexcept
    {
        if (m_handle == nullptr)
        {
            return;
        }

        glfwSetWindowSize(
            m_handle,
            static_cast<int>(width),
            static_cast<int>(height)
        );
    }

    void Window::Iconify() noexcept
    {
        if (m_handle != nullptr)
        {
            glfwIconifyWindow(m_handle);
        }
    }

    void Window::Restore() noexcept
    {
        if (m_handle != nullptr)
        {
            glfwRestoreWindow(m_handle);
        }
    }

    bool Window::IsIconified() const noexcept
    {
        return
            m_handle != nullptr &&
            glfwGetWindowAttrib(m_handle, GLFW_ICONIFIED) == GLFW_TRUE;
    }

    void Window::SetTitle(std::string_view title)
    {
        if (m_handle == nullptr || title.empty())
        {
            return;
        }

        const std::string ownedTitle(title);
        glfwSetWindowTitle(m_handle, ownedTitle.c_str());
    }

    GLFWwindow* Window::GetNativeHandle() const noexcept
    {
        return m_handle;
    }

    void Window::Destroy() noexcept
    {
        if (m_handle != nullptr)
        {
            glfwSetWindowUserPointer(m_handle, nullptr);
            glfwDestroyWindow(m_handle);
            m_handle = nullptr;
            ReleaseGlfw();
        }

        m_framebufferWidth = 0;
        m_framebufferHeight = 0;
        m_framebufferResized = false;
        m_lastCursorPosition = {};
        m_cursorDelta = {};
        m_hasCursorPosition = false;
    }

    void Window::MoveFrom(Window&& other) noexcept
    {
        m_handle = other.m_handle;
        m_framebufferWidth = other.m_framebufferWidth;
        m_framebufferHeight = other.m_framebufferHeight;
        m_framebufferResized = other.m_framebufferResized;
        m_lastCursorPosition = other.m_lastCursorPosition;
        m_cursorDelta = other.m_cursorDelta;
        m_hasCursorPosition = other.m_hasCursorPosition;

        if (m_handle != nullptr)
        {
            glfwSetWindowUserPointer(m_handle, this);
        }

        other.m_handle = nullptr;
        other.m_framebufferWidth = 0;
        other.m_framebufferHeight = 0;
        other.m_framebufferResized = false;
        other.m_lastCursorPosition = {};
        other.m_cursorDelta = {};
        other.m_hasCursorPosition = false;
    }
}
