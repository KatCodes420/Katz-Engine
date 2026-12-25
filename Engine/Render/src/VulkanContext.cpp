#include <Katz/Render/VulkanContext.hpp>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Katz::Render
{
    namespace
    {
        constexpr char ValidationLayerName[] =
            "VK_LAYER_KHRONOS_validation";

        [[nodiscard]] std::string VkError(
            std::string_view operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool VersionAtLeast(
            std::uint32_t available,
            std::uint32_t required
        ) noexcept
        {
            if (VK_VERSION_MAJOR(available) != VK_VERSION_MAJOR(required))
            {
                return VK_VERSION_MAJOR(available) >
                    VK_VERSION_MAJOR(required);
            }

            if (VK_VERSION_MINOR(available) != VK_VERSION_MINOR(required))
            {
                return VK_VERSION_MINOR(available) >
                    VK_VERSION_MINOR(required);
            }

            return VK_VERSION_PATCH(available) >=
                VK_VERSION_PATCH(required);
        }

        [[nodiscard]] bool HasLayer(
            const std::vector<VkLayerProperties>& layers,
            const char* name
        )
        {
            return std::any_of(
                layers.begin(),
                layers.end(),
                [name](const VkLayerProperties& layer)
                {
                    return std::strcmp(layer.layerName, name) == 0;
                }
            );
        }

        [[nodiscard]] bool HasExtension(
            const std::vector<VkExtensionProperties>& extensions,
            const char* name
        )
        {
            return std::any_of(
                extensions.begin(),
                extensions.end(),
                [name](const VkExtensionProperties& extension)
                {
                    return std::strcmp(extension.extensionName, name) == 0;
                }
            );
        }

        [[nodiscard]] int DeviceScore(
            VkPhysicalDeviceType type,
            bool preferDiscrete
        ) noexcept
        {
            if (preferDiscrete)
            {
                switch (type)
                {
                case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                    return 400;

                case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                    return 300;

                case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                    return 200;

                case VK_PHYSICAL_DEVICE_TYPE_CPU:
                    return 100;

                default:
                    return 0;
                }
            }

            switch (type)
            {
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                return 400;

            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                return 300;

            case VK_PHYSICAL_DEVICE_TYPE_CPU:
                return 200;

            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                return 100;

            default:
                return 0;
            }
        }

        [[nodiscard]] VkBool32 VKAPI_CALL VulkanDebugCallback(
            VkDebugUtilsMessageSeverityFlagBitsEXT severity,
            VkDebugUtilsMessageTypeFlagsEXT,
            const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
            void*
        )
        {
            const char* level = "INFO";

            if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0U)
            {
                level = "ERROR";
            }
            else if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) != 0U)
            {
                level = "WARNING";
            }

            if (callbackData != nullptr && callbackData->pMessage != nullptr)
            {
                std::cerr << "[Vulkan " << level << "] "
                          << callbackData->pMessage << '\n';
            }

            return VK_FALSE;
        }

        [[nodiscard]] VkDebugUtilsMessengerCreateInfoEXT
        MakeDebugMessengerCreateInfo()
        {
            VkDebugUtilsMessengerCreateInfoEXT info{};
            info.sType =
                VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
            info.messageSeverity =
                VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            info.messageType =
                VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            info.pfnUserCallback = VulkanDebugCallback;
            return info;
        }

        struct DeviceCandidate final
        {
            VkPhysicalDevice physicalDevice{VK_NULL_HANDLE};
            VkPhysicalDeviceProperties properties{};
            std::uint32_t graphicsQueueFamily{VulkanContext::InvalidQueueFamily};
            std::uint32_t presentQueueFamily{VulkanContext::InvalidQueueFamily};
            int score{std::numeric_limits<int>::min()};
        };
    }

    VulkanContext::~VulkanContext()
    {
        Shutdown();
    }

    VulkanContext::VulkanContext(VulkanContext&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanContext& VulkanContext::operator=(VulkanContext&& other) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanContext::MoveFrom(VulkanContext&& other) noexcept
    {
        m_instance = std::exchange(other.m_instance, VK_NULL_HANDLE);
        m_debugMessenger =
            std::exchange(other.m_debugMessenger, VK_NULL_HANDLE);
        m_surface = std::exchange(other.m_surface, VK_NULL_HANDLE);
        m_physicalDevice =
            std::exchange(other.m_physicalDevice, VK_NULL_HANDLE);
        m_device = std::exchange(other.m_device, VK_NULL_HANDLE);
        m_graphicsQueue =
            std::exchange(other.m_graphicsQueue, VK_NULL_HANDLE);
        m_presentQueue =
            std::exchange(other.m_presentQueue, VK_NULL_HANDLE);

        m_graphicsQueueFamilyIndex =
            std::exchange(
                other.m_graphicsQueueFamilyIndex,
                InvalidQueueFamily
            );
        m_presentQueueFamilyIndex =
            std::exchange(
                other.m_presentQueueFamilyIndex,
                InvalidQueueFamily
            );

        m_physicalDeviceProperties = other.m_physicalDeviceProperties;
        other.m_physicalDeviceProperties = {};

        m_validationEnabled =
            std::exchange(other.m_validationEnabled, false);
        m_fillModeNonSolidEnabled =
            std::exchange(other.m_fillModeNonSolidEnabled, false);
    }

    bool VulkanContext::Initialize(
        const VulkanContextDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan context is already initialized.";
            return false;
        }

        Shutdown();

        const auto fail = [this, &error](std::string message)
        {
            error = std::move(message);
            Shutdown();
            return false;
        };

        if (desc.applicationName.empty() || desc.engineName.empty())
        {
            return fail("Vulkan application and engine names must not be empty.");
        }

        if (desc.createSurface &&
            std::find(
                desc.requiredInstanceExtensions.begin(),
                desc.requiredInstanceExtensions.end(),
                VK_KHR_SURFACE_EXTENSION_NAME
            ) == desc.requiredInstanceExtensions.end())
        {
            return fail(
                "Surface creation requires VK_KHR_surface in the instance extension list."
            );
        }

        std::uint32_t loaderApiVersion = VK_API_VERSION_1_0;
        VkResult result = vkEnumerateInstanceVersion(&loaderApiVersion);

        if (result != VK_SUCCESS)
        {
            return fail(VkError("vkEnumerateInstanceVersion", result));
        }

        if (!VersionAtLeast(loaderApiVersion, desc.apiVersion))
        {
            return fail(
                "The Vulkan loader does not support the requested API version."
            );
        }

        std::uint32_t layerCount = 0U;
        result = vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

        if (result != VK_SUCCESS)
        {
            return fail(VkError("vkEnumerateInstanceLayerProperties", result));
        }

        std::vector<VkLayerProperties> availableLayers(layerCount);

        if (layerCount > 0U)
        {
            result = vkEnumerateInstanceLayerProperties(
                &layerCount,
                availableLayers.data()
            );

            if (result != VK_SUCCESS)
            {
                return fail(
                    VkError("vkEnumerateInstanceLayerProperties", result)
                );
            }
        }

        const bool validationLayerAvailable = HasLayer(
            availableLayers,
            ValidationLayerName
        );

        if (desc.requireValidation && !validationLayerAvailable)
        {
            return fail(
                "The Khronos validation layer was required but is not installed."
            );
        }

        m_validationEnabled =
            desc.enableValidation && validationLayerAvailable;

        std::uint32_t extensionCount = 0U;
        result = vkEnumerateInstanceExtensionProperties(
            nullptr,
            &extensionCount,
            nullptr
        );

        if (result != VK_SUCCESS)
        {
            return fail(
                VkError("vkEnumerateInstanceExtensionProperties", result)
            );
        }

        std::vector<VkExtensionProperties> availableExtensions(
            extensionCount
        );

        if (extensionCount > 0U)
        {
            result = vkEnumerateInstanceExtensionProperties(
                nullptr,
                &extensionCount,
                availableExtensions.data()
            );

            if (result != VK_SUCCESS)
            {
                return fail(
                    VkError("vkEnumerateInstanceExtensionProperties", result)
                );
            }
        }

        const bool debugUtilsAvailable =
            m_validationEnabled &&
            HasExtension(
                availableExtensions,
                VK_EXT_DEBUG_UTILS_EXTENSION_NAME
            );

        std::vector<const char*> enabledInstanceExtensions;
        enabledInstanceExtensions.reserve(
            desc.requiredInstanceExtensions.size() + 1U
        );

        for (const std::string& extensionName :
             desc.requiredInstanceExtensions)
        {
            if (extensionName.empty())
            {
                return fail("Required Vulkan instance extension name is empty.");
            }

            if (!HasExtension(availableExtensions, extensionName.c_str()))
            {
                return fail(
                    "Required Vulkan instance extension is unavailable: " +
                    extensionName
                );
            }

            const bool alreadyAdded = std::any_of(
                enabledInstanceExtensions.begin(),
                enabledInstanceExtensions.end(),
                [&extensionName](const char* enabledName)
                {
                    return std::strcmp(enabledName, extensionName.c_str()) == 0;
                }
            );

            if (!alreadyAdded)
            {
                enabledInstanceExtensions.push_back(extensionName.c_str());
            }
        }

        if (debugUtilsAvailable)
        {
            const bool alreadyAdded = std::any_of(
                enabledInstanceExtensions.begin(),
                enabledInstanceExtensions.end(),
                [](const char* enabledName)
                {
                    return std::strcmp(
                        enabledName,
                        VK_EXT_DEBUG_UTILS_EXTENSION_NAME
                    ) == 0;
                }
            );

            if (!alreadyAdded)
            {
                enabledInstanceExtensions.push_back(
                    VK_EXT_DEBUG_UTILS_EXTENSION_NAME
                );
            }
        }

        VkApplicationInfo applicationInfo{};
        applicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        applicationInfo.pApplicationName = desc.applicationName.c_str();
        applicationInfo.applicationVersion = desc.applicationVersion;
        applicationInfo.pEngineName = desc.engineName.c_str();
        applicationInfo.engineVersion = desc.engineVersion;
        applicationInfo.apiVersion = desc.apiVersion;

        const char* enabledLayerNames[] = {
            ValidationLayerName
        };

        VkDebugUtilsMessengerCreateInfoEXT debugInfo =
            MakeDebugMessengerCreateInfo();

        VkInstanceCreateInfo instanceInfo{};
        instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        instanceInfo.pApplicationInfo = &applicationInfo;
        instanceInfo.enabledLayerCount =
            m_validationEnabled ? 1U : 0U;
        instanceInfo.ppEnabledLayerNames =
            m_validationEnabled ? enabledLayerNames : nullptr;
        instanceInfo.enabledExtensionCount =
            static_cast<std::uint32_t>(enabledInstanceExtensions.size());
        instanceInfo.ppEnabledExtensionNames =
            enabledInstanceExtensions.empty()
                ? nullptr
                : enabledInstanceExtensions.data();
        instanceInfo.pNext = debugUtilsAvailable ? &debugInfo : nullptr;

        result = vkCreateInstance(&instanceInfo, nullptr, &m_instance);

        if (result != VK_SUCCESS)
        {
            return fail(VkError("vkCreateInstance", result));
        }

        if (debugUtilsAvailable)
        {
            const auto createMessenger =
                reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                    vkGetInstanceProcAddr(
                        m_instance,
                        "vkCreateDebugUtilsMessengerEXT"
                    )
                );

            if (createMessenger != nullptr)
            {
                result = createMessenger(
                    m_instance,
                    &debugInfo,
                    nullptr,
                    &m_debugMessenger
                );

                if (result != VK_SUCCESS)
                {
                    return fail(
                        VkError("vkCreateDebugUtilsMessengerEXT", result)
                    );
                }
            }
        }

        if (desc.createSurface)
        {
            result = desc.createSurface(m_instance, &m_surface);
            if (result != VK_SUCCESS)
            {
                return fail(VkError("window-system surface creation", result));
            }

            if (m_surface == VK_NULL_HANDLE)
            {
                return fail(
                    "Window-system surface creation returned a null surface."
                );
            }
        }

        std::uint32_t physicalDeviceCount = 0U;
        result = vkEnumeratePhysicalDevices(
            m_instance,
            &physicalDeviceCount,
            nullptr
        );

        if (result != VK_SUCCESS)
        {
            return fail(VkError("vkEnumeratePhysicalDevices", result));
        }

        if (physicalDeviceCount == 0U)
        {
            return fail("No Vulkan physical devices were found.");
        }

        std::vector<VkPhysicalDevice> physicalDevices(physicalDeviceCount);

        result = vkEnumeratePhysicalDevices(
            m_instance,
            &physicalDeviceCount,
            physicalDevices.data()
        );

        if (result != VK_SUCCESS)
        {
            return fail(VkError("vkEnumeratePhysicalDevices", result));
        }

        DeviceCandidate bestCandidate;

        for (VkPhysicalDevice candidateDevice : physicalDevices)
        {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(candidateDevice, &properties);

            if (!VersionAtLeast(properties.apiVersion, desc.apiVersion))
            {
                continue;
            }

            if (m_surface != VK_NULL_HANDLE)
            {
                std::uint32_t deviceExtensionCount = 0U;
                result = vkEnumerateDeviceExtensionProperties(
                    candidateDevice,
                    nullptr,
                    &deviceExtensionCount,
                    nullptr
                );

                if (result != VK_SUCCESS)
                {
                    return fail(
                        VkError("vkEnumerateDeviceExtensionProperties", result)
                    );
                }

                std::vector<VkExtensionProperties> deviceExtensions(
                    deviceExtensionCount
                );

                if (deviceExtensionCount > 0U)
                {
                    result = vkEnumerateDeviceExtensionProperties(
                        candidateDevice,
                        nullptr,
                        &deviceExtensionCount,
                        deviceExtensions.data()
                    );

                    if (result != VK_SUCCESS)
                    {
                        return fail(
                            VkError("vkEnumerateDeviceExtensionProperties", result)
                        );
                    }
                }

                if (!HasExtension(
                    deviceExtensions,
                    VK_KHR_SWAPCHAIN_EXTENSION_NAME
                ))
                {
                    continue;
                }
            }

            std::uint32_t queueFamilyCount = 0U;
            vkGetPhysicalDeviceQueueFamilyProperties(
                candidateDevice,
                &queueFamilyCount,
                nullptr
            );

            std::vector<VkQueueFamilyProperties> queueFamilies(
                queueFamilyCount
            );

            if (queueFamilyCount > 0U)
            {
                vkGetPhysicalDeviceQueueFamilyProperties(
                    candidateDevice,
                    &queueFamilyCount,
                    queueFamilies.data()
                );
            }

            std::uint32_t graphicsQueueFamily = InvalidQueueFamily;
            std::uint32_t presentQueueFamily = InvalidQueueFamily;

            for (std::uint32_t index = 0U;
                 index < queueFamilyCount;
                 ++index)
            {
                const VkQueueFamilyProperties& queueFamily =
                    queueFamilies[index];

                if (queueFamily.queueCount == 0U)
                {
                    continue;
                }

                const bool supportsGraphics =
                    (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0U;

                VkBool32 supportsPresentation = VK_FALSE;

                if (m_surface != VK_NULL_HANDLE)
                {
                    result = vkGetPhysicalDeviceSurfaceSupportKHR(
                        candidateDevice,
                        index,
                        m_surface,
                        &supportsPresentation
                    );

                    if (result != VK_SUCCESS)
                    {
                        return fail(
                            VkError("vkGetPhysicalDeviceSurfaceSupportKHR", result)
                        );
                    }
                }

                if (supportsGraphics &&
                    supportsPresentation == VK_TRUE)
                {
                    graphicsQueueFamily = index;
                    presentQueueFamily = index;
                    break;
                }

                if (supportsGraphics &&
                    graphicsQueueFamily == InvalidQueueFamily)
                {
                    graphicsQueueFamily = index;
                }

                if (supportsPresentation == VK_TRUE &&
                    presentQueueFamily == InvalidQueueFamily)
                {
                    presentQueueFamily = index;
                }
            }

            if (graphicsQueueFamily == InvalidQueueFamily ||
                (m_surface != VK_NULL_HANDLE &&
                 presentQueueFamily == InvalidQueueFamily))
            {
                continue;
            }

            const int score = DeviceScore(
                properties.deviceType,
                desc.preferDiscreteGpu
            );

            if (score > bestCandidate.score)
            {
                bestCandidate.physicalDevice = candidateDevice;
                bestCandidate.properties = properties;
                bestCandidate.graphicsQueueFamily = graphicsQueueFamily;
                bestCandidate.presentQueueFamily = presentQueueFamily;
                bestCandidate.score = score;
            }
        }

        if (bestCandidate.physicalDevice == VK_NULL_HANDLE)
        {
            return fail(
                "No physical device supports the requested Vulkan API "
                "and the required graphics/presentation queues and extensions."
            );
        }

        m_physicalDevice = bestCandidate.physicalDevice;
        m_physicalDeviceProperties = bestCandidate.properties;
        m_graphicsQueueFamilyIndex = bestCandidate.graphicsQueueFamily;
        m_presentQueueFamilyIndex = bestCandidate.presentQueueFamily;

        constexpr float queuePriority = 1.0F;

        std::vector<VkDeviceQueueCreateInfo> queueInfos;
        queueInfos.reserve(2U);

        VkDeviceQueueCreateInfo graphicsQueueInfo{};
        graphicsQueueInfo.sType =
            VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        graphicsQueueInfo.queueFamilyIndex = m_graphicsQueueFamilyIndex;
        graphicsQueueInfo.queueCount = 1U;
        graphicsQueueInfo.pQueuePriorities = &queuePriority;
        queueInfos.push_back(graphicsQueueInfo);

        if (m_presentQueueFamilyIndex != InvalidQueueFamily &&
            m_presentQueueFamilyIndex != m_graphicsQueueFamilyIndex)
        {
            VkDeviceQueueCreateInfo presentQueueInfo{};
            presentQueueInfo.sType =
                VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            presentQueueInfo.queueFamilyIndex = m_presentQueueFamilyIndex;
            presentQueueInfo.queueCount = 1U;
            presentQueueInfo.pQueuePriorities = &queuePriority;
            queueInfos.push_back(presentQueueInfo);
        }

        VkPhysicalDeviceFeatures supportedFeatures{};
        vkGetPhysicalDeviceFeatures(
            m_physicalDevice,
            &supportedFeatures
        );

        VkPhysicalDeviceFeatures enabledFeatures{};
        enabledFeatures.fillModeNonSolid =
            supportedFeatures.fillModeNonSolid;

        VkDeviceCreateInfo deviceInfo{};
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.queueCreateInfoCount =
            static_cast<std::uint32_t>(queueInfos.size());
        deviceInfo.pQueueCreateInfos = queueInfos.data();
        deviceInfo.pEnabledFeatures = &enabledFeatures;

        const char* swapchainExtensionNames[] = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME
        };
        deviceInfo.enabledExtensionCount =
            m_surface != VK_NULL_HANDLE ? 1U : 0U;
        deviceInfo.ppEnabledExtensionNames =
            m_surface != VK_NULL_HANDLE
                ? swapchainExtensionNames
                : nullptr;

        result = vkCreateDevice(
            m_physicalDevice,
            &deviceInfo,
            nullptr,
            &m_device
        );

        if (result != VK_SUCCESS)
        {
            return fail(VkError("vkCreateDevice", result));
        }

        m_fillModeNonSolidEnabled =
            enabledFeatures.fillModeNonSolid == VK_TRUE;

        vkGetDeviceQueue(
            m_device,
            m_graphicsQueueFamilyIndex,
            0U,
            &m_graphicsQueue
        );

        if (m_graphicsQueue == VK_NULL_HANDLE)
        {
            return fail("Vulkan returned a null graphics queue.");
        }

        if (m_surface != VK_NULL_HANDLE)
        {
            vkGetDeviceQueue(
                m_device,
                m_presentQueueFamilyIndex,
                0U,
                &m_presentQueue
            );

            if (m_presentQueue == VK_NULL_HANDLE)
            {
                return fail("Vulkan returned a null presentation queue.");
            }
        }

        return true;
    }

    void VulkanContext::Shutdown() noexcept
    {
        std::lock_guard<std::mutex> queueLock(m_graphicsQueueMutex);
        if (m_device != VK_NULL_HANDLE)
        {
            (void)vkDeviceWaitIdle(m_device);
            vkDestroyDevice(m_device, nullptr);
            m_device = VK_NULL_HANDLE;
        }

        if (m_instance != VK_NULL_HANDLE &&
            m_surface != VK_NULL_HANDLE)
        {
            vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
            m_surface = VK_NULL_HANDLE;
        }

        if (m_instance != VK_NULL_HANDLE &&
            m_debugMessenger != VK_NULL_HANDLE)
        {
            const auto destroyMessenger =
                reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                    vkGetInstanceProcAddr(
                        m_instance,
                        "vkDestroyDebugUtilsMessengerEXT"
                    )
                );

            if (destroyMessenger != nullptr)
            {
                destroyMessenger(
                    m_instance,
                    m_debugMessenger,
                    nullptr
                );
            }

            m_debugMessenger = VK_NULL_HANDLE;
        }

        if (m_instance != VK_NULL_HANDLE)
        {
            vkDestroyInstance(m_instance, nullptr);
            m_instance = VK_NULL_HANDLE;
        }

        m_graphicsQueue = VK_NULL_HANDLE;
        m_presentQueue = VK_NULL_HANDLE;
        m_physicalDevice = VK_NULL_HANDLE;
        m_graphicsQueueFamilyIndex = InvalidQueueFamily;
        m_presentQueueFamilyIndex = InvalidQueueFamily;
        m_physicalDeviceProperties = {};
        m_validationEnabled = false;
        m_fillModeNonSolidEnabled = false;
    }

    bool VulkanContext::IsInitialized() const noexcept
    {
        return m_instance != VK_NULL_HANDLE &&
            m_physicalDevice != VK_NULL_HANDLE &&
            m_device != VK_NULL_HANDLE &&
            m_graphicsQueue != VK_NULL_HANDLE &&
            m_graphicsQueueFamilyIndex != InvalidQueueFamily &&
            (m_surface == VK_NULL_HANDLE ||
             (m_presentQueue != VK_NULL_HANDLE &&
              m_presentQueueFamilyIndex != InvalidQueueFamily));
    }

    bool VulkanContext::IsValidationEnabled() const noexcept
    {
        return m_validationEnabled;
    }

    bool VulkanContext::IsFillModeNonSolidEnabled() const noexcept
    {
        return m_fillModeNonSolidEnabled;
    }

    VkInstance VulkanContext::GetInstance() const noexcept
    {
        return m_instance;
    }

    VkPhysicalDevice VulkanContext::GetPhysicalDevice() const noexcept
    {
        return m_physicalDevice;
    }

    VkDevice VulkanContext::GetDevice() const noexcept
    {
        return m_device;
    }

    VkQueue VulkanContext::GetGraphicsQueue() const noexcept
    {
        return m_graphicsQueue;
    }

    VkQueue VulkanContext::GetPresentQueue() const noexcept
    {
        return m_presentQueue;
    }

    VkSurfaceKHR VulkanContext::GetSurface() const noexcept
    {
        return m_surface;
    }

    bool VulkanContext::SupportsPresentation() const noexcept
    {
        return m_surface != VK_NULL_HANDLE &&
            m_presentQueue != VK_NULL_HANDLE;
    }

    std::uint32_t VulkanContext::GetGraphicsQueueFamilyIndex() const noexcept
    {
        return m_graphicsQueueFamilyIndex;
    }

    std::uint32_t VulkanContext::GetPresentQueueFamilyIndex() const noexcept
    {
        return m_presentQueueFamilyIndex;
    }

    const VkPhysicalDeviceProperties&
    VulkanContext::GetPhysicalDeviceProperties() const noexcept
    {
        return m_physicalDeviceProperties;
    }

    bool VulkanContext::Submit(
        std::span<const VkCommandBuffer> commandBuffers,
        std::span<const VkSemaphore> waitSemaphores,
        std::span<const VkPipelineStageFlags> waitStageMasks,
        std::span<const VkSemaphore> signalSemaphores,
        VkFence fence,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot submit work through an uninitialized Vulkan context.";
            return false;
        }

        if (commandBuffers.empty())
        {
            error = "Queue submission requires at least one command buffer.";
            return false;
        }

        if (waitSemaphores.size() != waitStageMasks.size())
        {
            error = "Wait semaphore and pipeline stage counts must match.";
            return false;
        }

        constexpr std::size_t maxCount =
            static_cast<std::size_t>(
                std::numeric_limits<std::uint32_t>::max()
            );

        if (commandBuffers.size() > maxCount ||
            waitSemaphores.size() > maxCount ||
            signalSemaphores.size() > maxCount)
        {
            error = "Queue submission contains too many Vulkan objects.";
            return false;
        }

        for (VkCommandBuffer commandBuffer : commandBuffers)
        {
            if (commandBuffer == VK_NULL_HANDLE)
            {
                error = "Queue submission contains a null command buffer.";
                return false;
            }
        }

        for (std::size_t index = 0U;
             index < waitSemaphores.size();
             ++index)
        {
            if (waitSemaphores[index] == VK_NULL_HANDLE ||
                waitStageMasks[index] == 0U)
            {
                error = "Queue submission contains an invalid wait semaphore or stage mask.";
                return false;
            }
        }

        for (VkSemaphore semaphore : signalSemaphores)
        {
            if (semaphore == VK_NULL_HANDLE)
            {
                error = "Queue submission contains a null signal semaphore.";
                return false;
            }
        }

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount =
            static_cast<std::uint32_t>(waitSemaphores.size());
        submitInfo.pWaitSemaphores =
            waitSemaphores.empty() ? nullptr : waitSemaphores.data();
        submitInfo.pWaitDstStageMask =
            waitStageMasks.empty() ? nullptr : waitStageMasks.data();
        submitInfo.commandBufferCount =
            static_cast<std::uint32_t>(commandBuffers.size());
        submitInfo.pCommandBuffers = commandBuffers.data();
        submitInfo.signalSemaphoreCount =
            static_cast<std::uint32_t>(signalSemaphores.size());
        submitInfo.pSignalSemaphores =
            signalSemaphores.empty() ? nullptr : signalSemaphores.data();

        std::lock_guard<std::mutex> queueLock(m_graphicsQueueMutex);

        if (!IsInitialized())
        {
            error = "Vulkan context was shut down before queue submission.";
            return false;
        }

        const VkResult result = vkQueueSubmit(
            m_graphicsQueue,
            1U,
            &submitInfo,
            fence
        );

        if (result != VK_SUCCESS)
        {
            error = VkError("vkQueueSubmit", result);
            return false;
        }

        return true;
    }

    bool VulkanContext::Present(
        const VkPresentInfoKHR& presentInfo,
        VkResult& presentResult,
        std::string& error
    )
    {
        error.clear();
        presentResult = VK_ERROR_INITIALIZATION_FAILED;

        if (!IsInitialized() || !SupportsPresentation())
        {
            error = "Cannot present through a Vulkan context without presentation support.";
            return false;
        }

        if (presentInfo.swapchainCount == 0U ||
            presentInfo.pSwapchains == nullptr ||
            presentInfo.pImageIndices == nullptr)
        {
            error = "Vulkan presentation requires at least one valid swapchain image.";
            return false;
        }

        for (std::uint32_t index = 0U;
             index < presentInfo.swapchainCount;
             ++index)
        {
            if (presentInfo.pSwapchains[index] == VK_NULL_HANDLE)
            {
                error = "Vulkan presentation contains a null swapchain.";
                return false;
            }
        }

        if (presentInfo.waitSemaphoreCount != 0U &&
            presentInfo.pWaitSemaphores == nullptr)
        {
            error = "Vulkan presentation wait semaphore storage is missing.";
            return false;
        }

        for (std::uint32_t index = 0U;
             index < presentInfo.waitSemaphoreCount;
             ++index)
        {
            if (presentInfo.pWaitSemaphores[index] == VK_NULL_HANDLE)
            {
                error = "Vulkan presentation contains a null wait semaphore.";
                return false;
            }
        }

        // This mutex also serializes graphics submissions. It is intentionally
        // shared even when the graphics and presentation queues differ.
        std::lock_guard<std::mutex> queueLock(m_graphicsQueueMutex);

        if (!IsInitialized() || m_presentQueue == VK_NULL_HANDLE)
        {
            error = "Vulkan presentation queue became unavailable.";
            return false;
        }

        presentResult = vkQueuePresentKHR(m_presentQueue, &presentInfo);

        if (presentResult == VK_SUCCESS ||
            presentResult == VK_SUBOPTIMAL_KHR ||
            presentResult == VK_ERROR_OUT_OF_DATE_KHR)
        {
            return true;
        }

        error = "vkQueuePresentKHR failed with VkResult " +
            std::to_string(static_cast<int>(presentResult)) + ".";
        return false;
    }

    bool VulkanContext::WaitPresentQueueIdle(std::string& error)
    {
        error.clear();

        if (!IsInitialized() || !SupportsPresentation())
        {
            error = "Cannot wait on an unavailable Vulkan presentation queue.";
            return false;
        }

        std::lock_guard<std::mutex> queueLock(m_graphicsQueueMutex);

        if (!IsInitialized() || m_presentQueue == VK_NULL_HANDLE)
        {
            error = "Vulkan presentation queue became unavailable before idle wait.";
            return false;
        }

        const VkResult result = vkQueueWaitIdle(m_presentQueue);

        if (result != VK_SUCCESS)
        {
            error = "vkQueueWaitIdle on the presentation queue failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
            return false;
        }

        return true;
    }

    bool VulkanContext::WaitGraphicsQueueIdle(std::string& error)
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot wait on an uninitialized Vulkan graphics queue.";
            return false;
        }

        std::lock_guard<std::mutex> queueLock(m_graphicsQueueMutex);

        if (!IsInitialized())
        {
            error = "Vulkan context was shut down before queue idle wait.";
            return false;
        }

        const VkResult result = vkQueueWaitIdle(m_graphicsQueue);

        if (result != VK_SUCCESS)
        {
            error = VkError("vkQueueWaitIdle", result);
            return false;
        }

        return true;
    }

}
