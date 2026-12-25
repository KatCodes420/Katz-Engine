#include <Katz/Render/VulkanCommand.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <vector>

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
    using namespace Katz::Render;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc;
    contextDesc.applicationName = "Katz Vulkan Command Tests";
    contextDesc.engineName = "Katz Engine";
    contextDesc.enableValidation = true;

    if (!Check(
        context.Initialize(contextDesc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Declare child resources after the context. They are destroyed first.
    VulkanCommandPool commandPool;

    if (!Check(
        commandPool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            error
        ),
        "Graphics command pool creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.GetHandle() != VK_NULL_HANDLE,
        "Command pool should expose a valid Vulkan handle."
    ))
    {
        return EXIT_FAILURE;
    }

    std::vector<VkCommandBuffer> commandBuffers;

    if (!Check(
        commandPool.AllocatePrimary(1U, commandBuffers, error),
        "Primary command buffer allocation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandBuffers.size() == 1U &&
        commandBuffers[0] != VK_NULL_HANDLE,
        "Primary command buffer allocation should return one valid handle."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.AllocatePrimary(0U, commandBuffers, error),
        "Zero command buffer allocation count should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.Begin(
            commandBuffers[0],
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ),
        "Primary command buffer should begin recording."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.End(commandBuffers[0], error),
        "Primary command buffer should end recording."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanFence fence;

    if (!Check(
        fence.Initialize(context, false, error),
        "Unsignaled fence creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanSemaphore semaphore;

    if (!Check(
        semaphore.Initialize(context, error),
        "Semaphore creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fence.IsInitialized() && semaphore.IsInitialized(),
        "Fence and semaphore should report initialized."
    ))
    {
        return EXIT_FAILURE;
    }

    bool signaled = true;

    if (!Check(
        fence.IsSignaled(signaled, error) && !signaled,
        "New unsignaled fence should report not signaled."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const std::span<const VkSemaphore> noWaitSemaphores{};
    const std::span<const VkPipelineStageFlags> noWaitStages{};

    const std::array<VkCommandBuffer, 1U> submitBuffers{
        commandBuffers[0]
    };

    const std::array<VkSemaphore, 1U> signalSemaphores{
        semaphore.GetHandle()
    };

    if (!Check(
        !context.Submit(
            submitBuffers,
            signalSemaphores,
            noWaitStages,
            noWaitSemaphores,
            fence.GetHandle(),
            error
        ),
        "Queue submit must reject mismatched wait semaphore and stage counts."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        context.Submit(
            submitBuffers,
            noWaitSemaphores,
            noWaitStages,
            signalSemaphores,
            fence.GetHandle(),
            error
        ),
        "Command buffer submission with a signal semaphore should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    constexpr std::uint64_t fenceTimeout = 5'000'000'000ULL;

    if (!Check(
        fence.Wait(fenceTimeout, error),
        "Fence should signal after the first queue submission."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fence.IsSignaled(signaled, error) && signaled,
        "Fence status query should report signaled after completion."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fence.Reset(error),
        "Completed fence should reset successfully."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fence.IsSignaled(signaled, error) && !signaled,
        "Reset fence should report not signaled."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Consume the binary semaphore signaled by the first submission.
    const std::array<VkSemaphore, 1U> waitSemaphores{
        semaphore.GetHandle()
    };

    const std::array<VkPipelineStageFlags, 1U> waitStages{
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
    };

    if (!Check(
        context.Submit(
            submitBuffers,
            waitSemaphores,
            waitStages,
            noWaitSemaphores,
            fence.GetHandle(),
            error
        ),
        "Queue submission waiting on the signaled semaphore should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fence.Wait(fenceTimeout, error),
        "Fence should signal after the semaphore wait submission."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        context.WaitGraphicsQueueIdle(error),
        "Graphics queue should become idle."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.ResetCommandBuffer(
            commandBuffers[0],
            0U,
            error
        ),
        "Individual command buffer reset should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.Begin(
            commandBuffers[0],
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ) &&
        commandPool.End(commandBuffers[0], error),
        "Reset command buffer should be recordable again."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.Reset(0U, error),
        "Command pool reset should succeed after queue completion."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Vulkan command pools, command buffers, queue "
                 "submission, fences and semaphores.\n";

    return EXIT_SUCCESS;
}
