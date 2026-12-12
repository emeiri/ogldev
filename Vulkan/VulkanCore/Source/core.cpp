/*
		Copyright 2024 Etay Meiri

	This program is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <vector>
#include <assert.h>

#include <gli/gli.hpp>

#include "3rdparty/stb_image.h"

#include "ogldev_ect_cubemap.h"
#include "ogldev_types.h"
#include "ogldev_util.h"
#include "ogldev_vulkan_core.h"
#include "ogldev_vulkan_util.h"
#include "ogldev_vulkan_wrapper.h"
#include "regress_hook.h"

namespace OgldevVK {

static VulkanCore* s_pRegressCore = NULL;

static bool RegressCapture(const char* pPath, int Width, int Height, void* pApiContext)
{
	u32 ImageIndex = *(u32*)pApiContext;

	return s_pRegressCore->CaptureSwapChainImage(ImageIndex, pPath);
}


static void RegressQuit()
{
	glfwSetWindowShouldClose(s_pRegressCore->GetWindow(), GLFW_TRUE);
}


static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(
	VkDebugUtilsMessageSeverityFlagBitsEXT Severity,
	VkDebugUtilsMessageTypeFlagsEXT Type,
	const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
	void* pUserData)
{
	printf("Debug callback: %s\n", pCallbackData->pMessage);
	printf("  Severity %s\n", GetDebugSeverityStr(Severity));
	printf("  Type %s\n", GetDebugType(Type));
	printf("  Objects ");

	for (u32 i = 0; i < pCallbackData->objectCount; i++) {
#ifdef _WIN32
		printf("%llux ", pCallbackData->pObjects[i].objectHandle);
#else
		printf("%lux ", pCallbackData->pObjects[i].objectHandle);
#endif
	}

	printf("\n");

	if (Severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
		Regress::ReportApiError(pCallbackData->pMessage);
	}

	return VK_FALSE;  // The calling function should not be aborted
}


void VulkanWindow::Destroy(VkDevice Device)
{
	m_queue.Destroy();

	for (int i = 0; i < m_swapChainImages.size(); i++) {
		m_swapChainImages[i].Destroy(Device);
	}

	for (int i = 0; i < m_depthImages.size(); i++) {
		m_depthImages[i].Destroy(Device);
	}

	vkDestroySwapchainKHR(Device, m_swapChain, NULL);
}


VulkanCore::VulkanCore()
{
}


VulkanCore::~VulkanCore()
{
	printf("-------------------------------\n");
    printf("Destroying VulkanCore\n");

	vkFreeCommandBuffers(m_device, m_cmdBufPool, 1, &m_copyCmdBuf);

	vkDestroyCommandPool(m_device, m_cmdBufPool, NULL);

    m_mainWindow.Destroy(m_device);

	PFN_vkDestroySurfaceKHR vkDestroySurface = VK_NULL_HANDLE;
	vkDestroySurface = (PFN_vkDestroySurfaceKHR)vkGetInstanceProcAddr(m_instance, "vkDestroySurfaceKHR");
	if (!vkDestroySurface) {
		OGLDEV_ERROR0("Cannot find address of vkDestroySurfaceKHR\n");
		exit(1);
	}

    for (VulkanWindow* pWindow : m_secondaryWindows) {
        pWindow->Destroy(m_device);
		vkDestroySurface(m_instance, pWindow->m_surface, NULL);
        delete pWindow;
    }

	vkDestroyDevice(m_device, NULL);

	vkDestroySurface(m_instance, m_mainWindow.m_surface, NULL);

	printf("GLFW window surface destroyed\n");

	PFN_vkDestroyDebugUtilsMessengerEXT vkDestroyDebugUtilsMessenger = VK_NULL_HANDLE;
	vkDestroyDebugUtilsMessenger = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(m_instance, "vkDestroyDebugUtilsMessengerEXT");
	if (!vkDestroyDebugUtilsMessenger) {
		OGLDEV_ERROR0("Cannot find address of vkDestroyDebugUtilsMessengerEXT\n");
		exit(1);
	}
	vkDestroyDebugUtilsMessenger(m_instance, m_debugMessenger, NULL);

	printf("Debug callback destroyed\n");

	vkDestroyInstance(m_instance, NULL);
	printf("Vulkan instance destroyed\n");
}


void VulkanCore::Init(const char* pAppName, GLFWwindow* pWindow, InitFlags Flags)
{
	m_mainWindow.m_pWindow = pWindow;
	
	m_depthEnabled = (Flags & OGLDEV_VK_INIT_DEPTH_ENABLED) != 0;
	bool WithCompute = (Flags & OGLDEV_VK_INIT_COMPUTE_ENABLED) != 0;
	
	if (pWindow) { // The first few tutorials pass NULL here so we skip this part
		GetFramebufferSize(m_mainWindow.m_windowWidth, m_mainWindow.m_windowHeight);
	}
	CreateInstance(pAppName);
	CreateDebugCallback();

	if (!pWindow) {
		printf("You are probably in one of the initial tutorials so we can end the Init function here.\n");
		return;
	}

	CreateSurface(m_mainWindow);
	m_physDevices.Init(m_instance, m_mainWindow.m_surface);

	VkQueueFlags QueueFlags = VK_QUEUE_GRAPHICS_BIT;
	if (WithCompute) {
		QueueFlags |= VK_QUEUE_COMPUTE_BIT;
	}
	m_queueFamily = m_physDevices.SelectDevice(QueueFlags, true);
	
	CreateDevice();
    QuerySurfaceProps(m_mainWindow);
    m_disableSwapChainSRGB = (Flags & OGLDEV_VK_INIT_DISABLE_SWAPCHAIN_SRGB) != 0;
	CreateSwapChain(m_mainWindow, m_disableSwapChainSRGB);
	CreateCommandBufferPool();
	m_mainWindow.m_queue.Init(m_device, m_mainWindow.m_swapChain, m_queueFamily, 0, true);
	CreateCommandBuffers(1, &m_copyCmdBuf);
	if (m_depthEnabled) {
		CreateDepthResources(m_mainWindow);
	}

	if (Regress::Active()) {
		const VkPhysicalDeviceProperties& Props = m_physDevices.Selected().m_devProps;
		char Version[64];
		snprintf(Version, sizeof(Version), "driver %u.%u.%u", VK_VERSION_MAJOR(Props.driverVersion),
				 VK_VERSION_MINOR(Props.driverVersion), VK_VERSION_PATCH(Props.driverVersion));
		s_pRegressCore = this;
		Regress::SetInfo("vk", Props.deviceName, Version);
		Regress::SetCapture(RegressCapture);
		Regress::SetQuit(RegressQuit);
	}
}


VulkanBaseImage& VulkanWindow::GetSwapChainImage(int Index)
{
	if (Index >= m_swapChainImages.size()) {
		OGLDEV_ERROR("Invalid image index %d\n", Index);
		exit(1);
	}

	return m_swapChainImages[Index];
}


const VkImageView& VulkanWindow::GetImageView(int Index) const
{
	if (Index >= m_swapChainImages.size()) {
		OGLDEV_ERROR("Invalid image view index %d\n", Index);
		exit(1);
	}

	return m_swapChainImages[Index].m_view;
}


const VkImageView& VulkanWindow::GetDepthView(int Index) const
{
	if (Index >= m_depthImages.size()) {
		OGLDEV_ERROR("Invalid depth view index %d\n", Index);
		exit(1);
	}

	return m_depthImages[Index].m_view;
}


void VulkanCore::UpdateInstanceVersion()
{
	u32 InstanceVersion = 0;

	VkResult res = vkEnumerateInstanceVersion(&InstanceVersion);
	CHECK_VK_RESULT(res, "vkEnumerateInstanceVersion");

	m_instanceVersion.Major = VK_API_VERSION_MAJOR(InstanceVersion);
	m_instanceVersion.Minor = VK_API_VERSION_MINOR(InstanceVersion);
	m_instanceVersion.Patch = VK_API_VERSION_PATCH(InstanceVersion);

	printf("Vulkan loader supports version %d.%d.%d\n", 
		   m_instanceVersion.Major, m_instanceVersion.Minor, m_instanceVersion.Patch);
}


void VulkanCore::CreateInstance(const char* pAppName)
{
	UpdateInstanceVersion();

	std::vector<const char*> Layers = {
		"VK_LAYER_KHRONOS_validation"
	};

	std::vector<const char*> Extensions = {
		VK_KHR_SURFACE_EXTENSION_NAME,
#if defined (_WIN32)
		"VK_KHR_win32_surface",
#endif
#if defined (__APPLE__)
		"VK_MVK_macos_surface",
#endif
#if defined (__linux__)
		"VK_KHR_xcb_surface",
#endif
		VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
	};

	VkDebugUtilsMessengerCreateInfoEXT MessengerCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
		.pNext = NULL,
		.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
							VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
							VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
							VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
		.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
						VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
						VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
		.pfnUserCallback = &DebugCallback,
		.pUserData = NULL
	};

	VkApplicationInfo AppInfo = {
		.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
		.pNext = NULL,
		.pApplicationName = pAppName,
		.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0),
		.pEngineName = "Ogldev Vulkan Tutorials",
		.engineVersion = VK_MAKE_API_VERSION(0, 1, 0, 0),
		.apiVersion = VK_MAKE_API_VERSION(0, m_instanceVersion.Major, 
										  m_instanceVersion.Minor, 0)
	};

	VkInstanceCreateInfo CreateInfo = {
		.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.pNext = &MessengerCreateInfo,
		.flags = 0,				// reserved for future use. Must be zero
		.pApplicationInfo = &AppInfo,
		.enabledLayerCount = (u32)(Layers.size()),
		.ppEnabledLayerNames = Layers.data(),
		.enabledExtensionCount = (u32)(Extensions.size()),
		.ppEnabledExtensionNames = Extensions.data()
	};

	VkResult res = vkCreateInstance(&CreateInfo, NULL, &m_instance);
	CHECK_VK_RESULT(res, "Create instance");
	printf("Vulkan instance created\n");
}


void VulkanCore::CreateDebugCallback()
{
	VkDebugUtilsMessengerCreateInfoEXT MessengerCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
		.pNext = NULL,
		.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
							VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
							VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
							VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
		.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
						VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
						VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
		.pfnUserCallback = &DebugCallback,
		.pUserData = NULL
	};

	PFN_vkCreateDebugUtilsMessengerEXT vkCreateDebugUtilsMessenger = VK_NULL_HANDLE;
	vkCreateDebugUtilsMessenger = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(m_instance, "vkCreateDebugUtilsMessengerEXT");
	if (!vkCreateDebugUtilsMessenger) {
		OGLDEV_ERROR0("Cannot find address of vkCreateDebugUtilsMessenger\n");
		exit(1);
	}

	VkResult res = vkCreateDebugUtilsMessenger(m_instance, &MessengerCreateInfo, NULL, &m_debugMessenger);
	CHECK_VK_RESULT(res, "debug utils messenger");

	printf("Debug utils messenger created\n");
}


void VulkanCore::CreateSurface(VulkanWindow& Window)
{
	VkResult res = glfwCreateWindowSurface(m_instance, Window.GetWindow(), NULL, &Window.m_surface);
	CHECK_VK_RESULT(res, "glfwCreateWindowSurface");

	printf("GLFW window surface created\n");
}


void VulkanCore::CreateDevice() 
{
	float qPriorities[] = { 1.0f };

	VkDeviceQueueCreateInfo qInfo = {
		.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
		.pNext = NULL,
		.flags = 0, // must be zero
		.queueFamilyIndex = m_queueFamily,
		.queueCount = 1,
		.pQueuePriorities = qPriorities
	};

	std::vector<const char*> DevExts = {
		VK_KHR_SWAPCHAIN_EXTENSION_NAME,
		VK_KHR_SHADER_DRAW_PARAMETERS_EXTENSION_NAME
	};

	bool DeviceSupportsDynamicRendering = m_physDevices.Selected().IsExtensionSupported(
																VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);

	bool Instance_is_1_3_or_more = (m_instanceVersion.Major == 1 && m_instanceVersion.Minor >= 3) || 
									(m_instanceVersion.Major > 1);

	VkPhysicalDeviceVulkan12Features Features12 { 
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES 
	};

	void* pNextChain = &Features12;

	// The structures of the pNext chain must live until vkCreateDevice below
	VkPhysicalDeviceVulkan13Features Features13{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES
	};

	VkPhysicalDeviceDynamicRenderingFeaturesKHR DynamicRenderingExtFeatures{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR
	};

	VkPhysicalDeviceSynchronization2FeaturesKHR Sync2ExtFeatures{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR
	};

	if (Instance_is_1_3_or_more && DeviceSupportsDynamicRendering) {
		printf("The Vulkan instance and device support dynamic rendering as a core feature\n");

		Features13.synchronization2 = VK_TRUE;
		Features13.dynamicRendering = VK_TRUE;
		Features13.pNext = NULL;

		Features12.runtimeDescriptorArray = VK_TRUE;
		Features12.descriptorIndexing = VK_TRUE;
		Features12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
		Features12.bufferDeviceAddress = VK_TRUE;
		Features12.descriptorBindingPartiallyBound = VK_TRUE;
		Features12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
		Features12.descriptorBindingVariableDescriptorCount = VK_TRUE;
		Features12.pNext = &Features13;
	} else if (m_instanceVersion.Minor == 2 && DeviceSupportsDynamicRendering) {
		DevExts.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
		DevExts.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);

		DynamicRenderingExtFeatures.dynamicRendering = VK_TRUE;
		DynamicRenderingExtFeatures.pNext = NULL;

		Sync2ExtFeatures.synchronization2 = VK_TRUE;
		Sync2ExtFeatures.pNext = &DynamicRenderingExtFeatures;

		Features12.runtimeDescriptorArray = VK_TRUE;
		Features12.descriptorIndexing = VK_TRUE;
		Features12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
		Features12.bufferDeviceAddress = VK_TRUE;
		Features12.descriptorBindingPartiallyBound = VK_TRUE;
		Features12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
		Features12.descriptorBindingVariableDescriptorCount = VK_TRUE;
		Features12.pNext = &Sync2ExtFeatures;
	} else {
		printf("The system doesn't support dynamic rendering\n");
		exit(1);
	}

	if (m_physDevices.Selected().m_features.geometryShader == VK_FALSE) {
		OGLDEV_ERROR0("The Geometry Shader is not supported!\n");
	}
	if (m_physDevices.Selected().m_features.tessellationShader == VK_FALSE) {
		OGLDEV_ERROR0("The Tessellation Shader is not supported!\n");
	}

	VkPhysicalDeviceFeatures DeviceFeatures{};
	DeviceFeatures.geometryShader = VK_TRUE;
	DeviceFeatures.tessellationShader = VK_TRUE;
	DeviceFeatures.multiDrawIndirect = VK_TRUE;
	DeviceFeatures.samplerAnisotropy = VK_TRUE;

	VkDeviceCreateInfo DeviceCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.pNext = pNextChain,
		.flags = 0,
		.queueCreateInfoCount = 1,
		.pQueueCreateInfos = &qInfo,
		.enabledLayerCount = 0,			// DEPRECATED
		.ppEnabledLayerNames = NULL,    // DEPRECATED
		.enabledExtensionCount = (u32)DevExts.size(),
		.ppEnabledExtensionNames = DevExts.data(),
		.pEnabledFeatures = &DeviceFeatures
	};

	VkResult res = vkCreateDevice(m_physDevices.Selected().m_physDevice, &DeviceCreateInfo, NULL, &m_device);
	CHECK_VK_RESULT(res, "Create device\n");

	printf("\nDevice created\n");
}


static VkPresentModeKHR ChoosePresentMode(const std::vector<VkPresentModeKHR>& PresentModes)
{
	for (int i = 0; i < PresentModes.size(); i++) {
		if (PresentModes[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
			return PresentModes[i];
		}
	}

	// Fallback to FIFO which is always supported
	return VK_PRESENT_MODE_FIFO_KHR;
}


static u32 ChooseNumImages(const VkSurfaceCapabilitiesKHR& Capabilities)
{
	u32 RequestedNumImages = Capabilities.minImageCount + 1;

	int FinalNumImages = 0;

	if ((Capabilities.maxImageCount > 0) && (RequestedNumImages > Capabilities.maxImageCount)) {
		FinalNumImages = Capabilities.maxImageCount;
	}
	else {
		FinalNumImages = RequestedNumImages;
	}

	return FinalNumImages;
}


static VkSurfaceFormatKHR ChooseSurfaceFormatAndColorSpace(const std::vector<VkSurfaceFormatKHR>& SurfaceFormats)
{
	for (int i = 0; i < SurfaceFormats.size(); i++) {
		if ((SurfaceFormats[i].format == VK_FORMAT_B8G8R8A8_SRGB) &&
			(SurfaceFormats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)) {
			return SurfaceFormats[i];
		}
	}

	return SurfaceFormats[0];
}


void VulkanCore::CreateSwapChain(VulkanWindow& Window, bool DisableSRGB)
{
	const VkSurfaceCapabilitiesKHR& SurfaceCaps = Window.m_surfaceCaps;

	u32 NumImages = ChooseNumImages(SurfaceCaps);

	const std::vector<VkPresentModeKHR>& PresentModes = Window.m_presentModes;
	VkPresentModeKHR PresentMode = ChoosePresentMode(PresentModes);
    VkImageUsageFlags ImageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
					  			   VK_IMAGE_USAGE_TRANSFER_SRC_BIT | 
								   VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    // Temporary workaround to allow a compute shader to render directly into the swapchain image. 
	// This is not a good idea in general, but it works for this tutorial.
    if (DisableSRGB) {
        Window.m_surfaceFormat.format = VK_FORMAT_B8G8R8A8_UNORM;
        Window.m_surfaceFormat.colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        ImageUsage |= VK_IMAGE_USAGE_STORAGE_BIT; // for the compute shader to write directly into the swapchain image
    } else {
        Window.m_surfaceFormat = ChooseSurfaceFormatAndColorSpace(Window.m_surfaceFormats);
    }

	VkSwapchainCreateInfoKHR SwapChainCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
		.pNext = NULL,
		.flags = 0,
		.surface = Window.m_surface,
		.minImageCount = NumImages,
		.imageFormat = Window.m_surfaceFormat.format,
		.imageColorSpace = Window.m_surfaceFormat.colorSpace,
		.imageExtent = SurfaceCaps.currentExtent,
		.imageArrayLayers = 1,
		.imageUsage = ImageUsage,
		.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
		.queueFamilyIndexCount = 1,
		.pQueueFamilyIndices = &m_queueFamily,
		.preTransform = SurfaceCaps.currentTransform,
		.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
		.presentMode = PresentMode,
		.clipped = VK_TRUE
	};

	VkResult res = vkCreateSwapchainKHR(m_device, &SwapChainCreateInfo, NULL, &Window.m_swapChain);
	CHECK_VK_RESULT(res, "vkCreateSwapchainKHR\n");

	printf("Swap chain created\n");

	uint NumSwapChainImages = 0;
	res = vkGetSwapchainImagesKHR(m_device, Window.m_swapChain, &NumSwapChainImages, NULL);
	CHECK_VK_RESULT(res, "vkGetSwapchainImagesKHR\n");
	assert(NumImages <= NumSwapChainImages);
	
	printf("Requested %d images, created %d images\n", NumImages, NumSwapChainImages);

	Window.m_swapChainImages.resize(NumSwapChainImages);

    std::vector<VkImage> Images(NumSwapChainImages);
	res = vkGetSwapchainImagesKHR(m_device, Window.m_swapChain, &NumSwapChainImages, Images.data());
	CHECK_VK_RESULT(res, "vkGetSwapchainImagesKHR\n");

	u32 MipLevels = 1;

	for (u32 i = 0; i < NumSwapChainImages; i++) {
        Window.m_swapChainImages[i].m_image = Images[i];
		Window.m_swapChainImages[i].m_view = CreateImageView(m_device, Images[i], Window.GetSwapChainFormat(), 
													  VK_IMAGE_ASPECT_COLOR_BIT, false, MipLevels);
        Window.m_swapChainImages[i].InitVulkanBaseImage(VK_IMAGE_LAYOUT_UNDEFINED, Window.GetSwapChainFormat(), true);
	}
}


void VulkanCore::CreateCommandBufferPool()
{
	VkCommandPoolCreateInfo cmdPoolCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.pNext = NULL,
		.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
		.queueFamilyIndex = m_queueFamily
	};

	VkResult res = vkCreateCommandPool(m_device, &cmdPoolCreateInfo, NULL, &m_cmdBufPool);
	CHECK_VK_RESULT(res, "vkCreateCommandPool\n");

	printf("Command buffer pool created\n");
}


void VulkanCore::CreateCommandBuffers(u32 count, VkCommandBuffer* cmdBufs)
{
	VkCommandBufferAllocateInfo cmdBufAllocInfo = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.pNext = NULL,
		.commandPool = m_cmdBufPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = count
	};

	VkResult res = vkAllocateCommandBuffers(m_device, &cmdBufAllocInfo, cmdBufs);
	CHECK_VK_RESULT(res, "vkAllocateCommandBuffers\n");

	printf("%d command buffers created\n", count);
}


void VulkanCore::FreeCommandBuffer(VkCommandBuffer cmdBuf)
{
    m_mainWindow.GetQueue()->WaitIdle();
    vkFreeCommandBuffers(m_device, m_cmdBufPool, 1, &cmdBuf);
}

void VulkanCore::FreeCommandBuffers(u32 Count, const VkCommandBuffer* pCmdBufs)
{
	m_mainWindow.GetQueue()->WaitIdle();
	vkFreeCommandBuffers(m_device, m_cmdBufPool, Count, pCmdBufs);
}


void VulkanCore::FreeCommandBuffers(std::vector<VkCommandBuffer>& CmdBufs)
{
    m_mainWindow.GetQueue()->WaitIdle();
    vkFreeCommandBuffers(m_device, m_cmdBufPool, (u32)CmdBufs.size(), CmdBufs.data());
}


VkRenderPass VulkanCore::CreateSimpleRenderPass()
{
	VkAttachmentDescription ColorAttachment = {
		.flags = 0,
		.format = m_mainWindow.GetSwapChainFormat(),
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
		.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
		.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
	};

	VkAttachmentReference ColorAttachRef = {
		.attachment = 0,
		.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
	};

	VkFormat DepthFormat = m_physDevices.Selected().m_depthFormat;

	VkAttachmentDescription DepthAttachment = {
		.flags = 0,
		.format = DepthFormat,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
		.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
		.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
	};

	VkAttachmentReference DepthAttachmentRef = {
		.attachment = 1,
		.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
	};

	VkSubpassDescription SubpassDesc = {
		.flags = 0,
		.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
		.inputAttachmentCount = 0,
		.pInputAttachments = NULL,
		.colorAttachmentCount = 1,
		.pColorAttachments = &ColorAttachRef,
		.pResolveAttachments = NULL,
		.pDepthStencilAttachment = m_depthEnabled ? &DepthAttachmentRef : NULL,
		.preserveAttachmentCount = 0,
		.pPreserveAttachments = NULL
	};

	std::vector< VkAttachmentDescription> Attachments;
	Attachments.push_back(ColorAttachment);

	if (m_depthEnabled) {
		Attachments.push_back(DepthAttachment);
	}

	VkRenderPassCreateInfo RenderPassCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
		.pNext = NULL,
		.flags = 0,
		.attachmentCount = (u32)Attachments.size(),
		.pAttachments = Attachments.data(),
		.subpassCount = 1,
		.pSubpasses = &SubpassDesc,
		.dependencyCount = 0,
		.pDependencies = NULL
	};

	VkRenderPass RenderPass;

	VkResult res = vkCreateRenderPass(m_device, &RenderPassCreateInfo, NULL, &RenderPass);
	CHECK_VK_RESULT(res, "vkCreateRenderPass\n");

	printf("Created a simple render pass\n");

	return RenderPass;
}


std::vector<VkFramebuffer> VulkanCore::CreateFramebuffers(VkRenderPass RenderPass) const
{
	std::vector<VkFramebuffer> FrameBuffers;
	FrameBuffers.resize(m_mainWindow.GetNumImages());

	for (int i = 0; i < m_mainWindow.GetNumImages(); i++) {
		std::vector<VkImageView> Attachments;
		Attachments.push_back(m_mainWindow.GetImageView(i));
		if (m_depthEnabled) {
			Attachments.push_back(m_mainWindow.GetDepthView(i));
		}

		VkFramebufferCreateInfo fbCreateInfo = {
			.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
			.renderPass = RenderPass,
			.attachmentCount = (u32)Attachments.size(),
			.pAttachments = Attachments.data(),
			.width = (u32)m_mainWindow.m_windowWidth,
			.height = (u32)m_mainWindow.m_windowHeight,
			.layers = 1
		};

		VkResult res = vkCreateFramebuffer(m_device, &fbCreateInfo, NULL, &FrameBuffers[i]);
		CHECK_VK_RESULT(res, "vkCreateFramebuffer\n");
	}

	printf("Framebuffers created\n");

	return FrameBuffers;
}


void VulkanCore::DestroyFramebuffers(std::vector<VkFramebuffer>& Framebuffers)
{
	for (int i = 0; i < Framebuffers.size(); i++) {
		vkDestroyFramebuffer(m_device, Framebuffers[i], NULL);
	}
}


BufferAndMemory VulkanCore::CreateSSBO(const void* pData, size_t Size)
{
    VkBufferUsageFlags RequestedUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
										VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT_KHR;

	return CreateBufferInternal(RequestedUsage, pData, Size, false);
}


BufferAndMemory VulkanCore::CreateSSBO(size_t Size)
{
	VkBufferUsageFlags RequestedUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
		VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT_KHR;

	return CreateBufferInternal(RequestedUsage, NULL, Size, true);
}


BufferAndMemory VulkanCore::CreateIndirectBuffer(const void* pData, size_t Size)
{
	return CreateBufferInternal(VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, pData, Size, false);
}


BufferAndMemory VulkanCore::CreateBufferInternal(VkBufferUsageFlags RequestedUsage, const void* pData, size_t Size, 
												 bool EnableMapping)
{
	// Step 1: create the staging buffer
	VkBufferUsageFlags Usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	VkMemoryPropertyFlags MemProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
									 VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	BufferAndMemory StagingVB;

	if (pData) {
		StagingVB = CreateBuffer(Size, Usage, MemProps);

		// Step 2: map the memory of the stage buffer
		void* pMem = NULL;
		VkDeviceSize Offset = 0;
		VkMemoryMapFlags Flags = 0;
		VkResult res = vkMapMemory(m_device, StagingVB.m_mem, Offset,
			                       StagingVB.m_allocationSize, Flags, &pMem);
		CHECK_VK_RESULT(res, "vkMapMemory\n");

		// Step 3: copy the data to the staging buffer
		memcpy(pMem, pData, Size);

		// Step 4: unmap/release the mapped memory
		vkUnmapMemory(m_device, StagingVB.m_mem);
	}

	// Step 5: create the final buffer
	Usage = RequestedUsage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	MemProps = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    if (EnableMapping) {
        MemProps |= VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    }

	BufferAndMemory VB = CreateBuffer(Size, Usage, MemProps);

	if (pData) {
		// Step 6: copy the staging buffer to the final buffer
		CopyBufferToBuffer(VB.m_buffer, StagingVB.m_buffer, Size);

		// Step 7: release the resources of the staging buffer
		StagingVB.Destroy(m_device);
	}

	return VB;
}


BufferAndMemory VulkanCore::CreateVertexBuffer(const void* pVertices, size_t Size)
{
	// The vertex buffers are actually SSBOs since we pull the vertices from them
	return CreateSSBO(pVertices, Size);
}


BufferAndMemory VulkanCore::CreateUniformBuffer(size_t Size)
{
	BufferAndMemory Buffer;

	VkBufferUsageFlags Usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
	VkMemoryPropertyFlags MemProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | 
									 VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	
	Buffer = CreateBuffer(Size, Usage, MemProps);

	return Buffer;
}


// vkAllocateMemory, and when the video memory is full (e.g. the 4K textures of the
// larger scenes on a 2GB GPU) a second try in system memory that the GPU can use:
// slower, but the program runs
static VkResult AllocateMemory(VkDevice Device, const VkPhysicalDeviceMemoryProperties& MemProps,
							   VkMemoryAllocateInfo& AllocInfo, u32 MemTypeBits, VkDeviceMemory* pMem)
{
	VkResult res = vkAllocateMemory(Device, &AllocInfo, NULL, pMem);

	if (res != VK_ERROR_OUT_OF_DEVICE_MEMORY) {
		return res;
	}

	VkMemoryPropertyFlags WantedFlags = MemProps.memoryTypes[AllocInfo.memoryTypeIndex].propertyFlags & ~VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

	for (u32 i = 0; (i < MemProps.memoryTypeCount) && (res != VK_SUCCESS); i++) {
		const VkMemoryType& MemType = MemProps.memoryTypes[i];
		bool InVideoMemory = MemProps.memoryHeaps[MemType.heapIndex].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;

		// Keep the other properties that were asked for (e.g. host visible)
		if ((MemTypeBits & (1 << i)) && !InVideoMemory && ((MemType.propertyFlags & WantedFlags) == WantedFlags)) {
			AllocInfo.memoryTypeIndex = i;
			res = vkAllocateMemory(Device, &AllocInfo, NULL, pMem);
		}
	}

	static bool Warned = false;

	if ((res == VK_SUCCESS) && !Warned) {
		printf("Warning: out of video memory, new allocations are placed in system memory\n");
		Warned = true;
	}

	return res;
}


BufferAndMemory VulkanCore::CreateBuffer(VkDeviceSize Size, VkBufferUsageFlags Usage, 
	                                     VkMemoryPropertyFlags Properties)
{
	VkBufferCreateInfo vbCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = Size,
		.usage = Usage,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE
	};

	BufferAndMemory Buf;

	// Step 1: create a buffer
	VkResult res = vkCreateBuffer(m_device, &vbCreateInfo, NULL, &Buf.m_buffer);
	CHECK_VK_RESULT(res, "vkCreateBuffer\n");
	//printf("Buffer created\n");

	// Step 2: get the buffer memory requirements
	VkMemoryRequirements MemReqs = { 0 };
	vkGetBufferMemoryRequirements(m_device, Buf.m_buffer, &MemReqs);
	//printf("Buffer requires %d bytes\n", (int)MemReqs.size);

	Buf.m_allocationSize = MemReqs.size;

	// Step 3: get the memory type index
	u32 MemoryTypeIndex = GetMemoryTypeIndex(MemReqs.memoryTypeBits, Properties);
	//printf("Memory type index %d\n", MemoryTypeIndex);

	// Step 4: allocate memory
	VkMemoryAllocateFlagsInfo FlagsInfo = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,
		.pNext = NULL,
		.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT,
		.deviceMask = 0
	};

	VkMemoryAllocateInfo MemAllocInfo = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		.pNext = NULL,
		.allocationSize = MemReqs.size,
		.memoryTypeIndex = MemoryTypeIndex
	};

	if (Usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
		MemAllocInfo.pNext = &FlagsInfo;
	}

	res = AllocateMemory(m_device, m_physDevices.Selected().m_memProps, MemAllocInfo, MemReqs.memoryTypeBits, &Buf.m_mem);
	CHECK_VK_RESULT(res, "vkAllocateMemory error %d\n");

	// Step 5: bind memory
	res = vkBindBufferMemory(m_device, Buf.m_buffer, Buf.m_mem, 0);
	CHECK_VK_RESULT(res, "vkBindBufferMemory error %d\n");

	if (Usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
		const VkBufferDeviceAddressInfo ai = {
			.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
			.buffer = Buf.m_buffer,
		};

		Buf.m_devAddr = vkGetBufferDeviceAddress(m_device, &ai);
		assert(Buf.m_devAddr);
	}

	return Buf;
}


void VulkanCore::CreateTexture(const char* pFilename, VulkanTexture& Tex, VkFormat Format)
{
	int ImageWidth = 0;
	int ImageHeight = 0;
	int ImageChannels = 0;

	stbi_set_flip_vertically_on_load(1);

	// Step #1: load the image pixels
	stbi_uc* pPixels = stbi_load(pFilename, &ImageWidth, &ImageHeight, &ImageChannels, STBI_rgb_alpha);

	if (!pPixels) {
#ifndef _WIN64
		char cwd[PATH_MAX];
		if (getcwd(cwd, sizeof(cwd)) != NULL) {
			printf("Current working dir: %s\n", cwd);
		} else {
			printf("getcwd() error\n");
		}
#endif
		printf("Error loading texture from '%s'\n", pFilename);
		exit(1);
	}

	// Step #2: create the image object and populate it with pixels
	CreateTextureFromData(pPixels, ImageWidth, ImageHeight, Format, false, Tex);

	// Step #3: release the image pixels. We don't need them after this point
	stbi_image_free(pPixels);

	//printf("Texture from '%s' created\n", pFilename);
}


void VulkanCore::CreateTexture(VulkanTexture& Tex, int Width, int Height, VkImageUsageFlags Usage, 
							   VkFormat Format, bool EnableAnisotropy)
{
	VkMemoryPropertyFlagBits PropertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	bool IsCubemap = false;
	u32 MipLevels = 1;

	// Step #1: create the image view
	CreateImage(Tex, Width, Height, Format, Usage, PropertyFlags, IsCubemap, MipLevels);

	// Step #2: create the image view
	VkImageAspectFlags AspectFlags;
	
    if ((Usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
        AspectFlags = VK_IMAGE_ASPECT_DEPTH_BIT;
    } else {
        AspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    }

	Tex.m_view = CreateImageView(m_device, Tex.m_image, Format, AspectFlags, IsCubemap, MipLevels);

	VkFilter MinFilter = VK_FILTER_LINEAR;
	VkFilter MaxFilter = VK_FILTER_LINEAR;
	VkSamplerAddressMode AddressMode = VK_SAMPLER_ADDRESS_MODE_REPEAT;

	// Step #3: create the texture sampler (only for color)
	if ((Usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
		float MaxAnisotropy = EnableAnisotropy ? m_physDevices.Selected().m_devProps.limits.maxSamplerAnisotropy : -1.0f;
		Tex.m_sampler = CreateTextureSampler(m_device, MinFilter, MaxFilter, AddressMode, MaxAnisotropy);
		Tex.InitVulkanBaseImage(VK_IMAGE_LAYOUT_UNDEFINED, Format);
	} else {
		VkImageLayout OldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		VkImageLayout NewLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		TransitionImageLayout(Tex.m_image, Format, OldLayout, NewLayout, 1, MipLevels);
        Tex.InitVulkanBaseImage(NewLayout, Format);
	}
}


void VulkanCore::Create2DTextureFromData(const void* pPixels, int ImageWidth, int ImageHeight, VkFormat Format, VulkanTexture& Tex)
{
	CreateTextureFromData(pPixels, ImageWidth, ImageHeight, Format, false, Tex);
}


void VulkanCore::CreateTextureFromData(const void* pPixels, int ImageWidth, int ImageHeight, 
									   VkFormat Format, bool IsCubemap, VulkanTexture& Tex)
{
	// Step #1: create the image object and populate it with pixels
	u32 MipLevels = CreateImageFromData(Tex, pPixels, ImageWidth, ImageHeight, Format, IsCubemap);

	// Step #2: create the image view
	VkImageAspectFlags AspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
	Tex.m_view = CreateImageView(m_device, Tex.m_image, Format, AspectFlags, IsCubemap, MipLevels);

	VkFilter MinFilter = VK_FILTER_LINEAR;
	VkFilter MaxFilter = VK_FILTER_LINEAR;
	VkSamplerAddressMode AddressMode = VK_SAMPLER_ADDRESS_MODE_REPEAT;

	// Step #3: create the texture sampler
    float MaxAnisotropy = m_physDevices.Selected().m_devProps.limits.maxSamplerAnisotropy;
	Tex.m_sampler = CreateTextureSampler(m_device, MinFilter, MaxFilter, AddressMode, MaxAnisotropy);

	//printf("Texture from data created\n");
}


void VulkanCore::CreateCubemapTexture(const char* pFilename, VulkanTexture& Tex)
{
	int Width, Height;

	// The Skybox (GraphicsPipelineV2, non-flipped viewport) expects the equirect image flipped
	stbi_set_flip_vertically_on_load(1);

	const unsigned char* pImg = stbi_load(pFilename, &Width, &Height, NULL, STBI_rgb_alpha);

	if (!pImg) {
		printf("Error loading '%s'\n", pFilename);
		exit(1);
	}

	Bitmap Source(Width, Height, 4, eBitmapFormat_UnsignedByte, (void*)pImg);
	std::vector<Bitmap> Cubemap;
	int FaceSize = ConvertEquirectangularImageToCubemap(Source, Cubemap);
	
	stbi_image_free((void*)pImg);

	// Hack...
	int NumFaces = 6;
	VkFormat Format = VK_FORMAT_R8G8B8A8_SRGB;
	int BytesPerPixel = GetBytesPerTexFormat(Format);
	size_t SingleFaceNumBytes = FaceSize * FaceSize * BytesPerPixel;
	size_t TotalBytes = NumFaces * SingleFaceNumBytes;
	char* p = (char*)malloc(TotalBytes);

	for (int i = 0; i < NumFaces; i++) {
		memcpy(p + i * SingleFaceNumBytes, Cubemap[i].data_.data(), SingleFaceNumBytes);
	}
	
	CreateTextureFromData(p, FaceSize, FaceSize, Format, true, Tex);

	free(p);

	printf("Texture from '%s' created\n", pFilename);
}


void VulkanCore::CreateTextureFromKTX(const char* pFilename, VulkanTexture& Tex)
{
	const char* pExt = strrchr(pFilename, '.');

	bool IsKTX = pExt && !strcmp(pExt, ".ktx");

	if (!IsKTX) {
		printf("'%s' is not a KTX file\n", pFilename);
		assert(0);
        exit(1);
	}

	gli::texture t = gli::load(pFilename);
	if (t.empty()) {
		printf("Empty texture '%s'\n", pFilename);
		assert(0);
        exit(1);
	}

    VkFormat Format = VK_FORMAT_UNDEFINED;

	switch (t.format()) {
	case gli::FORMAT_RGBA32_SFLOAT_PACK32:
		Format = VK_FORMAT_R32G32B32A32_SFLOAT;
		break;

	case gli::FORMAT_RGBA16_SFLOAT_PACK16:
		Format = VK_FORMAT_R16G16B16A16_SFLOAT;
		break;

	case gli::FORMAT_RG16_SFLOAT_PACK16:
		Format = VK_FORMAT_R16G16_SFLOAT;
		break;

	default:
		printf("Unsupported KTX format %d\n", t.format());
		assert(0);
	}

	bool IsCubemap = t.faces() == 6;

    u32 MipLevels = (u32)t.levels();

    gli::image::extent_type Extent = t.extent(0);

    CreateImage(Tex, Extent.x, Extent.y, Format,
				VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
				VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, IsCubemap, MipLevels);

    std::vector<VkBufferImageCopy> Regions;

	for (u32 Face = 0; Face < t.faces(); Face++) {
		for (u32 Level = 0; Level < t.levels(); Level++) {
			gli::extent3d Ext = t.extent(Level);
			VkBufferImageCopy r = {
				.bufferOffset = (VkDeviceSize)((const char*)t.data(0, Face, Level) - (const char*)t.data()),
				.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, Level, Face, 1 },
				.imageExtent = { (u32)Ext.x, (u32)Ext.y, 1 },
			};
			Regions.push_back(r);
		}
	}

	UpdateTextureImageAllLevels(Tex, Format, (int)t.faces(), (u32)t.levels(), t.data(), t.size(), Regions);

	Tex.m_view = CreateImageView(m_device, Tex.m_image, Format, VK_IMAGE_ASPECT_COLOR_BIT, IsCubemap, MipLevels);

	VkFilter MinFilter = VK_FILTER_LINEAR;
	VkFilter MaxFilter = VK_FILTER_LINEAR;
    VkSamplerAddressMode AddressMode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	float MaxAnisotropy = m_physDevices.Selected().m_devProps.limits.maxSamplerAnisotropy;

	Tex.m_sampler = CreateTextureSampler(m_device, MinFilter, MaxFilter, AddressMode, MaxAnisotropy);

	VkFormatProperties Props = m_physDevices.Selected().GetFormatProperties(Format);
	if (!(Props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) {
		printf("Warning: '%s' format %d doesn't support linear filtering\n", pFilename, Format);
	}

	printf("KTX '%s' loaded: %dx%d, %d levels, %d faces, format %d\n",
		   pFilename, Extent.x, Extent.y, (int)t.levels(), (int)t.faces(), Format);
}


void VulkanTexture::Destroy(VkDevice Device)
{
	// The handles are reset so that a second Destroy (e.g. an explicit call
	// followed by the destructor of the owner) does nothing
	if (m_sampler) {
		vkDestroySampler(Device, m_sampler, NULL);
		m_sampler = VK_NULL_HANDLE;
	}

	if (m_mem) {
		vkFreeMemory(Device, m_mem, NULL);
		m_mem = VK_NULL_HANDLE;
	}
	
    VulkanBaseImage::Destroy(Device);
}


u32 VulkanCore::CreateImageFromData(VulkanTexture& Tex, const void* pPixels, 
									u32 ImageWidth, u32 ImageHeight, VkFormat TexFormat, bool IsCubemap)
{
	VkImageUsageFlagBits Usage = (VkImageUsageFlagBits)(VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
														VK_IMAGE_USAGE_TRANSFER_DST_BIT | 
														VK_IMAGE_USAGE_SAMPLED_BIT);
	VkMemoryPropertyFlagBits PropertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    u32 MipLevels = CalcNumMipLevels(TexFormat, ImageWidth, ImageHeight);
    
	CreateImage(Tex, ImageWidth, ImageHeight, TexFormat, Usage, PropertyFlags, IsCubemap, MipLevels);

	int LayerCount = IsCubemap ? 6 : 1;
	UpdateTextureImage(Tex, ImageWidth, ImageHeight, TexFormat, LayerCount, pPixels, IsCubemap, MipLevels);

    return MipLevels;
}


u32 VulkanCore::CalcNumMipLevels(VkFormat TexFormat, u32 ImageWidth, u32 ImageHeight) const
{
    VkFormatProperties FormatProps = m_physDevices.Selected().GetFormatProperties(TexFormat);

    u32 MipLevels = 1;
    
	if (FormatProps.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) {
		MipLevels = (u32)(std::floor(std::log2(std::max(ImageWidth, ImageHeight))) + 1);
	} else {
        printf("Warning: The format %d doesn't support linear filtering, so no mipmaps will be generated\n", TexFormat);
	}

    return MipLevels;
}


void VulkanCore::CreateImage(VulkanTexture& Tex, u32 ImageWidth, u32 ImageHeight, VkFormat TexFormat,
	                        VkImageUsageFlags UsageFlags, VkMemoryPropertyFlagBits PropertyFlags, 
							bool IsCubemap, u32 MipLevels)
{
	VkImageCreateInfo ImageInfo = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		.pNext = NULL,
		.flags = IsCubemap ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : (VkImageCreateFlags)0,
		.imageType = VK_IMAGE_TYPE_2D,
		.format = TexFormat,
		.extent = VkExtent3D {.width = ImageWidth, .height = ImageHeight, .depth = 1 },
		.mipLevels = MipLevels,
		.arrayLayers = IsCubemap ? 6u : 1u,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.tiling = VK_IMAGE_TILING_OPTIMAL,
		.usage = UsageFlags,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
		.queueFamilyIndexCount = 0,
		.pQueueFamilyIndices = NULL,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
	};

	// Step #1: create the image object
	VkResult res = vkCreateImage(m_device, &ImageInfo, NULL, &Tex.m_image);
	CHECK_VK_RESULT(res, "vkCreateImage error");

	// Step 2: get the buffer memory requirements
	VkMemoryRequirements MemReqs = { 0 };
	vkGetImageMemoryRequirements(m_device, Tex.m_image, &MemReqs);
	//printf("Image requires %d bytes\n", (int)MemReqs.size);

	// Step 3: get the memory type index
	u32 MemoryTypeIndex = GetMemoryTypeIndex(MemReqs.memoryTypeBits, PropertyFlags);
	//printf("Memory type index %d\n", MemoryTypeIndex);

	// Step 4: allocate memory
	VkMemoryAllocateInfo MemAllocInfo = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		.pNext = NULL,
		.allocationSize = MemReqs.size,
		.memoryTypeIndex = MemoryTypeIndex
	};

	res = AllocateMemory(m_device, m_physDevices.Selected().m_memProps, MemAllocInfo, MemReqs.memoryTypeBits, &Tex.m_mem);
	CHECK_VK_RESULT(res, "vkAllocateMemory error");

	// Step 5: bind memory
	res = vkBindImageMemory(m_device, Tex.m_image, Tex.m_mem, 0);
	CHECK_VK_RESULT(res, "vkBindBufferMemory error %d\n");
}


void VulkanCore::UpdateTextureImage(VulkanTexture& Tex, u32 ImageWidth, u32 ImageHeight, VkFormat TexFormat,
	int LayerCount, const void* pPixels, bool IsCubemap, u32 MipLevels)
{
	int BytesPerPixel = GetBytesPerTexFormat(TexFormat);

	// pPixels only contains Level 0 data, so the size matches the base level dimensions.
	VkDeviceSize LayerSize = ImageWidth * ImageHeight * BytesPerPixel;
	VkDeviceSize ImageSize = LayerCount * LayerSize;

	VkBufferUsageFlags Usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	VkMemoryPropertyFlags Properties = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

	BufferAndMemory StagingTex = CreateBuffer(ImageSize, Usage, Properties);

	StagingTex.Update(m_device, pPixels, ImageSize);

	// 1. Transition the ENTIRE image (all layers, all mip levels) to TRANSFER_DST_OPTIMAL.
	// This prepares Mip 0 to receive the copy and higher mips to be written to during vkCmdBlitImage.
	TransitionImageLayout(Tex.m_image, TexFormat, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
						  LayerCount, MipLevels);

	// 2. Copy the staging buffer into Mip Level 0 ONLY.
	// Inside CopyBufferToImage, ensure the VkBufferImageCopy subresource has mipLevel = 0.
	CopyBufferToImage(Tex.m_image, StagingTex.m_buffer, ImageWidth, ImageHeight, LayerSize, LayerCount);

	// 3. Generate mips. This will sequentially move mips to TRANSFER_SRC_OPTIMAL and finally to SHADER_READ_ONLY_OPTIMAL.
	if (MipLevels > 1) {
		GenerateMipmaps(Tex.m_image, ImageWidth, ImageHeight, TexFormat, LayerCount, MipLevels);
	} else {
    	TransitionImageLayout(Tex.m_image, TexFormat, 
		                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 
							  LayerCount, MipLevels);
    }	

	StagingTex.Destroy(m_device);
}


// All levels/faces come from the caller; no mip generation.
void VulkanCore::UpdateTextureImageAllLevels(VulkanTexture& Tex, VkFormat TexFormat,
											 int LayerCount, u32 MipLevels,
											 const void* pData, VkDeviceSize DataSize,
											 const std::vector<VkBufferImageCopy>& Regions)
{
	BufferAndMemory StagingTex = CreateBuffer(DataSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
								 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

	StagingTex.Update(m_device, pData, DataSize);

	TransitionImageLayout(Tex.m_image, TexFormat, VK_IMAGE_LAYOUT_UNDEFINED,
		                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, LayerCount, MipLevels);

	BeginCommandBuffer(m_copyCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	vkCmdCopyBufferToImage(m_copyCmdBuf, StagingTex.m_buffer, Tex.m_image,
		                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (u32)Regions.size(), Regions.data());
	SubmitCopyCommand();

	TransitionImageLayout(Tex.m_image, TexFormat, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, LayerCount, MipLevels);

	StagingTex.Destroy(m_device);
}



void VulkanCore::TransitionImageLayout(VkImage& Image, VkFormat Format, 
									   VkImageLayout OldLayout, VkImageLayout NewLayout, int LayerCount, u32 MipLevels)
{
	BeginCommandBuffer(m_copyCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	ImageMemBarrier(m_copyCmdBuf, Image, Format, OldLayout, NewLayout, LayerCount, MipLevels, 0);

	SubmitCopyCommand();
}


void VulkanCore::CopyBufferToBuffer(VkBuffer Dst, VkBuffer Src, VkDeviceSize Size)
{
	BeginCommandBuffer(m_copyCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	VkBufferCopy BufferCopy = {
		.srcOffset = 0,
		.dstOffset = 0,
		.size = Size
	};

	vkCmdCopyBuffer(m_copyCmdBuf, Src, Dst, 1, &BufferCopy);

	SubmitCopyCommand();
}


void VulkanCore::CopyBufferToImage(VkImage Dst, VkBuffer Src, 
                                   u32 ImageWidth, u32 ImageHeight, 
								   VkDeviceSize LayerSize, int LayerCount)
{
	BeginCommandBuffer(m_copyCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	std::vector<VkBufferImageCopy> BufferImageCopy(LayerCount);

	for (int i = 0; i < LayerCount; i++) {
		VkBufferImageCopy bic = {
			.bufferOffset = i * LayerSize,
			.bufferRowLength = 0,
			.bufferImageHeight = 0,
			.imageSubresource = VkImageSubresourceLayers {
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.mipLevel = 0,
				.baseArrayLayer = (u32)i,
				.layerCount = 1
			},
			.imageOffset = VkOffset3D {.x = 0, .y = 0, .z = 0 },
			.imageExtent = VkExtent3D {.width = ImageWidth, .height = ImageHeight, .depth = 1 }
		};

		BufferImageCopy[i] = bic;
	}

	vkCmdCopyBufferToImage(m_copyCmdBuf, Src, Dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 
						   (u32)BufferImageCopy.size(), BufferImageCopy.data());
	SubmitCopyCommand();
}


void VulkanCore::GenerateMipmaps(VkImage Image, u32 ImageWidth, u32 ImageHeight, VkFormat Format, 
								 int LayerCount, u32 MipLevels)
{
	BeginCommandBuffer(m_copyCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	int SrcMipWidth = ImageWidth;
	int SrcMipHeight = ImageHeight;

    VkImageLayout OldLayout, NewLayout;

	for (uint32_t i = 1; i < MipLevels; i++) {
		OldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		NewLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		ImageMemBarrier(m_copyCmdBuf, Image, Format, OldLayout, NewLayout, LayerCount, 1, i - 1);

        int DstMipWidth = 1 < SrcMipWidth ? SrcMipWidth / 2 : 1;
        int DstMipHeight = 1 < SrcMipHeight ? SrcMipHeight / 2 : 1;

		VkImageBlit Blit = {
			.srcSubresource = {
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.mipLevel = i - 1,
				.layerCount = 1
			},

			.srcOffsets = {
				{0, 0, 0},                        // Minimum offset (0,0,0)
				{SrcMipWidth, SrcMipHeight, 1}    // Maximum offset
			},

			.dstSubresource = {
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.mipLevel = i,
				.layerCount = 1
			},

			.dstOffsets = {
				{0, 0, 0},                        // Minimum offset (0,0,0)
				{DstMipWidth, DstMipHeight, 1}    // Maximum offset
			}
		};

		vkCmdBlitImage(m_copyCmdBuf, 
					   Image,
					   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,		// old layout
					   Image,
					   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,		// new layout
					   1,
					   &Blit,
					   VK_FILTER_LINEAR);

		OldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		NewLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		ImageMemBarrier(m_copyCmdBuf, Image, Format, OldLayout, NewLayout, LayerCount, 1, i - 1);

        SrcMipWidth = DstMipWidth;
        SrcMipHeight = DstMipHeight;
	}

	OldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	NewLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	ImageMemBarrier(m_copyCmdBuf, Image, Format, OldLayout, NewLayout, LayerCount, 1, MipLevels - 1);

	SubmitCopyCommand();
}


u32 VulkanCore::GetMemoryTypeIndex(u32 MemTypeBitsMask, VkMemoryPropertyFlags ReqMemPropFlags, bool bExactMatch)
{
	const VkPhysicalDeviceMemoryProperties& MemProps = m_physDevices.Selected().m_memProps;

	for (uint i = 0; i < MemProps.memoryTypeCount; i++) {
		const VkMemoryType& MemType = MemProps.memoryTypes[i];
		uint CurBitmask = (1 << i);

		bool IsCurMemTypeSupported = (MemTypeBitsMask & CurBitmask);

		// Decide between matching exactly or matching a subset of flags
		bool HasRequiredMemProps = bExactMatch
			? (MemType.propertyFlags == ReqMemPropFlags)
			: ((MemType.propertyFlags & ReqMemPropFlags) == ReqMemPropFlags);

		if (IsCurMemTypeSupported && HasRequiredMemProps) {
			return i;
		}
	}

	printf("Cannot find memory type for type %x requested mem props %x (Exact: %d)\n",
		MemTypeBitsMask, ReqMemPropFlags, bExactMatch);
	exit(1);
	return -1;
}


void BufferAndMemory::Destroy(VkDevice Device)
{
	// The handles are reset so that a second Destroy (e.g. VkModel::Destroy called
	// explicitly and then again by ~VkModel) does nothing
	if (m_mem) {
		vkFreeMemory(Device, m_mem, NULL);
		m_mem = VK_NULL_HANDLE;
	}
	if (m_buffer) {
		vkDestroyBuffer(Device, m_buffer, NULL);
		m_buffer = VK_NULL_HANDLE;
	}
}


void VulkanCore::GetFramebufferSize(int& Width, int& Height) const
{
	glfwGetWindowSize(m_mainWindow.GetWindow(), &Width, &Height);
}


u32 VulkanCore::GetInstanceVersion() const
{
	u32 Version = VK_MAKE_API_VERSION(0,
									  m_instanceVersion.Major,
									  m_instanceVersion.Minor,
									  m_instanceVersion.Patch);

	return Version;
}

VkDescriptorSetLayout VulkanCore::CreateDescSetLayout(const std::vector<VkDescriptorSetLayoutBinding>& Bindings)
{
	VkDescriptorSetLayoutCreateInfo LayoutInfo = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.pNext = NULL,
		.flags = 0,			// reserved - must be zero
		.bindingCount = (u32)Bindings.size(),
		.pBindings = Bindings.data()
	};

	VkDescriptorSetLayout DescSetLayout = VK_NULL_HANDLE;

	VkResult res = vkCreateDescriptorSetLayout(m_device, &LayoutInfo, NULL, &DescSetLayout);
	CHECK_VK_RESULT(res, "vkCreateDescriptorSetLayout");

	return DescSetLayout;
}


VkDescriptorPool VulkanCore::CreateDescPool(u32 TextureCount, 
											u32 UniformBufferCount, 
											u32 StorageBufferCount, 
											u32 StorageImageCount,
											u32 MaxSets)
{
	// Pool sizes: each entry specifies how many descriptors of that type the pool can allocate.
	std::vector<VkDescriptorPoolSize> PoolSizes;

	if (TextureCount > 0) {
		VkDescriptorPoolSize TexSize = {
			.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.descriptorCount = TextureCount
		};

		PoolSizes.push_back(TexSize);
	}

	if (UniformBufferCount > 0) {
		VkDescriptorPoolSize UboSize = {
			.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.descriptorCount = UniformBufferCount
		};

		PoolSizes.push_back(UboSize);
	}

	if (StorageBufferCount > 0) {
		VkDescriptorPoolSize SsboSize = {
			.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
			.descriptorCount = StorageBufferCount
		};

		PoolSizes.push_back(SsboSize);
	}

    if (StorageImageCount > 0) {
        VkDescriptorPoolSize StorageImageSize = {
            .type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
            .descriptorCount = StorageImageCount
        };
        PoolSizes.push_back(StorageImageSize);
    }

	// Optionally include VK_DESCRIPTOR_TYPE_SAMPLER or VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
	// if you use separate sampler/image bindings instead of combined descriptors.

	VkDescriptorPoolCreateInfo PoolCreateInfo = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.pNext = NULL,
		.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
		.maxSets = MaxSets,
		.poolSizeCount = (u32)PoolSizes.size(),
		.pPoolSizes = PoolSizes.empty() ? NULL : PoolSizes.data()
	};

	VkDescriptorPool DescPool;

	VkResult res = vkCreateDescriptorPool(m_device, &PoolCreateInfo, NULL, &DescPool);
	CHECK_VK_RESULT(res, "vkCreateDescriptorSetLayout");

	return DescPool;
}


std::vector<BufferAndMemory> VulkanCore::CreateUniformBuffers(size_t Size, size_t BoundRange)
{
	if (BoundRange == 0) {
		BoundRange = Size;
	}

    if (BoundRange > GetPhysicalDeviceLimits().maxUniformBufferRange) {
        printf("Requested uniform buffer range %d exceeds device limit %d\n", 
			(int)BoundRange, (int)GetPhysicalDeviceLimits().maxUniformBufferRange);
		assert(0);
        exit(1);
    }

	std::vector<BufferAndMemory> UniformBuffers;

	UniformBuffers.resize(m_mainWindow.GetNumImages());

	for (int i = 0; i < UniformBuffers.size(); i++) {
		UniformBuffers[i] = CreateUniformBuffer(Size);
	}

	return UniformBuffers;
}


void VulkanCore::SubmitCopyCommand()
{
	vkEndCommandBuffer(m_copyCmdBuf);

	m_mainWindow.GetQueue()->SubmitSync(m_copyCmdBuf);

	m_mainWindow.GetQueue()->WaitIdle();
}


void VulkanCore::CreateDepthResources(VulkanWindow& Window)
{
	int NumSwapChainImages = (int)Window.GetNumImages();

	Window.m_depthImages.resize(NumSwapChainImages);

    VkFormat DepthFormat = m_physDevices.Selected().m_depthFormat;
	VkImageUsageFlagBits Usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
	VkMemoryPropertyFlagBits PropertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	u32 MipLevels = 1;
	VkImageLayout OldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	VkImageLayout NewLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkExtent2D SwapChainExtent = Window.GetSwapChainExtent();

	for (int i = 0; i < NumSwapChainImages; i++) {
		CreateImage(Window.m_depthImages[i], SwapChainExtent.width, SwapChainExtent.height, DepthFormat,
					Usage, PropertyFlags, false, MipLevels);

		TransitionImageLayout(Window.m_depthImages[i].m_image, DepthFormat, OldLayout, NewLayout, 1, MipLevels);

		Window.m_depthImages[i].m_view = CreateImageView(m_device, Window.m_depthImages[i].m_image, 
												         DepthFormat, VK_IMAGE_ASPECT_DEPTH_BIT, false, MipLevels);
	}
}


const VkPhysicalDeviceLimits& VulkanCore::GetPhysicalDeviceLimits() const
{
	return m_physDevices.Selected().m_devProps.limits;
}


void VulkanCore::BeginDynamicRenderingSwapChain(VkCommandBuffer CmdBuf, int ImageIndex,
												VkClearValue* pClearColor, VkClearValue* pDepthValue)
{
    VkImageView ColorView = m_mainWindow.GetImageView(ImageIndex);
	VkImageView DepthView = m_depthEnabled ? m_mainWindow.GetDepthView(ImageIndex) : VK_NULL_HANDLE;
    BeginDynamicRendering(CmdBuf, ColorView, pClearColor, DepthView, pDepthValue);
}


void VulkanCore::BeginDynamicRendering(VkCommandBuffer CmdBuf, VkImageView ImageView, VkClearValue* pClearColor,
									   VkImageView DepthView, VkClearValue* pDepthValue, const VkExtent2D* pRenderExtent)
{
	VkRenderingAttachmentInfoKHR ColorAttachment = {
		.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
		.pNext = NULL,
        .imageView = ImageView,
		.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		.resolveMode = VK_RESOLVE_MODE_NONE,
		.resolveImageView = VK_NULL_HANDLE,
		.resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.loadOp = pClearColor ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE
	};

	if (pClearColor) {
		ColorAttachment.clearValue = *pClearColor;
	}

	VkRenderingAttachmentInfo DepthAttachment = {};
	bool UseDepth = (DepthView != VK_NULL_HANDLE);
    bool UseColor = (ImageView != VK_NULL_HANDLE);

	if (UseDepth) {
		DepthAttachment = {
			.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
			.pNext = NULL,
			.imageView = DepthView,
			.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			.resolveMode = VK_RESOLVE_MODE_NONE,
			.resolveImageView = VK_NULL_HANDLE,
			.resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
			.loadOp = pDepthValue ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
			.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
		};

		if (pDepthValue) {
			DepthAttachment.clearValue = *pDepthValue;
		}
	}

	VkRect2D RenderArea;
    RenderArea.offset = { 0, 0 };
    RenderArea.extent = pRenderExtent ? *pRenderExtent : GetSwapChainExtent();

	VkRenderingInfoKHR RenderingInfo = {
		.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
		.renderArea = RenderArea,
		.layerCount = 1,
		.viewMask = 0,
		.colorAttachmentCount = UseColor ? 1u : 0u,
		.pColorAttachments = UseColor ? &ColorAttachment : NULL,
		.pDepthAttachment = UseDepth ? &DepthAttachment : NULL
	};

	vkCmdBeginRendering(CmdBuf, &RenderingInfo);

	VkViewport Viewport{};
	Viewport.x = 0.0f;
	Viewport.y = (float)RenderArea.extent.height;
	Viewport.width = (float)RenderArea.extent.width;
	Viewport.height = -(float)RenderArea.extent.height;
	Viewport.minDepth = 0.0f;
	Viewport.maxDepth = 1.0f;

	VkRect2D Scissor{};
	Scissor.offset = { 0, 0 };
	Scissor.extent.width = RenderArea.extent.width;
	Scissor.extent.height = RenderArea.extent.height;

	vkCmdSetViewport(CmdBuf, 0, 1, &Viewport);
	vkCmdSetScissor(CmdBuf, 0, 1, &Scissor);
}


VulkanWindow* VulkanCore::AddWindow(GLFWwindow* pWindow)
{
    VulkanWindow* pNewWindow = new VulkanWindow();
    pNewWindow->m_pWindow = pWindow;
    CreateSurface(*pNewWindow);

    const PhysicalDevice& PhysDev = m_physDevices.Selected();

    VkBool32 SupportsPresent = false;
	VkResult res = vkGetPhysicalDeviceSurfaceSupportKHR(PhysDev.m_physDevice, m_queueFamily, pNewWindow->m_surface, &SupportsPresent);
	CHECK_VK_RESULT(res, "vkGetPhysicalDeviceSurfaceSupportKHR error\n");

	if (!SupportsPresent) {
        printf("Error: The selected physical device does not support presenting to the new window's surface\n");
        assert(0);
        exit(1);
	}

    QuerySurfaceProps(*pNewWindow);

	CreateSwapChain(*pNewWindow, m_disableSwapChainSRGB);

	assert(pNewWindow->GetNumImages() <= m_mainWindow.GetNumImages());
	assert(pNewWindow->GetSwapChainFormat() == m_mainWindow.GetSwapChainFormat());

	if (m_depthEnabled) {
        CreateDepthResources(*pNewWindow);
	}

    pNewWindow->m_queue.Init(m_device, pNewWindow->m_swapChain, m_queueFamily, 0, false);

    m_secondaryWindows.push_back(pNewWindow);

    return pNewWindow;
}


bool VulkanCore::CaptureSwapChainImage(u32 ImageIndex, const char* pPath)
{
	// The frame has been submitted but not presented, so let it finish
	m_mainWindow.GetQueue()->WaitIdle();

	u32 Width = (u32)m_mainWindow.m_windowWidth;
	u32 Height = (u32)m_mainWindow.m_windowHeight;
	VkDeviceSize Size = (VkDeviceSize)Width * Height * 4;
    VkImage Image = m_mainWindow.m_swapChainImages[ImageIndex].m_image;

	BufferAndMemory Buf = CreateBuffer(Size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
									   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

	VkImageMemoryBarrier Barrier = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.pNext = NULL,
		.srcAccessMask = 0,
		.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
		.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
		.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = Image,
		.subresourceRange = VkImageSubresourceRange {
			.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
			.baseMipLevel = 0,
			.levelCount = 1,
			.baseArrayLayer = 0,
			.layerCount = 1
		}
	};

	BeginCommandBuffer(m_copyCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	vkCmdPipelineBarrier(m_copyCmdBuf, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
						 0, 0, NULL, 0, NULL, 1, &Barrier);

	VkBufferImageCopy Region = {
		.bufferOffset = 0,
		.bufferRowLength = 0,
		.bufferImageHeight = 0,
		.imageSubresource = VkImageSubresourceLayers {
			.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
			.mipLevel = 0,
			.baseArrayLayer = 0,
			.layerCount = 1
		},
		.imageOffset = VkOffset3D {.x = 0, .y = 0, .z = 0 },
		.imageExtent = VkExtent3D {.width = Width, .height = Height, .depth = 1 }
	};

	vkCmdCopyImageToBuffer(m_copyCmdBuf, Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, Buf.m_buffer, 1, &Region);

	Barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.dstAccessMask = 0;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

	vkCmdPipelineBarrier(m_copyCmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
						 0, 0, NULL, 0, NULL, 1, &Barrier);

	SubmitCopyCommand();

	void* pMem = NULL;
	VkResult res = vkMapMemory(m_device, Buf.m_mem, 0, VK_WHOLE_SIZE, 0, &pMem);
	CHECK_VK_RESULT(res, "vkMapMemory");

	std::vector<unsigned char> Pixels((size_t)Size);
	memcpy(Pixels.data(), pMem, (size_t)Size);

	vkUnmapMemory(m_device, Buf.m_mem);
	Buf.Destroy(m_device);

	VkFormat Format = m_mainWindow.GetSwapChainFormat();
	bool IsBGRA = (Format == VK_FORMAT_B8G8R8A8_UNORM) || (Format == VK_FORMAT_B8G8R8A8_SRGB);

	for (size_t i = 0; i < Pixels.size(); i += 4) {
		if (IsBGRA) {
			std::swap(Pixels[i], Pixels[i + 2]);
		}
		Pixels[i + 3] = 255;
	}

	if (!Regress::GetState().InfoWritten) {
		Regress::WriteInfo((int)Width, (int)Height);
		Regress::GetState().InfoWritten = true;
	}

	return Regress::WritePNG(pPath, (int)Width, (int)Height, Pixels.data(), false);
}


VkExtent2D VulkanCore::GetSwapChainExtent() const
{
    VkExtent2D Extent = m_mainWindow.GetSwapChainExtent();
    return Extent;
}


void VulkanCore::QuerySurfaceProps(VulkanWindow& Window)
{
	VkPhysicalDevice PhysDev = m_physDevices.Selected().m_physDevice;

	VkResult res = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(PhysDev, Window.m_surface, &Window.m_surfaceCaps);
    CHECK_VK_RESULT(res, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR error\n");

	uint NumFormats = 0;
	res = vkGetPhysicalDeviceSurfaceFormatsKHR(PhysDev, Window.m_surface, &NumFormats, NULL);
	CHECK_VK_RESULT(res, "vkGetPhysicalDeviceSurfaceFormatsKHR error\n");

	if (NumFormats > 0) {
		Window.m_surfaceFormats.resize(NumFormats);

		res = vkGetPhysicalDeviceSurfaceFormatsKHR(PhysDev, Window.m_surface, &NumFormats, Window.m_surfaceFormats.data());
		CHECK_VK_RESULT(res, "vkGetPhysicalDeviceSurfaceFormatsKHR (2) error\n");

		for (uint j = 0; j < NumFormats; j++) {
			const VkSurfaceFormatKHR& SurfaceFormat = Window.m_surfaceFormats[j];
			printf("    Format %d color space %d\n", SurfaceFormat.format, SurfaceFormat.colorSpace);
		}
	} else {
		printf("Warning! no formats are supported\n");
	}

	u32 NumPresentModes = 0;

	res = vkGetPhysicalDeviceSurfacePresentModesKHR(PhysDev, Window.m_surface, &NumPresentModes, NULL);
	CHECK_VK_RESULT(res, "vkGetPhysicalDeviceSurfacePresentModesKHR (1) error\n");

	assert(NumPresentModes != 0);

	Window.m_presentModes.resize(NumPresentModes);

	res = vkGetPhysicalDeviceSurfacePresentModesKHR(PhysDev, Window.m_surface, &NumPresentModes, Window.m_presentModes.data());
	CHECK_VK_RESULT(res, "vkGetPhysicalDeviceSurfacePresentModesKHR (2) error\n");

	printf("Number of presentation modes %d\n", NumPresentModes);
}


void BufferAndMemory::Update(VkDevice Device, const void* pData, size_t Size) 
{
	void* pMem = NULL;
	VkResult res = vkMapMemory(Device, m_mem, 0, VK_WHOLE_SIZE, 0, &pMem);
	CHECK_VK_RESULT(res, "vkMapMemory");

	memcpy(pMem, pData, Size);

	// Explicitly flush memory ranges so the GPU sees the CPU modifications
	VkMappedMemoryRange memRange = {};
	memRange.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
	memRange.memory = m_mem;
	memRange.offset = 0;
	memRange.size = VK_WHOLE_SIZE; // Use the aligned size, not raw Size

	vkFlushMappedMemoryRanges(Device, 1, &memRange);

	vkUnmapMemory(Device, m_mem);
}

}
