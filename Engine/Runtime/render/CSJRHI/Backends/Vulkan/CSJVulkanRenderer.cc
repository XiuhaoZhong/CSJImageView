#include "CSJVulkanRenderer.h"

#include <iostream>
#include <fstream>
#include <set>
#include <algorithm>
#include <thread>
#include <chrono>
#include <array>

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef __APPLE__
#include <vulkan/vulkan_macos.h>
#endif

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "stb_image.h"

#include "CSJLogger.h"

#include "CSJImageRenderable.h"
#include "CSJYUVRenderable.h"
#include "CSJPostProcessRenderable.h"

namespace csjrhi {

const int MAX_FRAMES_IN_FLIGHT = 2;

// debug callback
static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT,
                                                    VkDebugUtilsMessageTypeFlagsEXT,
                                                    const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
                                                    void *pUserData) {
    std::cerr << "validation layer: " << pCallbackData->pMessage << std::endl;
    return VK_FALSE;
}

CSJVulkanRenderer::~CSJVulkanRenderer() {

}

void CSJVulkanRenderer::setUIPass(ICSJUIPass *uiPass) {
    m_pUIPass = uiPass;
}

bool CSJVulkanRenderer::Init(void *windowHandle, int width, int height) {
    if (!windowHandle || width == 0 || height == 0) {
        return false;
    }

    //m_pWindow = windowHandle;

    m_renderType = CSJRenderType::Renderable;

    initVulkan();

    std::cout << "CSJVulkan Renderer initialize success." << std::endl;
    return true;
}

bool CSJVulkanRenderer::initialize(void *instance, void *windowSurface, std::array<int, 2> windowSize) {
    m_VkInstance = static_cast<VkInstance>(instance);
    m_surface = static_cast<VkSurfaceKHR>(windowSurface);
    m_windowWidth = windowSize[0];
    m_windowHeight = windowSize[1];

    m_renderType = CSJRenderType::Renderable;

    initVulkan();

    std::cout << "CSJVulkan Renderer initialize success." << std::endl;

    return true;
}

void CSJVulkanRenderer::setWindowSurface(void *windowSurface) {
    m_surface = static_cast<VkSurfaceKHR>(windowSurface);
}

void CSJVulkanRenderer::Shutdown() {
    std::cout << "CSJVulkan Renderer shutdown." << std::endl;

    cleanup();
}

void CSJVulkanRenderer::Resize(int width, int height) {
    recreateSwapChain();
}

void CSJVulkanRenderer::Render(float timeStamp) {
    if (m_bNeedRecreateSwapChain) {
        std::cout << "Recreate swapchain" << std::endl;
        auto s = getCurrentWindowSize();
        std::cout << "New Size: " << s[0] << "x" << s[1] << std::endl;
        m_windowWidth = s[0];
        m_windowHeight = s[1];
        recreateSwapChain();
        m_bNeedRecreateSwapChain = false;
        return ;
    }

    drawFrame(timeStamp);
}

void CSJVulkanRenderer::WaitIdle() {

}

uint32_t CSJVulkanRenderer::CreateTexture(int width, int height, int format, const void *data) {
    return 0;
}

void CSJVulkanRenderer::DestroyTexture(uint32_t textureId) {

}

void CSJVulkanRenderer::UpdateTexture(uint32_t textureId, const void *data) {
}

void CSJVulkanRenderer::setPostProcessEffect(CSJEffectParams effectParams) {
    if (!m_postProcessRenderable) {
        return ;
    }

    auto postProcessRenderable = std::dynamic_pointer_cast<CSJPostProcessRenderable>(m_postProcessRenderable);
    postProcessRenderable->setEffectParam(effectParams);
}

void CSJVulkanRenderer::setRenderRect(std::array<uint32_t, 4> size) {
    m_renderRect = size;
}

std::string CSJVulkanRenderer::GetBackendName() const {
    return std::string();
}

float CSJVulkanRenderer::GetLastFrameTime() const {
    return 0.0f;
}

const CSJRendererCapabilities &CSJVulkanRenderer::GetCapabilities() const {
    // TODO: insert return statement here
    return m_renderCaps;
}

CSJUIPassContext CSJVulkanRenderer::getUIRenderContext() {
    CSJUIPassContext context;

    context.instance       = reinterpret_cast<void*>(m_VkInstance);
    context.device         = reinterpret_cast<void*>(m_device);
    context.physicalDevice = reinterpret_cast<void*>(m_physical_device);
    context.descriptorPool = reinterpret_cast<void*>(m_descriptor_pool_for_ui);
    context.queue          = reinterpret_cast<void *>(m_graphics_queue);
    context.renderPass     = reinterpret_cast<void *>(m_render_pass);

    QueueFamilyIndices queueFamilyIndices = findQueueFamilies(m_physical_device);
    context.queueFamilyIndex = queueFamilyIndices.m_graphics_family.value();

    return context;
}

void *CSJVulkanRenderer::GetRendererInstance() const
{
    return reinterpret_cast<void *>(m_VkInstance);
}

void *CSJVulkanRenderer::GetPhysicalDevice() const {
    return reinterpret_cast<void *>(m_physical_device);
}

void *CSJVulkanRenderer::GetDevice() const {
    return reinterpret_cast<void *>(m_device);
}

void *CSJVulkanRenderer::GetQueue() const {
    return reinterpret_cast<void *>(m_graphics_queue);
}

void *CSJVulkanRenderer::GetRenderPass() const {
    return reinterpret_cast<void *>(m_render_pass);
}

void *CSJVulkanRenderer::GetCurrentCommandBuffer() const {
    return reinterpret_cast<void *>(getCommandBuffer());
}

void *CSJVulkanRenderer::GetDescriptorPool() const {
    // TODO: create a specific descriptor pool for UI rendering.
    return reinterpret_cast<void *>(m_descriptor_pool_for_ui);
}

uint32_t CSJVulkanRenderer::GetQueueFamilyIndex() {
    QueueFamilyIndices queueFamilyIndices = findQueueFamilies(m_physical_device);
    return queueFamilyIndices.m_graphics_family.value();
}

void CSJVulkanRenderer::initVulkan() {
    pickPhysicalDevice();
    createLogicalDevice();
    createSwapChain();
    createImageViews();
    createRenderPass();
    createFrameBuffers();
    createCommandPool();
    createCommandBuffer();
    // createCommonDescriptorPool();

    createHelperResources();
    
    if (m_renderType == CSJRenderType::Renderable) {
        createDescriptorPoolForRenderables();
        initForRenderables();
    }

    createSyncObjects();

    createDescriptorPoolForUI();
}

std::array<int, 2> CSJVulkanRenderer::getCurrentWindowSize() {
    VkSurfaceCapabilitiesKHR capas{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physical_device, m_surface, &capas);
    if (capas.currentExtent.width != UINT32_MAX) {
        return {(int)capas.currentExtent.width, (int)capas.currentExtent.height};
    }

    return {0, 0};
}

void CSJVulkanRenderer::cleanup() {

    if (m_device == VK_NULL_HANDLE) {
        return ;
    }

    vkDeviceWaitIdle(m_device);

    if (m_enable_validation_Layers) {
        
    }

    if (m_pUIPass) {
        m_pUIPass->shutdown();
    }

    cleanupSwapChain();

    vkDestroyRenderPass(m_device, m_render_pass, nullptr);

    vkDestroyDescriptorPool(m_device, m_descriptor_pool, nullptr);
    vkDestroyDescriptorPool(m_device, m_descripotrPoolForRenderables, nullptr);
    if (m_descriptor_pool_for_ui) {
        vkDestroyDescriptorPool(m_device, m_descriptor_pool_for_ui, nullptr);
    }

    if (m_renderType == CSJRenderType::Renderable) {
        auto it = m_renderables.begin();
        while (it != m_renderables.end() ) {
            (*it)->unInit();
            it++;
        }
    }

    if (m_postProcessRenderable) {
        m_postProcessRenderable->unInit();
    }

    destroyHelperResources();

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        vkDestroySemaphore(m_device, m_render_finish_semas[i], nullptr);
        vkDestroySemaphore(m_device, m_image_available_semas[i], nullptr);
        vkDestroyFence(m_device, m_in_flight_fences[i], nullptr);
    }

    vkDestroyCommandPool(m_device, m_command_pool, nullptr);

    vkDestroyDevice(m_device, nullptr);

    // m_surface = VK_NULL_HANDLE;
    // m_VkInstance = VK_NULL_HANDLE;
}

void CSJVulkanRenderer::cleanupSwapChain() {
    for (auto framebuffer : m_swapchain_frame_buffers) {
        vkDestroyFramebuffer(m_device, framebuffer, nullptr);
    }

    for (auto imageView : m_swapchain_imageViews) {
        vkDestroyImageView(m_device, imageView, nullptr);
    }

    vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
}

void CSJVulkanRenderer::createInstance() {
    if (m_enable_validation_Layers && !checkValidationLayerSupport()) {
        return;
    }

    // The followed info is mainly for debug tools such as RenderDoc and so on.
    // Remvoing the appInfo doesn't influence the rendering functionality.
    VkApplicationInfo appInfo{};
    appInfo.sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName   = "CSJVulkanRenderer";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName        = "CSJVulkanRenderer";
    appInfo.engineVersion      = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion         = VK_API_VERSION_1_0;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo        = &appInfo;
    
    auto extensions = getRequiredExtensions();
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();
#ifdef __APPLE__ 
    createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif 

    VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
    if (m_enable_validation_Layers) {
        createInfo.enabledLayerCount = static_cast<uint32_t>(m_validation_layers.size());
        createInfo.ppEnabledLayerNames = m_validation_layers.data();

        populateDebugMessengerCreateInfo(debugCreateInfo);
        createInfo.pNext = (VkDebugUtilsMessengerCreateInfoEXT *)&debugCreateInfo;
    } else {
        createInfo.enabledLayerCount = 0;
        createInfo.pNext = nullptr;
    }

    VkResult result = vkCreateInstance(&createInfo, nullptr, &m_VkInstance);
    if (result != VK_SUCCESS) {
        throw std::runtime_error("failed to create instance!");
    }
}

bool CSJVulkanRenderer::checkValidationLayerSupport() {
    uint32_t layerCount;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

    std::vector<VkLayerProperties> availableLayers(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

    for (const char *layerName : m_validation_layers) {
        bool layerFound = false;

        for (const auto &layerProperties : availableLayers) {
            if (strcmp(layerName, layerProperties.layerName) == 0) {
                layerFound = true;
                break;
            }
        }

        if (!layerFound) {
            return false;
        }
    }

    return true;
}

std::vector<const char *> CSJVulkanRenderer::getRequiredExtensions() {
    std::vector<const char *> extensions;

    extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);

    if (m_enable_validation_Layers || m_enable_debug_utils_label) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

#ifdef _WIN32
    extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#elif defined(__APPLE__)
    extensions.push_back(VK_MVK_MACOS_SURFACE_EXTENSION_NAME);
#elif defined(__linux__)
    extensions.push_back(VK_KHR_XCB_SURFACE_EXTENSION_NAME);  // 或 XLIB
#endif

#if defined(__MACH__)
    extensions.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
    extensions.push_back( VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME );
#endif
    return extensions;
}

void CSJVulkanRenderer::populateDebugMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT &createInfo) {
    createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType =
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debugCallback;
    createInfo.pUserData = nullptr;
}

void CSJVulkanRenderer::pickPhysicalDevice() {
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(m_VkInstance, &deviceCount, nullptr);

    if (deviceCount == 0) {
        throw std::runtime_error("failed to find GPUs with Vulkan support!");
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(m_VkInstance, &deviceCount, devices.data());

    for (const auto &device : devices) {
        if (isDeviceSuitable(device)) {
            m_physical_device = device;
            break;
        }
    }

    if (m_physical_device == VK_NULL_HANDLE) {
        throw std::runtime_error("failed to find a suitable GPU!");
    }
}

bool CSJVulkanRenderer::isDeviceSuitable(VkPhysicalDevice device) {
    QueueFamilyIndices indices = findQueueFamilies(device);

    bool extensionsSupported = checkDeviceExtensionSupport(device);

    bool swapChainAdequate = false;
    if (extensionsSupported) {
        SwapChainSupportDetails swapChainSupport = querySwapChainSupport(device);
        swapChainAdequate = !swapChainSupport.formats.empty() && !swapChainSupport.presentModes.empty();
    }

    return indices.isComplete() && extensionsSupported && swapChainAdequate;
}

QueueFamilyIndices CSJVulkanRenderer::findQueueFamilies(VkPhysicalDevice device) {
    QueueFamilyIndices indices;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

    int i = 0;
    for (const auto& queueFamily : queueFamilies) {
        if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            indices.m_graphics_family = i;
        }

        VkBool32 presentSupport = false;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, m_surface, &presentSupport);

        if (presentSupport) {
            indices.m_present_family = i;
        }

        if (indices.isComplete()) {
            break;
        }

        i++;
    }

    return indices;
}

void CSJVulkanRenderer::createLogicalDevice() {
    QueueFamilyIndices indices = findQueueFamilies(m_physical_device);

    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    std::set<uint32_t> uniqueQueueFamilies = {
        indices.m_graphics_family.value(),
        indices.m_present_family.value()
    };

    float queuePriority = 1.0f;
    for (uint32_t queueFamily : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamily;
        queueCreateInfo.queueCount       = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority;
        queueCreateInfos.push_back(queueCreateInfo);
    }

    VkPhysicalDeviceFeatures deviceFeatures{};

    VkDeviceCreateInfo createInfo{};
    createInfo.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount    = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos       = queueCreateInfos.data();
    createInfo.pEnabledFeatures        = &deviceFeatures;
    createInfo.enabledExtensionCount   = static_cast<uint32_t>(m_device_extensions.size());
    createInfo.ppEnabledExtensionNames = m_device_extensions.data();

    if (m_enable_validation_Layers) {
        createInfo.enabledLayerCount   = static_cast<uint32_t>(m_validation_layers.size());
        createInfo.ppEnabledLayerNames = m_validation_layers.data();
    } else {
        createInfo.enabledLayerCount = 0;
    }

    if (vkCreateDevice(m_physical_device, &createInfo, nullptr, &m_device) != VK_SUCCESS) {
        throw std::runtime_error("failed to create logical device!");
    }

    vkGetDeviceQueue(m_device, indices.m_graphics_family.value(), 0, &m_graphics_queue);
    vkGetDeviceQueue(m_device, indices.m_present_family.value(), 0, &m_present_queue);
}

void CSJVulkanRenderer::createSwapChain() {
    SwapChainSupportDetails swapChainSupport = querySwapChainSupport(m_physical_device);

    VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(swapChainSupport.formats);
    VkPresentModeKHR presentMode = chooseSwapPresentMode(swapChainSupport.presentModes);
    VkExtent2D extent = chooseSwapExtent(swapChainSupport.capabilities);

    m_surfaceFormat = surfaceFormat;

    uint32_t imageCount = swapChainSupport.capabilities.minImageCount;
    if (swapChainSupport.capabilities.maxImageCount > 0 && 
        imageCount > swapChainSupport.capabilities.maxImageCount) {
        imageCount = swapChainSupport.capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = m_surface;

    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    QueueFamilyIndices indices = findQueueFamilies(m_physical_device);
    uint32_t queueFamilyIndices[] = {indices.m_graphics_family.value(), indices.m_present_family.value()};

    if (indices.m_graphics_family != indices.m_present_family) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = queueFamilyIndices;
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    createInfo.preTransform = swapChainSupport.capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;

    createInfo.oldSwapchain = VK_NULL_HANDLE;

    if (vkCreateSwapchainKHR(m_device, &createInfo, nullptr, &m_swapchain) != VK_SUCCESS) {
        throw std::runtime_error("failed to create swap chain!");
    }

    vkGetSwapchainImagesKHR(m_device, m_swapchain, &imageCount, nullptr);
    m_swapchain_images.resize(imageCount);
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &imageCount, m_swapchain_images.data());

    m_swapchain_image_format = surfaceFormat.format;
    m_swapchain_extent = extent;

    m_windowWidth = extent.width;
    m_windowHeight = extent.height;
}

void CSJVulkanRenderer::recreateSwapChain() {
    vkDeviceWaitIdle(m_device);

    if (m_windowWidth == 0 || m_windowHeight == 0) {
        m_bNeedRecreateSwapChain = true;
        return ;
    }

    cleanupSwapChain();

    createSwapChain();
    createImageViews();
    createFrameBuffers();

    //reCreateOffscreenResources();

    auto it = m_renderables.begin();
    while (it != m_renderables.end()) {
        (*it)->onResize(m_windowWidth, m_windowHeight);
        it++;
    }

    if (m_postProcessRenderable) {
        m_postProcessRenderable->onResize(m_windowWidth, m_windowHeight);
    }
}

void CSJVulkanRenderer::createImageViews() {
    m_swapchain_imageViews.resize(m_swapchain_images.size());

    for (size_t i = 0; i < m_swapchain_images.size(); i++) {
        VkImageViewCreateInfo createInfo{};
        createInfo.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        createInfo.image                           = m_swapchain_images[i];
        createInfo.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
        createInfo.format                          = m_swapchain_image_format;
        createInfo.components.r                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.g                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.b                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.a                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        createInfo.subresourceRange.baseMipLevel   = 0;
        createInfo.subresourceRange.levelCount     = 1;
        createInfo.subresourceRange.baseArrayLayer = 0;
        createInfo.subresourceRange.layerCount     = 1;

        if (vkCreateImageView(m_device, &createInfo, nullptr, &m_swapchain_imageViews[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create image views!");
        }
    }
}

std::vector<char> CSJVulkanRenderer::readFile(const std::string &filename) {
    std::ifstream file(filename, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        std::cout << "spv file: " << filename << std::endl;
        throw std::runtime_error("failed to open file");
    }

    size_t fileSize = (size_t)file.tellg();
    std::vector<char> buffer(fileSize);

    file.seekg(0);
    file.read(buffer.data(), fileSize);
    file.close();

    return buffer;
}

VkShaderModule CSJVulkanRenderer::createShaderModule(const std::vector<char> &code) {
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = code.size();
    createInfo.pCode = reinterpret_cast<const uint32_t*>(code.data());

    VkShaderModule shaderModule;
    if (vkCreateShaderModule(m_device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS) {
        throw std::runtime_error("failed to create shader module");
    }

    return shaderModule;
}

void CSJVulkanRenderer::createRenderPass() {
    VkAttachmentDescription colorAttachment{};
    colorAttachment.format          = m_swapchain_image_format;
    colorAttachment.samples         = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp          = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp         = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp   = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp  = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout   = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorAttachmentRef{};
    colorAttachmentRef.attachment = 0;
    colorAttachmentRef.layout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments    = &colorAttachmentRef;

    VkSubpassDependency dependency{};
    dependency.srcSubpass    = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass    = 0;
    dependency.srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments    = &colorAttachment;
    renderPassInfo.subpassCount    = 1;
    renderPassInfo.pSubpasses      = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies   = &dependency;

    if (vkCreateRenderPass(m_device, &renderPassInfo, nullptr, &m_render_pass) != VK_SUCCESS) {
        throw std::runtime_error("failed to create render pass!");
    }
}

void CSJVulkanRenderer::createFrameBuffers() {
    m_swapchain_frame_buffers.resize(m_swapchain_imageViews.size());

    for (size_t i = 0; i < m_swapchain_imageViews.size(); i++) {
        VkImageView attachments[] = {
            m_swapchain_imageViews[i]
        };

        VkFramebufferCreateInfo framebufferInfo{};
        framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferInfo.renderPass = m_render_pass;
        framebufferInfo.attachmentCount = 1;
        framebufferInfo.pAttachments = attachments;
        framebufferInfo.width = m_swapchain_extent.width;
        framebufferInfo.height = m_swapchain_extent.height;
        framebufferInfo.layers = 1;

        if (vkCreateFramebuffer(m_device, &framebufferInfo, nullptr, 
                                &m_swapchain_frame_buffers[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create frame buffer!");
        }
    }
}

void CSJVulkanRenderer::createCommandPool() {
    QueueFamilyIndices queueFamilyIndices = findQueueFamilies(m_physical_device);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndices.m_graphics_family.value();

    if (vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_command_pool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create command pool");
    }
}

void CSJVulkanRenderer::createCommandBuffer() {
    m_command_buffers.resize(MAX_FRAMES_IN_FLIGHT);

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = m_command_pool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = m_command_buffers.size();

    if (vkAllocateCommandBuffers(m_device, &allocInfo, m_command_buffers.data()) != VK_SUCCESS) {
        throw std::runtime_error("failed to create command buffer!");
    }
}

void CSJVulkanRenderer::recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex, float timeStamp) {
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = 0;
    beginInfo.pInheritanceInfo = nullptr;

    if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS) {
        throw std::runtime_error("failed to begin recording command buffer!");
    }

    for (auto& renderable : m_renderables) {
        renderable->updateScene(timeStamp);
    }

    m_postProcessRenderable->updateScene(timeStamp);

    CSJSpPostProcessRenderable postProcess = std::dynamic_pointer_cast<CSJPostProcessRenderable>(m_postProcessRenderable);

    postProcess->transitionOffscreenToColorAttachment(commandBuffer);

    VkRenderPassBeginInfo offscreenRenderPassInfo{};
    offscreenRenderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    offscreenRenderPassInfo.renderPass = postProcess->getOffscreenRenderPass();
    offscreenRenderPassInfo.framebuffer = postProcess->getOffscreenFramebuffer();
    offscreenRenderPassInfo.renderArea.offset = {0, 0};
    offscreenRenderPassInfo.renderArea.extent = m_swapchain_extent;

    VkClearValue clearColor                 = {{0.0f, 0.0f, 0.0f, 1.0f}};
    offscreenRenderPassInfo.clearValueCount = 1;
    offscreenRenderPassInfo.pClearValues    = &clearColor;

    vkCmdBeginRenderPass(commandBuffer, &offscreenRenderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

    for (auto& renderable : m_renderables) {
        renderable->render(nullptr, timeStamp);
    }

    vkCmdEndRenderPass(commandBuffer);

    postProcess->transitionOffscreenToShaderReadOnly(commandBuffer);

    VkRenderPassBeginInfo swapchainRenderPassInfo{};
    swapchainRenderPassInfo.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    swapchainRenderPassInfo.renderPass        = m_render_pass;
    swapchainRenderPassInfo.framebuffer       = m_swapchain_frame_buffers[imageIndex];
    swapchainRenderPassInfo.renderArea.offset = {0, 0};
    swapchainRenderPassInfo.renderArea.extent = m_swapchain_extent;

    swapchainRenderPassInfo.clearValueCount = 0;
    swapchainRenderPassInfo.pClearValues = nullptr;

    vkCmdBeginRenderPass(commandBuffer, &swapchainRenderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(m_swapchain_extent.width);
    viewport.height = static_cast<float>(m_swapchain_extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = m_swapchain_extent;

    if (m_postProcessRenderable) {
        m_postProcessRenderable->render(nullptr, 0.0);
    }

    bool skip_uipass = false;
    if (m_pUIPass && !skip_uipass) {
        m_pUIPass->render(static_cast<void *>(commandBuffer));
    }

    vkCmdEndRenderPass(commandBuffer);

    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS) {
        throw std::runtime_error("failed to crecord command");
    }
}

void CSJVulkanRenderer::createSyncObjects() {
    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    m_image_available_semas.resize(MAX_FRAMES_IN_FLIGHT);
    m_render_finish_semas.resize(MAX_FRAMES_IN_FLIGHT);
    m_in_flight_fences.resize(MAX_FRAMES_IN_FLIGHT);

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        if (vkCreateSemaphore(m_device, &semaphoreInfo, nullptr, &m_image_available_semas[i]) != VK_SUCCESS ||
            vkCreateSemaphore(m_device, &semaphoreInfo, nullptr, &m_render_finish_semas[i]) != VK_SUCCESS ||
            vkCreateFence(m_device, &fenceInfo, nullptr, &m_in_flight_fences[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create synchronization objects for a frame!");
        }
    }
}

void CSJVulkanRenderer::createDescriptorPool() {
    std::array<VkDescriptorPoolSize, 2> poolSizes{};
    poolSizes[0].type            = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    poolSizes[1].type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes    = poolSizes.data();
    poolInfo.maxSets       = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);

    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descriptor_pool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create diecriptor pool!");
    }
}

void CSJVulkanRenderer::createBuffer(VkDeviceSize size,
                                     VkBufferUsageFlags usage,
                                     VkMemoryPropertyFlags properties,
                                     VkBuffer &buffer,
                                     VkDeviceMemory &bufferMemory) {
    VkBufferCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    createInfo.size = size;
    createInfo.usage = usage;
    createInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(m_device, &createInfo, nullptr, &buffer) != VK_SUCCESS) {
        throw std::runtime_error("failed to create buffer!");
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(m_device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, properties);

    if (vkAllocateMemory(m_device, &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate buffer memory!");
    }

    vkBindBufferMemory(m_device, buffer, bufferMemory, 0);
}

void CSJVulkanRenderer::copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size) {
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = m_command_pool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    vkAllocateCommandBuffers(m_device, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy copyRegion{};
    copyRegion.size = size;
    vkCmdCopyBuffer(commandBuffer, srcBuffer, dstBuffer, 1, &copyRegion);

    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo{};
    submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers    = &commandBuffer;

    vkQueueSubmit(m_graphics_queue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_graphics_queue);

    vkFreeCommandBuffers(m_device, m_command_pool, 1, &commandBuffer);
}

VkRenderPass CSJVulkanRenderer::getPostprocessRenderPass() const {
     CSJSpPostProcessRenderable postProcess = std::dynamic_pointer_cast<CSJPostProcessRenderable>(m_postProcessRenderable);
     return postProcess->getRenderPass();
}

void CSJVulkanRenderer::drawFrame(float timeStamp) {
    vkWaitForFences(m_device, 1, &m_in_flight_fences[m_current_frame], VK_TRUE, UINT64_MAX);

    uint32_t imageIndex;
    VkResult result = vkAcquireNextImageKHR(m_device,
                                            m_swapchain, 
                                            UINT64_MAX, 
                                            m_image_available_semas[m_current_frame], 
                                            VK_NULL_HANDLE, 
                                            &imageIndex);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        m_bNeedRecreateSwapChain = true;
        return ;
    }

    if (result == VK_SUBOPTIMAL_KHR) {
        m_bNeedRecreateSwapChain = true;
    }
    
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        std::cout << "Require next image failed!" << std::endl;
        return ;
    }

    // Only vkAcquireNextImageKHR successfully and have command committed, can reset the fences.
    vkResetFences(m_device, 1, &m_in_flight_fences[m_current_frame]);

    vkResetCommandBuffer(m_command_buffers[m_current_frame], 0);
    recordCommandBuffer(m_command_buffers[m_current_frame], imageIndex, timeStamp);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

    VkSemaphore waitSemaphores[] = {m_image_available_semas[m_current_frame]};
    VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &m_command_buffers[m_current_frame];

    VkSemaphore signalSemaphores[] = {m_render_finish_semas[m_current_frame]};
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = signalSemaphores;

    if (vkQueueSubmit(m_graphics_queue, 1, &submitInfo, m_in_flight_fences[m_current_frame]) != VK_SUCCESS) {
        throw std::runtime_error("failed to submit draw command buffer!");
    }

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;

    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;

    VkSwapchainKHR swapChains[] = {m_swapchain};
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapChains;

    presentInfo.pImageIndices = &imageIndex;

    vkQueuePresentKHR(m_present_queue, &presentInfo);

    m_current_frame = (m_current_frame + 1) % MAX_FRAMES_IN_FLIGHT;
}

VkSurfaceFormatKHR CSJVulkanRenderer::chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats) {
    for (const auto& availableFormat : availableFormats) {
        if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB &&
            availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return availableFormat;
        }
    }

    return availableFormats[0];
}

VkPresentModeKHR CSJVulkanRenderer::chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes) {
    for (const auto& availablePresentMode : availablePresentModes) {
        if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR) {
            return availablePresentMode;
        }
    }

    return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D CSJVulkanRenderer::chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities) {
    if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
        return capabilities.currentExtent;
    } else {
        VkExtent2D actualExtent = {
            static_cast<uint32_t>(m_windowWidth),
            static_cast<uint32_t>(m_windowHeight)
        };

        actualExtent.width = std::clamp(actualExtent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        actualExtent.height = std::clamp(actualExtent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

        return actualExtent;
    }
}

SwapChainSupportDetails CSJVulkanRenderer::querySwapChainSupport(VkPhysicalDevice device) {
    SwapChainSupportDetails details;

    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, m_surface, &details.capabilities);

    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, m_surface, &formatCount, nullptr);

    if (formatCount != 0) {
        details.formats.resize(formatCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(device, m_surface, &formatCount, details.formats.data());
    }

    uint32_t presentModeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, m_surface, &presentModeCount, nullptr);

    if (presentModeCount != 0) {
        details.presentModes.resize(presentModeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(device, m_surface, &presentModeCount, details.presentModes.data());
    }

    return details;
}

bool CSJVulkanRenderer::checkDeviceExtensionSupport(VkPhysicalDevice device) {
    uint32_t extensionCount;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);

    std::vector<VkExtensionProperties> availableExtensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, availableExtensions.data());

    std::set<std::string> requiredExtensions(m_device_extensions.begin(), m_device_extensions.end());

    for (const auto& extension : availableExtensions) {
        requiredExtensions.erase(extension.extensionName);
    }

    return requiredExtensions.empty();
}

uint32_t CSJVulkanRenderer::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(m_physical_device, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    throw std::runtime_error("failed to find suitable memory type!");
}

void CSJVulkanRenderer::initForRenderables() {
    m_postProcessRenderable = std::make_shared<CSJPostProcessRenderable>();
    m_postProcessRenderable->init((void *)this);

    CSJSpRenderable yuvRenderable = std::make_shared<CSJYUVRenderable>();
    yuvRenderable->init((void *)this);
    m_renderables.push_back(yuvRenderable);

    CSJSpRenderable imageRenderable = std::make_shared<CSJImageRenderable>();
    imageRenderable->init((void *)this);
    m_renderables.push_back(imageRenderable);

    // TODO: create the two renderables.
}

void CSJVulkanRenderer::createDescriptorPoolForRenderables()
{
    // ------------------------------------------------------------
    // 1. Define how many descriptors of each type we need
    // ------------------------------------------------------------
    // These counts cover ALL renderables that will exist:
    // - PNG renderable: 1 combined image sampler
    // - YUV renderable (compute): 3 storage images + 1 uniform buffer
    // - YUV renderable (graphics): 3 combined image samplers
    // - Future (post‑processing, 3D models, etc.): reserve 2 extra slots
    // ------------------------------------------------------------
    std::array<VkDescriptorPoolSize, 3> poolSizes{};

    // Combined image samplers (for graphics pipelines)
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[0].descriptorCount = 7;   // PNG(1) + YUV(3) + future(2)

    // Storage images (for compute pipelines)
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[1].descriptorCount = 3;   // YUV compute: Y, U, V

    // Uniform buffers (for compute and graphics)
    poolSizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[2].descriptorCount = 7;   // YUV compute(1) + future(1)

    // ------------------------------------------------------------
    // 2. Create the pool
    // ------------------------------------------------------------
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;

    // Flags: allow individual descriptor sets to be freed
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;

    // Maximum number of descriptor sets that can be allocated
    poolInfo.maxSets = 6;   // PNG(1) + YUV compute(1) + YUV graphics(1)

    // Point to the pool size array
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();

    // ------------------------------------------------------------
    // 3. Create the pool
    // ------------------------------------------------------------
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descripotrPoolForRenderables) != VK_SUCCESS) {
        throw std::runtime_error("failed to create descriptor pool!");
    }
}

void CSJVulkanRenderer::createHelperResources() {
    QueueFamilyIndices indices = findQueueFamilies(m_physical_device);

    // Create a dedicated command pool for toolkit operations
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = indices.m_graphics_family.value();  // Use graphics queue

    if (vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_helper_command_pool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create toolkit command pool!");
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_helper_command_pool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    if (vkAllocateCommandBuffers(m_device, &allocInfo, &m_helper_command_buffer) != VK_SUCCESS) {
        std::cerr << "[VulkanRenderer] Failed to allocate upload command buffer!" << std::endl;
        vkDestroyCommandPool(m_device, m_helper_command_pool, nullptr);
        m_helper_command_pool = VK_NULL_HANDLE;
    }
}

void CSJVulkanRenderer::destroyHelperResources() {
     if (m_helper_command_pool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(m_device, m_helper_command_pool, nullptr);
        m_helper_command_pool = VK_NULL_HANDLE;
        m_helper_command_pool = VK_NULL_HANDLE;  // Already freed with the pool
        std::cout << "[VulkanRenderer] Upload command pool destroyed." << std::endl;
    }
}

void CSJVulkanRenderer::createDescriptorPoolForUI() {
    if (m_descriptor_pool_for_ui != VK_NULL_HANDLE) {
        return ;
    }

    VkDescriptorPoolSize pool_sizes[] = {
        { VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 }
    };

    VkDescriptorPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    // must set FREE flag, or there will be error when ImGui remove textures.
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = 1000;
    pool_info.poolSizeCount = 3;
    pool_info.pPoolSizes = pool_sizes;

    if (vkCreateDescriptorPool(m_device, &pool_info, nullptr, &m_descriptor_pool_for_ui) != VK_SUCCESS) {
        throw std::runtime_error("failed to create ImGui descriptor pool!");
    }

}

} // namespace csjrhi
