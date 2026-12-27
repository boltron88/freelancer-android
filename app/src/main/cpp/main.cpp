#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define LOG_TAG "FLANDROID"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

std::atomic<bool> g_running{false};
std::atomic<bool> g_resizeRequested{false};
std::atomic<uint32_t> g_windowWidth{0};
std::atomic<uint32_t> g_windowHeight{0};
std::atomic<uint64_t> g_frameCount{0};
std::thread g_thread;
std::mutex g_infoMutex;
std::string g_gpuInfo;

const char* vkResultName(VkResult r) {
    switch (r) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_NOT_READY: return "VK_NOT_READY";
        case VK_TIMEOUT: return "VK_TIMEOUT";
        case VK_EVENT_SET: return "VK_EVENT_SET";
        case VK_EVENT_RESET: return "VK_EVENT_RESET";
        case VK_INCOMPLETE: return "VK_INCOMPLETE";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
        case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
        case VK_ERROR_INCOMPATIBLE_DISPLAY_KHR: return "VK_ERROR_INCOMPATIBLE_DISPLAY_KHR";
        case VK_ERROR_VALIDATION_FAILED_EXT: return "VK_ERROR_VALIDATION_FAILED_EXT";
        default: return "VK_ERROR_UNKNOWN";
    }
}

bool vkOk(VkResult r, const char* what) {
    if (r == VK_SUCCESS) return true;
    LOGE("%s failed: %s (%d)", what, vkResultName(r), static_cast<int>(r));
    return false;
}

void setGpuInfo(const std::string& info) {
    std::lock_guard<std::mutex> lock(g_infoMutex);
    g_gpuInfo = info;
}

bool extensionSupported(const std::vector<VkExtensionProperties>& exts, const char* name) {
    for (const auto& e : exts) {
        if (std::strcmp(e.extensionName, name) == 0) return true;
    }
    return false;
}

struct Renderer {
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D extent{0, 0};
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkSemaphore imageAvailable = VK_NULL_HANDLE;
    VkSemaphore renderFinished = VK_NULL_HANDLE;
    VkFence inFlight = VK_NULL_HANDLE;
    std::vector<VkImageView> imageViews;
    std::vector<VkFramebuffer> framebuffers;
};

void destroySwapchainResources(Renderer& r) {
    for (VkFramebuffer fb : r.framebuffers) {
        vkDestroyFramebuffer(r.device, fb, nullptr);
    }
    r.framebuffers.clear();
    for (VkImageView view : r.imageViews) {
        vkDestroyImageView(r.device, view, nullptr);
    }
    r.imageViews.clear();
    if (r.renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(r.device, r.renderPass, nullptr);
        r.renderPass = VK_NULL_HANDLE;
    }
    if (r.swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(r.device, r.swapchain, nullptr);
        r.swapchain = VK_NULL_HANDLE;
    }
}

void destroyRenderer(Renderer& r) {
    if (r.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(r.device);
        destroySwapchainResources(r);
        if (r.inFlight != VK_NULL_HANDLE) vkDestroyFence(r.device, r.inFlight, nullptr);
        if (r.renderFinished != VK_NULL_HANDLE) vkDestroySemaphore(r.device, r.renderFinished, nullptr);
        if (r.imageAvailable != VK_NULL_HANDLE) vkDestroySemaphore(r.device, r.imageAvailable, nullptr);
        if (r.commandPool != VK_NULL_HANDLE) vkDestroyCommandPool(r.device, r.commandPool, nullptr);
        vkDestroyDevice(r.device, nullptr);
    }
    if (r.surface != VK_NULL_HANDLE && r.instance != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(r.instance, r.surface, nullptr);
    }
    if (r.instance != VK_NULL_HANDLE) {
        vkDestroyInstance(r.instance, nullptr);
    }
    r = Renderer{};
}

bool createInstance(Renderer& r) {
    uint32_t extCount = 0;
    VkResult res = vkEnumerateInstanceExtensionProperties(nullptr, &extCount, nullptr);
    if (!vkOk(res, "vkEnumerateInstanceExtensionProperties(count)")) return false;
    std::vector<VkExtensionProperties> available(extCount);
    if (extCount > 0) {
        res = vkEnumerateInstanceExtensionProperties(nullptr, &extCount, available.data());
        if (!vkOk(res, "vkEnumerateInstanceExtensionProperties(list)")) return false;
    }
    const char* wanted[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
    };
    std::vector<const char*> enabled;
    for (const char* name : wanted) {
        if (!extensionSupported(available, name)) {
            LOGE("Missing required instance extension: %s", name);
            setGpuInfo(std::string("Error: missing Vulkan instance extension ") + name);
            return false;
        }
        enabled.push_back(name);
    }

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FreelancerVulkanSpike";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "freelancer-android";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &appInfo;
    ci.enabledExtensionCount = static_cast<uint32_t>(enabled.size());
    ci.ppEnabledExtensionNames = enabled.data();
    res = vkCreateInstance(&ci, nullptr, &r.instance);
    return vkOk(res, "vkCreateInstance");
}

bool createSurface(Renderer& r, ANativeWindow* window) {
    VkAndroidSurfaceCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    ci.window = window;
    return vkOk(vkCreateAndroidSurfaceKHR(r.instance, &ci, nullptr, &r.surface),
                "vkCreateAndroidSurfaceKHR");
}

bool pickPhysicalDevice(Renderer& r) {
    uint32_t count = 0;
    VkResult res = vkEnumeratePhysicalDevices(r.instance, &count, nullptr);
    if (!vkOk(res, "vkEnumeratePhysicalDevices(count)")) return false;
    if (count == 0) {
        LOGE("No Vulkan physical devices");
        setGpuInfo("Error: no Vulkan physical device");
        return false;
    }
    std::vector<VkPhysicalDevice> devices(count);
    res = vkEnumeratePhysicalDevices(r.instance, &count, devices.data());
    if (!vkOk(res, "vkEnumeratePhysicalDevices(list)")) return false;

    for (VkPhysicalDevice dev : devices) {
        uint32_t qCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(qCount);
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, families.data());
        for (uint32_t i = 0; i < qCount; ++i) {
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) continue;
            VkBool32 present = VK_FALSE;
            res = vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, r.surface, &present);
            if (res == VK_SUCCESS && present == VK_TRUE) {
                r.physicalDevice = dev;
                r.queueFamily = i;
                return true;
            }
        }
    }
    LOGE("No Vulkan device with graphics + present queue");
    setGpuInfo("Error: no Vulkan device with graphics + present queue");
    return false;
}

bool createLogicalDevice(Renderer& r, bool enableDriverProperties) {
    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = r.queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;

    std::vector<const char*> exts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (enableDriverProperties) {
        exts.push_back(VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME);
    }
    VkPhysicalDeviceFeatures features{};
    VkDeviceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    ci.queueCreateInfoCount = 1;
    ci.pQueueCreateInfos = &qci;
    ci.enabledExtensionCount = static_cast<uint32_t>(exts.size());
    ci.ppEnabledExtensionNames = exts.data();
    ci.pEnabledFeatures = &features;
    VkResult res = vkCreateDevice(r.physicalDevice, &ci, nullptr, &r.device);
    if (!vkOk(res, "vkCreateDevice")) return false;
    vkGetDeviceQueue(r.device, r.queueFamily, 0, &r.queue);
    return true;
}

VkFormat chooseFormat(const std::vector<VkSurfaceFormatKHR>& formats) {
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_R8G8B8A8_UNORM || f.format == VK_FORMAT_B8G8R8A8_UNORM) {
            return f.format;
        }
    }
    return formats.empty() ? VK_FORMAT_B8G8R8A8_UNORM : formats[0].format;
}

VkCompositeAlphaFlagBitsKHR chooseCompositeAlpha(VkCompositeAlphaFlagsKHR supported) {
    const VkCompositeAlphaFlagBitsKHR candidates[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
    };
    for (auto c : candidates) {
        if (supported & c) return c;
    }
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

VkPresentModeKHR choosePresentMode(const std::vector<VkPresentModeKHR>& modes) {
    for (auto m : modes) {
        if (m == VK_PRESENT_MODE_FIFO_KHR) return m;
    }
    return modes.empty() ? VK_PRESENT_MODE_FIFO_KHR : modes[0];
}

const char* formatName(VkFormat f) {
    switch (f) {
        case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
        case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
        case VK_FORMAT_R8G8B8A8_SRGB: return "R8G8B8A8_SRGB";
        case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
        default: return "other";
    }
}

bool createRenderPass(Renderer& r) {
    VkAttachmentDescription color{};
    color.format = r.format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorRef{};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.srcAccessMask = 0;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ci.attachmentCount = 1;
    ci.pAttachments = &color;
    ci.subpassCount = 1;
    ci.pSubpasses = &subpass;
    ci.dependencyCount = 1;
    ci.pDependencies = &dep;
    return vkOk(vkCreateRenderPass(r.device, &ci, nullptr, &r.renderPass), "vkCreateRenderPass");
}

bool createSwapchain(Renderer& r) {
    VkSurfaceCapabilitiesKHR caps{};
    VkResult res = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(r.physicalDevice, r.surface, &caps);
    if (!vkOk(res, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR")) return false;

    uint32_t formatCount = 0;
    res = vkGetPhysicalDeviceSurfaceFormatsKHR(r.physicalDevice, r.surface, &formatCount, nullptr);
    if (!vkOk(res, "vkGetPhysicalDeviceSurfaceFormatsKHR(count)") || formatCount == 0) return false;
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    res = vkGetPhysicalDeviceSurfaceFormatsKHR(r.physicalDevice, r.surface, &formatCount, formats.data());
    if (!vkOk(res, "vkGetPhysicalDeviceSurfaceFormatsKHR(list)")) return false;
    r.format = chooseFormat(formats);

    uint32_t modeCount = 0;
    res = vkGetPhysicalDeviceSurfacePresentModesKHR(r.physicalDevice, r.surface, &modeCount, nullptr);
    if (!vkOk(res, "vkGetPhysicalDeviceSurfacePresentModesKHR(count)") || modeCount == 0) return false;
    std::vector<VkPresentModeKHR> modes(modeCount);
    res = vkGetPhysicalDeviceSurfacePresentModesKHR(r.physicalDevice, r.surface, &modeCount, modes.data());
    if (!vkOk(res, "vkGetPhysicalDeviceSurfacePresentModesKHR(list)")) return false;
    VkPresentModeKHR presentMode = choosePresentMode(modes);

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu || extent.height == 0xFFFFFFFFu) {
        uint32_t w = std::max(1u, g_windowWidth.load());
        uint32_t h = std::max(1u, g_windowHeight.load());
        extent.width = std::clamp(w, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp(h, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
        LOGE("Invalid swapchain extent %ux%u", extent.width, extent.height);
        return false;
    }
    r.extent = extent;

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
        imageCount = caps.maxImageCount;
    }

    VkSwapchainCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    ci.surface = r.surface;
    ci.minImageCount = imageCount;
    ci.imageFormat = r.format;
    ci.imageColorSpace = formats[0].colorSpace;
    for (const auto& f : formats) {
        if (f.format == r.format) {
            ci.imageColorSpace = f.colorSpace;
            break;
        }
    }
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = chooseCompositeAlpha(caps.supportedCompositeAlpha);
    ci.presentMode = presentMode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = VK_NULL_HANDLE;
    res = vkCreateSwapchainKHR(r.device, &ci, nullptr, &r.swapchain);
    if (!vkOk(res, "vkCreateSwapchainKHR")) return false;

    uint32_t imageCountActual = 0;
    res = vkGetSwapchainImagesKHR(r.device, r.swapchain, &imageCountActual, nullptr);
    if (!vkOk(res, "vkGetSwapchainImagesKHR(count)")) return false;
    std::vector<VkImage> images(imageCountActual);
    res = vkGetSwapchainImagesKHR(r.device, r.swapchain, &imageCountActual, images.data());
    if (!vkOk(res, "vkGetSwapchainImagesKHR(list)")) return false;

    if (!createRenderPass(r)) return false;

    VkImageViewCreateInfo viewCi{};
    viewCi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewCi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewCi.format = r.format;
    viewCi.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewCi.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewCi.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewCi.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewCi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewCi.subresourceRange.baseMipLevel = 0;
    viewCi.subresourceRange.levelCount = 1;
    viewCi.subresourceRange.baseArrayLayer = 0;
    viewCi.subresourceRange.layerCount = 1;

    r.imageViews.resize(images.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < images.size(); ++i) {
        viewCi.image = images[i];
        res = vkCreateImageView(r.device, &viewCi, nullptr, &r.imageViews[i]);
        if (!vkOk(res, "vkCreateImageView")) return false;
    }

    VkFramebufferCreateInfo fbCi{};
    fbCi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbCi.renderPass = r.renderPass;
    fbCi.width = extent.width;
    fbCi.height = extent.height;
    fbCi.layers = 1;
    r.framebuffers.resize(images.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < images.size(); ++i) {
        fbCi.attachmentCount = 1;
        fbCi.pAttachments = &r.imageViews[i];
        res = vkCreateFramebuffer(r.device, &fbCi, nullptr, &r.framebuffers[i]);
        if (!vkOk(res, "vkCreateFramebuffer")) return false;
    }

    LOGI("Swapchain created: %ux%u format=%s (%d) images=%zu presentMode=%d",
         extent.width, extent.height, formatName(r.format), static_cast<int>(r.format),
         images.size(), static_cast<int>(presentMode));
    return true;
}

bool recreateSwapchain(Renderer& r) {
    vkDeviceWaitIdle(r.device);
    destroySwapchainResources(r);
    return createSwapchain(r);
}

bool createCommandsAndSync(Renderer& r) {
    VkCommandPoolCreateInfo poolCi{};
    poolCi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolCi.queueFamilyIndex = r.queueFamily;
    VkResult res = vkCreateCommandPool(r.device, &poolCi, nullptr, &r.commandPool);
    if (!vkOk(res, "vkCreateCommandPool")) return false;

    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = r.commandPool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    res = vkAllocateCommandBuffers(r.device, &alloc, &r.commandBuffer);
    if (!vkOk(res, "vkAllocateCommandBuffers")) return false;

    VkSemaphoreCreateInfo semCi{};
    semCi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    res = vkCreateSemaphore(r.device, &semCi, nullptr, &r.imageAvailable);
    if (!vkOk(res, "vkCreateSemaphore(imageAvailable)")) return false;
    res = vkCreateSemaphore(r.device, &semCi, nullptr, &r.renderFinished);
    if (!vkOk(res, "vkCreateSemaphore(renderFinished)")) return false;

    VkFenceCreateInfo fenceCi{};
    fenceCi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    res = vkCreateFence(r.device, &fenceCi, nullptr, &r.inFlight);
    return vkOk(res, "vkCreateFence");
}

void hsvToRgb(float h, float s, float v, float out[3]) {
    float h6 = std::fmod(h * 6.0f, 6.0f);
    if (h6 < 0.0f) h6 += 6.0f;
    int i = static_cast<int>(h6);
    float f = h6 - static_cast<float>(i);
    float p = v * (1.0f - s);
    float q = v * (1.0f - f * s);
    float t = v * (1.0f - (1.0f - f) * s);
    switch (i) {
        case 0: out[0] = v; out[1] = t; out[2] = p; break;
        case 1: out[0] = q; out[1] = v; out[2] = p; break;
        case 2: out[0] = p; out[1] = v; out[2] = t; break;
        case 3: out[0] = p; out[1] = q; out[2] = v; break;
        case 4: out[0] = t; out[1] = p; out[2] = v; break;
        default: out[0] = v; out[1] = p; out[2] = q; break;
    }
}

bool renderFrame(Renderer& r, uint64_t& frame, std::chrono::steady_clock::time_point start) {
    uint32_t imageIndex = 0;
    VkResult res = vkAcquireNextImageKHR(r.device, r.swapchain, UINT64_MAX,
                                         r.imageAvailable, VK_NULL_HANDLE, &imageIndex);
    if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR) {
        LOGI("vkAcquireNextImageKHR returned %s, recreating swapchain", vkResultName(res));
        return recreateSwapchain(r);
    }
    if (!vkOk(res, "vkAcquireNextImageKHR")) return false;

    vkResetFences(r.device, 1, &r.inFlight);
    vkResetCommandBuffer(r.commandBuffer, 0);

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (!vkOk(vkBeginCommandBuffer(r.commandBuffer, &begin), "vkBeginCommandBuffer")) return false;

    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    float hue = static_cast<float>(std::fmod(t * 0.25, 1.0));
    VkClearValue clear{};
    hsvToRgb(hue, 1.0f, 1.0f, clear.color.float32);

    VkRenderPassBeginInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp.renderPass = r.renderPass;
    rp.framebuffer = r.framebuffers[imageIndex];
    rp.renderArea.offset = {0, 0};
    rp.renderArea.extent = r.extent;
    rp.clearValueCount = 1;
    rp.pClearValues = &clear;
    vkCmdBeginRenderPass(r.commandBuffer, &rp, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(r.commandBuffer);
    if (!vkOk(vkEndCommandBuffer(r.commandBuffer), "vkEndCommandBuffer")) return false;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &r.imageAvailable;
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &r.commandBuffer;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &r.renderFinished;
    if (!vkOk(vkQueueSubmit(r.queue, 1, &submit, r.inFlight), "vkQueueSubmit")) return false;
    if (!vkOk(vkWaitForFences(r.device, 1, &r.inFlight, VK_TRUE, UINT64_MAX), "vkWaitForFences")) {
        return false;
    }

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &r.renderFinished;
    present.swapchainCount = 1;
    present.pSwapchains = &r.swapchain;
    present.pImageIndices = &imageIndex;
    res = vkQueuePresentKHR(r.queue, &present);
    if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR) {
        LOGI("vkQueuePresentKHR returned %s, recreating swapchain", vkResultName(res));
        return recreateSwapchain(r);
    }
    if (!vkOk(res, "vkQueuePresentKHR")) return false;
    // Keep semaphore reuse safe: present must finish waiting before next frame.
    vkQueueWaitIdle(r.queue);

    g_frameCount.fetch_add(1);
    ++frame;
    if (frame == 1 || frame % 120 == 0) {
        LOGI("Presented frame %llu (extent %ux%u, hue %.3f)",
             static_cast<unsigned long long>(frame), r.extent.width, r.extent.height, hue);
    }
    return true;
}

void renderThread(ANativeWindow* window) {
    Renderer r;
    auto start = std::chrono::steady_clock::now();

    if (!createInstance(r)) goto cleanup;
    if (!createSurface(r, window)) goto cleanup;
    if (!pickPhysicalDevice(r)) goto cleanup;

    {
        uint32_t extCount = 0;
        VkResult res = vkEnumerateDeviceExtensionProperties(r.physicalDevice, nullptr, &extCount, nullptr);
        if (!vkOk(res, "vkEnumerateDeviceExtensionProperties(count)")) goto cleanup;
        std::vector<VkExtensionProperties> exts(extCount);
        if (extCount > 0) {
            res = vkEnumerateDeviceExtensionProperties(r.physicalDevice, nullptr, &extCount, exts.data());
            if (!vkOk(res, "vkEnumerateDeviceExtensionProperties(list)")) goto cleanup;
        }
        if (!extensionSupported(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            LOGE("Missing device extension %s", VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            setGpuInfo(std::string("Error: missing ") + VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            goto cleanup;
        }
        bool hasDriverProps = extensionSupported(exts, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME);
        auto getProps2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
                vkGetInstanceProcAddr(r.instance, "vkGetPhysicalDeviceProperties2"));
        if (!getProps2) hasDriverProps = false;

        VkPhysicalDeviceDriverProperties driverProps{};
        driverProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 props2{};
        props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        if (hasDriverProps) props2.pNext = &driverProps;
        if (getProps2) {
            getProps2(r.physicalDevice, &props2);
        } else {
            vkGetPhysicalDeviceProperties(r.physicalDevice, &props2.properties);
        }
        const VkPhysicalDeviceProperties& props = props2.properties;

        char buf[1024];
        uint32_t apiMajor = VK_API_VERSION_MAJOR(props.apiVersion);
        uint32_t apiMinor = VK_API_VERSION_MINOR(props.apiVersion);
        uint32_t apiPatch = VK_API_VERSION_PATCH(props.apiVersion);
        if (hasDriverProps) {
            std::snprintf(buf, sizeof(buf),
                          "GPU: %s | driver: %s (%s) | driverVersion: 0x%08x | Vulkan %u.%u.%u | vendor 0x%04x device 0x%04x",
                          props.deviceName, driverProps.driverName, driverProps.driverInfo,
                          props.driverVersion, apiMajor, apiMinor, apiPatch,
                          props.vendorID, props.deviceID);
        } else {
            std::snprintf(buf, sizeof(buf),
                          "GPU: %s | driverVersion: 0x%08x | Vulkan %u.%u.%u | vendor 0x%04x device 0x%04x",
                          props.deviceName, props.driverVersion,
                          apiMajor, apiMinor, apiPatch, props.vendorID, props.deviceID);
        }
        for (char* p = buf; *p; ++p) {
            if (*p == '\n' || *p == '\r') *p = ' ';
        }
        LOGI("%s", buf);
        setGpuInfo(buf);

        if (!createLogicalDevice(r, hasDriverProps)) goto cleanup;
    }

    if (!createSwapchain(r)) goto cleanup;
    if (!createCommandsAndSync(r)) goto cleanup;

    {
        uint64_t frame = 0;
        while (g_running.load()) {
            if (g_resizeRequested.exchange(false)) {
                LOGI("Surface resized to %ux%u, recreating swapchain",
                     g_windowWidth.load(), g_windowHeight.load());
                if (!recreateSwapchain(r)) break;
            }
            if (!renderFrame(r, frame, start)) break;
        }
    }

cleanup:
    destroyRenderer(r);
    LOGI("Render thread stopped after %llu presented frames",
         static_cast<unsigned long long>(g_frameCount.load()));
    ANativeWindow_release(window);
    g_running.store(false);
}

void stopThread() {
    g_running.store(false);
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

}  // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSurfaceCreated(
    JNIEnv* env, jclass, jobject surface, jint width, jint height) {
    stopThread();
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) {
        LOGE("ANativeWindow_fromSurface returned null");
        setGpuInfo("Error: ANativeWindow_fromSurface returned null");
        return;
    }
    g_windowWidth.store(static_cast<uint32_t>(width > 0 ? width : 0));
    g_windowHeight.store(static_cast<uint32_t>(height > 0 ? height : 0));
    g_resizeRequested.store(false);
    g_running.store(true);
    g_thread = std::thread(renderThread, window);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSurfaceChanged(
    JNIEnv*, jclass, jint width, jint height) {
    if (width > 0) g_windowWidth.store(static_cast<uint32_t>(width));
    if (height > 0) g_windowHeight.store(static_cast<uint32_t>(height));
    g_resizeRequested.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSurfaceDestroyed(JNIEnv*, jclass) {
    stopThread();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetGpuInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_gpuInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_freelancer_android_MainActivity_nativeGetFrameCount(JNIEnv*, jclass) {
    return static_cast<jlong>(g_frameCount.load());
}
