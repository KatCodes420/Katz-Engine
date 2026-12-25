#include <Katz/Platform/Window.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>

namespace
{
    bool Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << "[FAIL] " << message << '\n';
            return false;
        }

        return true;
    }
}

int main()
{
    using Katz::Platform::CursorMode;
    using Katz::Platform::KeyCode;
    using Katz::Platform::MouseButton;
    using Katz::Platform::Window;
    using Katz::Platform::WindowDesc;

    WindowDesc desc{};
    desc.title = "Katz Engine Platform Test";
    desc.width = 640U;
    desc.height = 480U;
    desc.resizable = true;
    desc.visible = false;

    std::string error;
    auto window = Window::Create(desc, error);

    if (!window.has_value())
    {
        std::cerr << "[SKIP] GLFW window could not be created: "
                  << error << '\n';
        return 77;
    }

    if (!Check(window->IsValid(), "Created window should be valid."))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        window->GetNativeHandle() != nullptr,
        "Created window should expose its opaque native handle."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto size = window->GetSize();

    if (!Check(
        size.width > 0 && size.height > 0,
        "Window dimensions should be positive."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto framebufferSize = window->GetFramebufferSize();

    if (!Check(
        framebufferSize.width > 0 && framebufferSize.height > 0,
        "Framebuffer dimensions should be positive."
    ))
    {
        return EXIT_FAILURE;
    }

    Window::PollEvents();

    const auto cursorPosition = window->GetCursorPosition();

    if (!Check(
        std::isfinite(cursorPosition.x) &&
        std::isfinite(cursorPosition.y),
        "Cursor position should contain finite values."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto cursorDelta = window->ConsumeCursorDelta();

    if (!Check(
        std::isfinite(cursorDelta.x) &&
        std::isfinite(cursorDelta.y),
        "Cursor delta should contain finite values."
    ))
    {
        return EXIT_FAILURE;
    }

    // Exercise input polling and cursor-mode changes.
    (void)window->IsKeyDown(KeyCode::Escape);
    (void)window->IsKeyDown(KeyCode::W);
    (void)window->IsMouseButtonDown(MouseButton::Left);

    window->SetCursorMode(CursorMode::Disabled);
    if (!Check(
        window->GetCursorMode() == CursorMode::Disabled,
        "GLFW should report disabled cursor mode after capture is requested."
    ))
    {
        return EXIT_FAILURE;
    }

    window->SetCursorMode(CursorMode::Hidden);
    if (!Check(
        window->GetCursorMode() == CursorMode::Hidden,
        "GLFW should report hidden cursor mode."
    ))
    {
        return EXIT_FAILURE;
    }

    window->SetCursorMode(CursorMode::Normal);
    if (!Check(
        window->GetCursorMode() == CursorMode::Normal,
        "GLFW should restore normal cursor mode."
    ))
    {
        return EXIT_FAILURE;
    }
    window->SetTitle("Katz Engine Platform Test Updated");

    // Moving a Window transfers ownership without invalidating the handle.
    Window movedWindow = std::move(*window);

    if (!Check(
        !window->IsValid() && movedWindow.IsValid(),
        "Window move should transfer native-window ownership."
    ))
    {
        return EXIT_FAILURE;
    }

    movedWindow.RequestClose();

    if (!Check(
        movedWindow.ShouldClose(),
        "RequestClose should set the window close flag."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] GLFW window, input polling, and move ownership.\n";
    return EXIT_SUCCESS;
}
