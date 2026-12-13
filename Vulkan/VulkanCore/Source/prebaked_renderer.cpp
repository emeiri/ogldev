/*

		Copyright 2026 Etay Meiri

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

#include <stdio.h>
#include <stdlib.h>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/ext.hpp>

#include "ogldev_vulkan_prebaked_renderer.h"
#include "ogldev_vulkan_wrapper.h"
#include "ogldev_vulkan_shader.h"

namespace OgldevVK {

#define MAX_TEXTURES 4096
#define SHADOW_MAP_WIDTH 2048
#define SHADOW_MAP_HEIGHT 2048

#define BIG_TEXTURE_ARRAY_BINDING 0

VkFormat OffscreenColorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

static void InitCameraForView(GLMCameraFirstPerson& Cam, const GLMCameraFirstPerson& Src, float Width, float Height)
{
	Cam = Src;
	PersProjInfo Info = Cam.GetPersProjInfo();
	Info.Width = Width;
	Info.Height = Height;
	Cam.Init(Cam.GetPosition(), Cam.GetTarget(), Cam.GetUp(), Info);
}

void WindowContext::Init(VulkanCore& vkCore, VIEW_TARGET ViewTarget, VulkanWindow* pVulkanWindow, const VkExtent2D& Extent)
{
    m_viewTarget = ViewTarget;
    m_pVulkanWindow = pVulkanWindow;
    m_extent = Extent;
    if (m_viewTarget == VIEW_TARGET_IMGUI_PANEL) {
        printf("WindowContext: IMGUI panel extent: %d x %d\n", m_extent.width, m_extent.height);
    } else {
        printf("WindowContext: window extent: %d x %d\n", m_pVulkanWindow->GetSwapChainExtent().width,
            m_pVulkanWindow->GetSwapChainExtent().height);
    }

	if (m_viewTarget == VIEW_TARGET_IMGUI_PANEL) {
        m_panelSampler = CreateTextureSampler(vkCore.GetDevice(), VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, -1.0f);
		VkImageUsageFlags ColorUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		VkFormat ColorFormat = pVulkanWindow->GetSwapChainFormat();

		m_viewImages.resize(m_pVulkanWindow->GetNumImages());

		for (int i = 0; i < (int)m_viewImages.size(); i++) {
			vkCore.CreateTexture(m_viewImages[i], Extent.width, Extent.height, ColorUsage, ColorFormat, false);
		}
	}
}


void WindowContext::RegisterWithImGui()
{
    assert(m_viewTarget == VIEW_TARGET_IMGUI_PANEL);

	m_imGUITextureIDs.resize(m_pVulkanWindow->GetNumImages());

    for (int i = 0; i < (int)m_viewImages.size(); i++) {
        m_imGUITextureIDs[i] = ImGui_ImplVulkan_AddTexture(m_panelSampler, m_viewImages[i].m_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
}


void WindowContext::Destroy(VulkanCore& vkCore)
{
	for (MeshCmdBufs& v : m_lightPassCmdBufs) {
		vkCore.FreeCommandBuffers((u32)v.m_cbs.size(), v.m_cbs.data());
	}

	for (MeshCmdBufs& v : m_pbrLightPassCmdBufs) {
		vkCore.FreeCommandBuffers((u32)v.m_cbs.size(), v.m_cbs.data());
	}

	for (std::vector<VkCommandBuffer>& v : m_shadowPassCmdBufs) {
		vkCore.FreeCommandBuffers((u32)v.size(), v.data());
	}

    if (m_swapChainColorToPresentCmdBufs.size() > 0) {
		vkCore.FreeCommandBuffers(m_swapChainColorToPresentCmdBufs);
    }
	
    if (m_toneMappingCmdBufs.size() > 0) {
        vkCore.FreeCommandBuffers(m_toneMappingCmdBufs);
    }

    if (m_fallbackCopyCmdBufs.size() > 0) {
        vkCore.FreeCommandBuffers(m_fallbackCopyCmdBufs);
    }

    for (VkDescriptorSet& DescSet : m_imGUITextureIDs) {
        ImGui_ImplVulkan_RemoveTexture(DescSet);
    }

	vkDestroySampler(vkCore.GetDevice(), m_panelSampler, NULL);

	m_skybox.Destroy();

	m_modelContext.Destroy(vkCore.GetDevice());

    for (VulkanTexture& Tex : m_viewImages) {
        Tex.Destroy(vkCore.GetDevice());
    }

	for (int i = 0; i < (int)m_offscreenImages.size(); i++) {
		m_offscreenImages[i].Destroy(vkCore.GetDevice());
	}

	for (int Image = 0; Image < (int)m_shadowMaps.size(); Image++) {
		for (int Light = 0; Light < (int)m_shadowMaps[Image].size(); Light++) {
			m_shadowMaps[Image][Light].Destroy(vkCore.GetDevice());
		}
	}

	for (BufferAndMemory& ub : m_uniformBuffersLightTransforms) {
		ub.Destroy(vkCore.GetDevice());
	}
}


PreBakedRenderer::PreBakedRenderer(int WindowWidth, int WindowHeight,
	                               const std::string& AppName, GameCallbacks* pGameCallbacks)
{
	m_windowSize[0].m_width = WindowWidth;
	m_windowSize[0].m_height = WindowHeight;
	m_appName = AppName;
	m_pGameCallbacks = pGameCallbacks;
	m_lights.resize(MAX_NUM_LIGHTS);
}


PreBakedRenderer::PreBakedRenderer(int WindowWidth1, int WindowHeight1,
	int WindowWidth2, int WindowHeight2,
	const std::string& AppName, GameCallbacks* pGameCallbacks)
{
	m_windowSize[0].m_width = WindowWidth1;
	m_windowSize[0].m_height = WindowHeight1;
	m_windowSize[1].m_width = WindowWidth2;
	m_windowSize[1].m_height = WindowHeight2;
	m_appName = AppName;
	m_pGameCallbacks = pGameCallbacks;
	m_lights.resize(MAX_NUM_LIGHTS);
}


PreBakedRenderer::~PreBakedRenderer()
{
	if (m_vkCore.GetDevice() != VK_NULL_HANDLE) {
		vkDeviceWaitIdle(m_vkCore.GetDevice());
	}

	m_brdfLUT.Destroy(m_device);
	m_irradianceMap.Destroy(m_device);
	m_envMap.Destroy(m_device);

    m_mainWindowContext.Destroy(m_vkCore);
    
    if (m_pWindow2) {
        m_secondaryWindowContext.Destroy(m_vkCore);
    }

    for (WindowContext& Panel : m_panels) {
        Panel.Destroy(m_vkCore);
    }

	m_imGUIRenderer.Destroy();

    delete m_pModel;

	vkDestroyShaderModule(m_device, m_vs, NULL);
	vkDestroyShaderModule(m_device, m_fs, NULL);
	vkDestroyShaderModule(m_device, m_pbrFs, NULL);

	for (LightingProgram& p : m_pipelines) {
		p.Destroy();
	}

	for (LightingProgram& p : m_pbrPipelines) {
		p.Destroy();
	}

	m_vkCore.FreeCommandBuffer(m_utilCmdBuf);

	m_shadowProgram.Destroy();
    m_toneMappingPipeline.Destroy();    

	m_bigTextureArray.Destroy();

	vkDestroyDescriptorPool(m_device, m_descPool, NULL);

    glfwDestroyWindow(m_pWindow);
    if (m_pWindow2) {
        glfwDestroyWindow(m_pWindow2);
    }

	glfwTerminate();
}


void PreBakedRenderer::Init(const std::string& AssetPath)
{
	m_pWindow = glfw_vulkan_init(m_windowSize[0].m_width, m_windowSize[0].m_height, m_appName.c_str());

	if (m_windowSize[1].m_width > 0 && m_windowSize[1].m_height > 0) {
        std::string Title2 = m_appName + " (2)";
		m_pWindow2 = glfw_vulkan_create_window(m_windowSize[1].m_width, m_windowSize[1].m_height, Title2.c_str());
	}

	m_vkCore.Init(m_appName.c_str(), m_pWindow, (InitFlags)(OGLDEV_VK_INIT_COMPUTE_ENABLED));
	m_device = m_vkCore.GetDevice();

	m_mainWindowContext.Init(m_vkCore, VIEW_TARGET_WINDOW, m_vkCore.GetMainWindow(), {});

	if (m_pWindow2) {
		OgldevVK::VulkanWindow* pVulkanWindow = m_vkCore.AddWindow(m_pWindow2);
		printf("Secondary window added, swap chain format: %d\n", (int)pVulkanWindow->GetSwapChainFormat());
		printf("Secondary window num images: %d\n", pVulkanWindow->GetNumImages());

		m_secondaryWindowContext.Init(m_vkCore, VIEW_TARGET_WINDOW, pVulkanWindow, {});
    } 
	
    for (int i = 0; i < (int)m_panelExtents.size(); i++) {
        WindowContext& PanelContext = m_panels[i];
        PanelContext.Init(m_vkCore, VIEW_TARGET_IMGUI_PANEL, m_vkCore.GetMainWindow(), m_panelExtents[i]);
    }

	LoadPBRTextures();
	CreateShaders();
	CreateDescriptorPool();
	InitBigTextureArray();
	m_vkCore.CreateCommandBuffers(1, &m_utilCmdBuf);
	CreatePipelines();

	CreateMesh(AssetPath);
	InitCameraFromModel();
    
	CreateWindowContext(m_mainWindowContext);

    if (m_pWindow2) {
        CreateWindowContext(m_secondaryWindowContext);
    }

    for (WindowContext& PanelContext : m_panels) {
        CreateWindowContext(PanelContext);
    }

    // The object is ready to receive callbacks
	glfw_vulkan_set_callbacks(m_pWindow, this);

	if (m_pWindow2) {
        glfw_vulkan_set_callbacks(m_pWindow2, this);
    }

	m_imGUIRenderer.Init(&m_vkCore);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigWindowsMoveFromTitleBarOnly = true; // Tutorial36: Prevent ImGui from moving when clicking on the panel window

    for (WindowContext& PanelContext : m_panels) {
        PanelContext.RegisterWithImGui();
    }

    m_isInitialized = true;
}


void PreBakedRenderer::AddPanel(u32 Width, u32 Height)
{
	assert(!m_isInitialized); // Must be called before Init()
    m_panelExtents.push_back({ Width, Height });
    m_panels.push_back(WindowContext());
}


void PreBakedRenderer::RenderWindow(WindowContext& WinContext)
{
	u32 ImageIndex = WinContext.m_pVulkanWindow->GetQueue()->AcquireNextImage();

	std::vector<VkCommandBuffer> SubmissionCmdBufs;

    if (m_showGui && (&WinContext == &m_mainWindowContext)) {
		for (WindowContext& PanelContext : m_panels) {
            AppendSceneCommandBuffers(PanelContext, ImageIndex, SubmissionCmdBufs);
            SubmissionCmdBufs.push_back(PanelContext.m_swapChainColorToPresentCmdBufs[ImageIndex]);
        }
    }

	AppendSceneCommandBuffers(WinContext, ImageIndex, SubmissionCmdBufs);

	if (m_showGui && &WinContext == &m_mainWindowContext) {
		UpdateGUI(ImageIndex);
		VkCommandBuffer ImGUICmdBuf = m_imGUIRenderer.PrepareCommandBuffer(ImageIndex);
		SubmissionCmdBufs.push_back(ImGUICmdBuf);
	} else {
		SubmissionCmdBufs.push_back(WinContext.m_swapChainColorToPresentCmdBufs[ImageIndex]);
	}

	WinContext.m_pVulkanWindow->GetQueue()->SubmitAsync(SubmissionCmdBufs);
	WinContext.m_pVulkanWindow->GetQueue()->Present(ImageIndex);
}


void PreBakedRenderer::AppendSceneCommandBuffers(WindowContext& WindowContext, u32 ImageIndex, std::vector<VkCommandBuffer>& CmdBufs)
{
	UpdateUniformBuffers(WindowContext, ImageIndex);

	int NumActiveLights = m_pModel->GetNumLights();

	for (int LightIndex = 0; LightIndex < NumActiveLights; LightIndex++) {
		CmdBufs.push_back(WindowContext.m_shadowPassCmdBufs[ImageIndex][LightIndex]);
	}

	CmdBufs.push_back(m_isPBR ? WindowContext.m_pbrLightPassCmdBufs[m_lightingMode].m_cbs[ImageIndex] :
		              WindowContext.m_lightPassCmdBufs[m_lightingMode].m_cbs[ImageIndex]);

	if (m_enableToneMapping) {
		CmdBufs.push_back(WindowContext.m_toneMappingCmdBufs[ImageIndex]);
	} else {
		CmdBufs.push_back(WindowContext.m_fallbackCopyCmdBufs[ImageIndex]);
	}
}


void PreBakedRenderer::Key(GLFWwindow* pWindow, int Key, int Scancode, int Action, int Mods)
{
    printf("[%s] Key: %d, Scancode: %d, Action: %d, Mods: %d\n", 
			pWindow == m_pWindow ? "main" : "second", Key, Scancode, Action, Mods);

	bool Handled = true;
	bool Press = Action != GLFW_RELEASE;

	switch (Key) {
	case GLFW_KEY_SPACE:
		if (Press) {
			m_showGui = !m_showGui;
            if (!m_showGui) {
                m_hoveredPanelId = NO_PANEL_ID;
            }
		}
		break;

	case GLFW_KEY_ESCAPE:
	case GLFW_KEY_Q:
		if (Press) {
			glfwSetWindowShouldClose(pWindow, GLFW_TRUE);
		}
		break;

	case GLFW_KEY_C:
		if (Press) {
			if (pWindow == m_pWindow) {
				m_mainWindowContext.m_gameCamera.Print();
			} else if (pWindow == m_pWindow2) {
                m_secondaryWindowContext.m_gameCamera.Print();
			}
		}
		break;

	default:
		Handled = false;
	}

	if (!Handled) {
		if (m_hoveredPanelId != NO_PANEL_ID) {
			Handled = GLFWCameraHandler(m_panels[m_hoveredPanelId].m_gameCamera.m_movement, Key, Action, Mods);
		} else if (pWindow == m_pWindow) {
            Handled = GLFWCameraHandler(m_mainWindowContext.m_gameCamera.m_movement, Key, Action, Mods);
        } else if (pWindow == m_pWindow2) {
            Handled = GLFWCameraHandler(m_secondaryWindowContext.m_gameCamera.m_movement, Key, Action, Mods);
        }

		if (!Handled && m_pGameCallbacks) {
			m_pGameCallbacks->OnKey(Key, Scancode, Action, Mods);
		}
	}
}


void PreBakedRenderer::MouseMove(GLFWwindow* pWindow, double x, double y)
{
    int TargetPanelId = (m_mouseOwningPanelId != NO_PANEL_ID) ? m_mouseOwningPanelId : m_hoveredPanelId;

	if (TargetPanelId != NO_PANEL_ID) {
		m_panels[TargetPanelId].m_gameCamera.SetMousePos((float)x, (float)y);
	} else if (pWindow == m_pWindow) {
        m_mainWindowContext.m_gameCamera.SetMousePos((float)x, (float)y);
    } else if (pWindow == m_pWindow2) {
        m_secondaryWindowContext.m_gameCamera.SetMousePos((float)x, (float)y);
    }
}


void PreBakedRenderer::MouseButton(GLFWwindow* pWindow, int Button, int Action, int Mods)
{
	if ((m_mouseOwningPanelId != NO_PANEL_ID) && (Action == GLFW_RELEASE)) {
        m_panels[m_mouseOwningPanelId].m_gameCamera.HandleMouseButton(Button, Action, Mods);
        m_mouseOwningPanelId = NO_PANEL_ID;
        return;
    }

	if (m_hoveredPanelId != NO_PANEL_ID) {
		if (Action == GLFW_PRESS) {
			m_mouseOwningPanelId = m_hoveredPanelId;
		}
		m_panels[m_hoveredPanelId].m_gameCamera.HandleMouseButton(Button, Action, Mods);
	}

	if (m_showGui && IsMouseControlledByImGUI()) {
		return;
	}

	if (pWindow == m_pWindow) {
		m_mainWindowContext.m_gameCamera.HandleMouseButton(Button, Action, Mods);
	} else if (pWindow == m_pWindow2) {
        m_secondaryWindowContext.m_gameCamera.HandleMouseButton(Button, Action, Mods);
	}
}


void PreBakedRenderer::Execute()
{
	float CurTime = (float)glfwGetTime();

	int Frames = 0;
	float FPSTime = 0.0f;
	while (!glfwWindowShouldClose(m_pWindow) && 
		  (!m_pWindow2 || !glfwWindowShouldClose(m_pWindow2))) {
		double Time = glfwGetTime();
		float dt = (float)(Time - CurTime);

		if (m_pGameCallbacks) {
			m_pGameCallbacks->UpdateGameState(dt);
		}

        UpdateCameras(dt);

		RenderScenes();

		CurTime = (float)Time;
		glfwPollEvents();

		Frames++;
		FPSTime += dt;

		if (FPSTime >= 1.0f) {
			char Title[256];
			snprintf(Title, sizeof(Title), "%s : FPS %d\n", m_appName.c_str(), Frames);
			glfwSetWindowTitle(m_pWindow, Title);
			FPSTime = 0.0f;
			Frames = 0;
		}
	}
}


void PreBakedRenderer::UpdateCameras(float dt)
{
	m_mainWindowContext.m_gameCamera.Update(dt);

	if (m_pWindow2) {
		m_secondaryWindowContext.m_gameCamera.Update(dt);
	}

    for (WindowContext& PanelContext : m_panels) {
        PanelContext.m_gameCamera.Update(dt);
    }
}


void PreBakedRenderer::RenderScenes()
{
    if (glfwGetWindowAttrib(m_pWindow, GLFW_ICONIFIED) == GLFW_FALSE) {
		RenderWindow(m_mainWindowContext);
    }
    
    if (m_pWindow2) {
        if (glfwGetWindowAttrib(m_pWindow2, GLFW_ICONIFIED) == GLFW_FALSE) {
            RenderWindow(m_secondaryWindowContext);
        }
    }
}


void PreBakedRenderer::InitCameraFromModel()
{
	glm::vec3 DefaultPos(0.0f, 0.0f, -5.0f);
	glm::vec3 DefaultTarget(0.0f, 0.0f, 1.0f);
	glm::vec3 DefaultUp(0.0f, 1.0f, 0.0f);
	PersProjInfo DefaultPersProj;
	DefaultPersProj.FOV = 45.0f;
	DefaultPersProj.zNear = 0.1f;
	DefaultPersProj.zFar = 1000.0f;

	if (m_pModel->GetCameras().size() == 0) {
		printf("No cameras found in the model, using default camera\n");
		DefaultPersProj.Width = (float)m_windowSize[0].m_width;
		DefaultPersProj.Height = (float)m_windowSize[0].m_height;
		m_mainWindowContext.m_gameCamera.Init(DefaultPos, DefaultTarget, DefaultUp, DefaultPersProj);

        if (m_pWindow2) {
			DefaultPersProj.Width = (float)m_windowSize[1].m_width;
			DefaultPersProj.Height = (float)m_windowSize[1].m_height;
            m_secondaryWindowContext.m_gameCamera.Init(DefaultPos, DefaultTarget, DefaultUp, DefaultPersProj);
        }

        for (int i = 0; i < (int)m_panels.size(); i++) {
            WindowContext& PanelContext = m_panels[i];
			DefaultPersProj.Width = (float)m_panelExtents[i].width;
			DefaultPersProj.Height = (float)m_panelExtents[i].height;
            PanelContext.m_gameCamera.Init(DefaultPos, DefaultTarget, DefaultUp, DefaultPersProj);
        }
	} else {
        InitCameraForView(m_mainWindowContext.m_gameCamera, m_pModel->GetCameras()[0], 
						 (float)m_windowSize[0].m_width, (float)m_windowSize[0].m_height);

        if (m_pWindow2) {
            InitCameraForView(m_secondaryWindowContext.m_gameCamera, m_pModel->GetCameras()[0], 
							 (float)m_windowSize[1].m_width, (float)m_windowSize[1].m_height);
        }

        for (int i = 0; i < (int)m_panels.size(); i++) {
            InitCameraForView(m_panels[i].m_gameCamera, m_pModel->GetCameras()[0],
						     (float)m_panelExtents[i].width, (float)m_panelExtents[i].height);
        }
	}
}


void PreBakedRenderer::CreateCommandBuffers(WindowContext& WindowContext)
{
	WindowContext.m_lightPassCmdBufs.resize(NUM_LIGHTING_MODES);

    int NumImages = WindowContext.GetNumImages();

	for (MeshCmdBufs& v : WindowContext.m_lightPassCmdBufs) {
		v.m_cbs.resize(NumImages);
		m_vkCore.CreateCommandBuffers(NumImages, v.m_cbs.data());
	}

	WindowContext.m_pbrLightPassCmdBufs.resize(NUM_LIGHTING_MODES);

	for (MeshCmdBufs& v : WindowContext.m_pbrLightPassCmdBufs) {
		v.m_cbs.resize(NumImages);
		m_vkCore.CreateCommandBuffers(NumImages, v.m_cbs.data());
	}

	WindowContext.m_shadowPassCmdBufs.resize(NumImages);

	for (std::vector<VkCommandBuffer>& v : WindowContext.m_shadowPassCmdBufs) {
		v.resize(MAX_NUM_LIGHTS);
		m_vkCore.CreateCommandBuffers(MAX_NUM_LIGHTS, v.data());
	}

	printf("Created command buffers\n");
}


void PreBakedRenderer::CreateDescriptorPool()
{
	u32 TextureCount = MAX_TEXTURES * 4;
	u32 UniformBufferCount = 50;
	u32 StorageBufferCount = 50;
	u32 StorageImageCount = m_mainWindowContext.GetNumImages();
	u32 MaxSets = (StorageImageCount * (NUM_LIGHTING_MODES + 1)) +
		StorageImageCount + // +1 for the global texture array descriptor set
		StorageImageCount; // +1 for the skybox descriptor set

	int NumContexts = 1 + (m_pWindow2 ? 1 : 0) + (int)m_panels.size();
	StorageImageCount *= NumContexts;  
	MaxSets *= NumContexts;

	m_descPool = m_vkCore.CreateDescPool(TextureCount, UniformBufferCount, StorageBufferCount, StorageImageCount, MaxSets);
}


void PreBakedRenderer::InitBigTextureArray()
{
	m_bigTextureArray.Init(m_vkCore.GetDevice(), m_descPool, MAX_TEXTURES, BIG_TEXTURE_ARRAY_BINDING);
}


void PreBakedRenderer::CreateOffscreenImages(WindowContext& WindowContext)
{
	WindowContext.m_offscreenImages.resize(WindowContext.GetNumImages());

	VkExtent2D Extent = WindowContext.GetExtent();
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();
	VkImageUsageFlags ColorUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
								   VK_IMAGE_USAGE_SAMPLED_BIT |
								   VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	VkImageUsageFlags DepthUsage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

	for (int i = 0; i < (int)WindowContext.m_offscreenImages.size(); i++) {
		m_vkCore.CreateTexture(WindowContext.m_offscreenImages[i].m_color, Extent.width, Extent.height,
			                   ColorUsage, OffscreenColorFormat, false);

		m_vkCore.CreateTexture(WindowContext.m_offscreenImages[i].m_depth, Extent.width, Extent.height,
			                   DepthUsage, DepthFormat, false);
	}
}


void PreBakedRenderer::CreateShadowMaps(WindowContext& WindowContext)
{
    int NumImages = WindowContext.GetNumImages();

	WindowContext.m_shadowMaps.resize(NumImages);

	VkImageUsageFlags DepthUsage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();

	for (int Image = 0; Image < NumImages; Image++) {
		WindowContext.m_shadowMaps[Image].resize(MAX_NUM_LIGHTS);
		for (int l = 0; l < MAX_NUM_LIGHTS; l++) {
			m_vkCore.CreateTexture(WindowContext.m_shadowMaps[Image][l], SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT,
				DepthUsage, DepthFormat, false);
			BeginCommandBuffer(m_utilCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

			VkClearValue DepthValue = {
				.depthStencil = {.depth = 1.0f, .stencil = 0 }
			};

			VkExtent2D RenderExtent = { SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT };

			m_vkCore.BeginDynamicRendering(m_utilCmdBuf, NULL, NULL,
				                           WindowContext.m_shadowMaps[Image][l].m_view, &DepthValue, &RenderExtent);
			vkCmdEndRendering(m_utilCmdBuf);
			WindowContext.m_shadowMaps[Image][l].TransitionLayout(m_utilCmdBuf, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
			vkEndCommandBuffer(m_utilCmdBuf);
			m_vkCore.GetQueue()->SubmitSync(m_utilCmdBuf);
			m_vkCore.GetQueue()->WaitIdle();
		}
	}
}


void PreBakedRenderer::CreateMesh(const std::string& AssetPath)
{
	m_pModel = new VkModel();

	m_pModel->Init(&m_vkCore, true, false);
	ModelLoadFlags Flags;
	Flags.ConvertToLeftHanded = true;
	m_pModel->LoadAssimpModel(AssetPath, Flags);

	m_pModel->UpdateModelDesc(m_modelDescs[0], true);

	m_bigTextureArray.CreateTextureArray(m_modelDescs);

	LoadLightsFromModel();
}


void PreBakedRenderer::LoadLightsFromModel()
{
	int NumTotalLights = 0;

	const std::vector<DirectionalLight>& DirLights = m_pModel->GetDirLights();

	if (DirLights.size() > 0) {

		for (int i = 0; i < (int)DirLights.size(); i++) {
			const DirectionalLight& l = DirLights[i];
			m_lights[NumTotalLights + i] = {
				.Color = l.Color.ToGLM(),
				.LightType = LIGHT_TYPE_DIR,
				.Direction = l.WorldDirection.ToGLM(),
				.AmbientIntensity = l.AmbientIntensity,
				.WorldPos = glm::vec3(0.0f),
				.DiffuseIntensity = l.DiffuseIntensity,
			};
		}

		NumTotalLights += (int)DirLights.size();
	}

	const std::vector<PointLight>& PointLights = m_pModel->GetPointLights();

	for (int i = 0; i < (int)PointLights.size(); i++) {
		const PointLight& l = PointLights[i];
		m_lights[NumTotalLights + i] = {
			.Color = l.Color.ToGLM(),
			.LightType = LIGHT_TYPE_POINT,
			.Direction = glm::vec3(0),
			.AmbientIntensity = l.AmbientIntensity,
			.WorldPos = l.WorldPosition.ToGLM(),
			.DiffuseIntensity = l.DiffuseIntensity,
			.Atten_Constant = l.Attenuation.Constant,
			.Atten_Linear = l.Attenuation.Linear,
			.Atten_Exp = l.Attenuation.Exp
		};
	}

	NumTotalLights += (int)PointLights.size();

	const std::vector<SpotLight>& SpotLights = m_pModel->GetSpotLights();

	for (int i = 0; i < (int)SpotLights.size(); i++) {
		const SpotLight& l = SpotLights[i];
		m_lights[NumTotalLights + i] = {
			.Color = l.Color.ToGLM(),
			.LightType = LIGHT_TYPE_SPOT,
			.Direction = l.WorldDirection.ToGLM(),
			.AmbientIntensity = l.AmbientIntensity,
			.WorldPos = l.WorldPosition.ToGLM(),
			.DiffuseIntensity = l.DiffuseIntensity,
			.Atten_Constant = l.Attenuation.Constant,
			.Atten_Linear = l.Attenuation.Linear,
			.Atten_Exp = l.Attenuation.Exp,
			.Cutoff = cosf(ToRadian(l.Cutoff))
		};
	}

	if (NumTotalLights == 0) {
		printf("No lights found in the model, using default directional light\n");
		m_lights[0].Color = glm::vec3(1.0f);
		m_lights[0].LightType = LIGHT_TYPE_DIR;
		m_lights[0].Direction = glm::vec3(1.0f, -1.0f, 0.0f);
		m_lights[0].AmbientIntensity = 0.1f;
		m_lights[0].DiffuseIntensity = 1.0f;
	}
}


void PreBakedRenderer::LoadPBRTextures()
{
	m_vkCore.CreateTextureFromKTX("../../Content/textures/brdfLUT.ktx", m_brdfLUT);

	m_vkCore.CreateTextureFromKTX("../../Content/textures/piazza_bologni_1k_irradiance.ktx", m_irradianceMap);

	m_vkCore.CreateTextureFromKTX("../../Content/textures/piazza_bologni_1k_prefilter.ktx", m_envMap);
}



void PreBakedRenderer::CreateShaders()
{
	m_vs = CreateShaderModuleFromText(m_device, "../VulkanCore/Shaders/lighting.vert");

	m_fs = CreateShaderModuleFromText(m_device, "../VulkanCore/Shaders/lighting.frag");

	m_pbrFs = CreateShaderModuleFromText(m_device, "../VulkanCore/Shaders/lighting_pbr.frag");
}


void PreBakedRenderer::CreateWindowContext(WindowContext& WindowContext)
{
	CreateOffscreenImages(WindowContext);
	CreateShadowMaps(WindowContext);
	CreateUniformBuffers(WindowContext, 0);
	CreateDescriptorSets(WindowContext);
	m_toneMappingPipeline.AllocDescSets(WindowContext.m_toneMappingDescSets);
	m_toneMappingPipeline.UpdateDescriptorSets(WindowContext.m_toneMappingDescSets, WindowContext.m_offscreenImages);
	WindowContext.m_skybox.Init(m_vkCore, m_descPool, m_envMap, OffscreenColorFormat);
	CreateCommandBuffers(WindowContext);
	RecordCommandBuffers(WindowContext);	
}


void PreBakedRenderer::CreatePipelines()
{
	for (int i = 0; i < NUM_LIGHTING_MODES; i++) {
		m_pipelines[i].Init(m_vkCore, OffscreenColorFormat, m_descPool, m_bigTextureArray.GetDescSetLayout(),
			m_bigTextureArray.GetDescSet(), m_vs, m_fs, (LIGHTING_MODE)i);

		m_pbrPipelines[i].Init(m_vkCore, OffscreenColorFormat, m_descPool, m_bigTextureArray.GetDescSetLayout(),
			m_bigTextureArray.GetDescSet(), m_vs, m_pbrFs, (LIGHTING_MODE)i);
	}

	m_shadowProgram.Init(m_vkCore, m_descPool, m_pipelines[0].GetDescSetLayouts(), SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT);
    m_toneMappingPipeline.Init(m_vkCore, m_descPool);    
}


void PreBakedRenderer::CreateUniformBuffers(WindowContext& WindowContext, int MeshIndex)
{
	// VS uniform buffers (actually using SSBOs)
	size_t NumMeshes = m_pModel->GetNumMeshes();
	size_t UniformBufferSizeVS = LightingProgram::GetUniformBufferSizeVS(NumMeshes);

    int NumImages = WindowContext.GetNumImages();

	WindowContext.m_modelContext.m_uniformBuffersVS.resize(NumImages);

	for (int i = 0; i < NumImages; i++) {
		WindowContext.m_modelContext.m_uniformBuffersVS[i] = m_vkCore.CreateSSBO(UniformBufferSizeVS);
	}

	// FS uniform buffers
	size_t UniformBufferSizeFS = LightingProgram::GetUniformBufferSizeFS();
	WindowContext.m_modelContext.m_uniformBuffersFS = m_vkCore.CreateUniformBuffers(UniformBufferSizeFS);

	// Light uniform buffers
	size_t UniformBufferSizeLightTransforms = LightingProgram::GetUniformBufferSizeLightTransforms();
	WindowContext.m_uniformBuffersLightTransforms = m_vkCore.CreateUniformBuffers(UniformBufferSizeLightTransforms);
}


void PreBakedRenderer::CreateDescriptorSets(WindowContext& WindowContext)
{
	// We don't care which pipeline we use to create the desc sets
	m_pipelines[0].AllocDescSets(WindowContext.m_modelContext.m_descSets);
	m_pipelines[0].UpdateDescriptorSets(m_modelDescs[0], WindowContext.m_modelContext.m_descSets,
		WindowContext.m_modelContext.m_uniformBuffersVS,
		WindowContext.m_modelContext.m_uniformBuffersFS,
		WindowContext.m_uniformBuffersLightTransforms,
		WindowContext.m_shadowMaps,
		m_envMap,
		m_irradianceMap,
		m_brdfLUT);
}


void PreBakedRenderer::RecordCommandBuffers(WindowContext& WindowContext)
{
	// Bake the baseline mesh draw calls (No conditional post-process paths inside here anymore!)
	for (int LightMode = 0; LightMode < NUM_LIGHTING_MODES; LightMode++) {
		RecordCommandBuffersInternal(WindowContext, LightMode, false, WindowContext.m_lightPassCmdBufs[LightMode].m_cbs);
		RecordCommandBuffersInternal(WindowContext, LightMode, true, WindowContext.m_pbrLightPassCmdBufs[LightMode].m_cbs);
	}

	RecordShadowPassCommandBuffers(WindowContext);
    
	RecordToneMappingCommandBuffers(WindowContext);    

	RecordFallbackCopyCommandBuffers(WindowContext);

	RecordSwapChainColorToPresentCommandBuffers(WindowContext);
}


void PreBakedRenderer::RecordShadowPassCommandBuffers(WindowContext& WindowContext)
{
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();

    int NumImages = WindowContext.GetNumImages();

	for (int ImageIndex = 0; ImageIndex < NumImages; ImageIndex++) {

		for (int LightIndex = 0; LightIndex < MAX_NUM_LIGHTS; LightIndex++) {

			VkCommandBuffer& CmdBuf = WindowContext.m_shadowPassCmdBufs[ImageIndex][LightIndex];
			VulkanTexture& ShadowMap = WindowContext.m_shadowMaps[ImageIndex][LightIndex];

			BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

			VkImageLayout SrcDepthLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
			VkImageLayout DstDepthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
			ShadowMap.TransitionLayout(CmdBuf, SrcDepthLayout, DstDepthLayout);

			// Draw Geometry
			VkClearValue DepthValue = {
				.depthStencil = {.depth = 1.0f, .stencil = 0 }
			};

			VkExtent2D RenderExtent = { SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT };

			m_vkCore.BeginDynamicRendering(CmdBuf, NULL, NULL, ShadowMap.m_view, &DepthValue, &RenderExtent);

			m_shadowProgram.Bind(ImageIndex,
				CmdBuf,
				WindowContext.m_modelContext.m_descSets[ImageIndex],
				m_bigTextureArray.GetDescSet(), LightIndex);

			m_pModel->RecordCommandBufferIndirect(CmdBuf);
			vkCmdEndRendering(CmdBuf);

			ShadowMap.TransitionLayout(CmdBuf, SrcDepthLayout);
			VkResult res = vkEndCommandBuffer(CmdBuf);
			CHECK_VK_RESULT(res, "vkEndCommandBuffer\n");
		}
	}
}


void PreBakedRenderer::RecordCommandBuffersInternal(WindowContext& WindowContext, int LightingMode, bool IsPBR, std::vector<VkCommandBuffer>& CmdBufs)
{
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();

	for (uint i = 0; i < CmdBufs.size(); i++) {
		VkCommandBuffer& CmdBuf = CmdBufs[i];
		VulkanTexture& OffscreenColorImage = WindowContext.m_offscreenImages[i].m_color;
		VulkanTexture& OffscreenDepthImage = WindowContext.m_offscreenImages[i].m_depth;

		BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		VkImageLayout SrcColorLayout = VK_IMAGE_LAYOUT_UNDEFINED;

		OffscreenColorImage.TransitionLayout(CmdBuf, SrcColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

		// Depth handling (Remains untouched and safe from previous fixes)
		VkImageLayout SrcDepthLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		OffscreenDepthImage.TransitionLayout(CmdBuf, SrcDepthLayout, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

		// Draw Geometry
		BeginRendering(CmdBuf, OffscreenColorImage.m_view, OffscreenDepthImage.m_view, 
					   WindowContext.GetExtent());
		
		if (IsPBR) {
			m_pbrPipelines[LightingMode].Bind(i, CmdBuf, WindowContext.m_modelContext.m_descSets[i], m_baseTextureIndex);
		} else {
			m_pipelines[LightingMode].Bind(i, CmdBuf, WindowContext.m_modelContext.m_descSets[i], m_baseTextureIndex);
		}

		m_pModel->RecordCommandBufferIndirect(CmdBuf);

		WindowContext.m_skybox.RecordCommandBuffer(CmdBuf, i);

		vkCmdEndRendering(CmdBuf);

		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "vkEndCommandBuffer\n");
	}
}


void PreBakedRenderer::RecordFallbackCopyCommandBuffers(WindowContext& WindowContext)
{
	int NumImages = WindowContext.GetNumImages();
	WindowContext.m_fallbackCopyCmdBufs.resize(NumImages);
	m_vkCore.CreateCommandBuffers(NumImages, WindowContext.m_fallbackCopyCmdBufs.data());
	VkExtent2D Extent = WindowContext.GetExtent();

	for (int i = 0; i < NumImages; i++) {
		VkCommandBuffer CmdBuf = WindowContext.m_fallbackCopyCmdBufs[i];
		VulkanBaseImage& TargetImage = WindowContext.GetTargetImage(i);
		VulkanTexture& OffscreenImage = WindowContext.m_offscreenImages[i].m_color;

		BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		OffscreenImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

		TargetImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

		VkImageBlit BlitRegion{};
		BlitRegion.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		BlitRegion.srcOffsets[0] = { 0, 0, 0 };
		BlitRegion.srcOffsets[1] = { (i32)Extent.width, (i32)Extent.height, 1 };

		BlitRegion.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		BlitRegion.dstOffsets[0] = { 0, 0, 0 };
		BlitRegion.dstOffsets[1] = { (i32)Extent.width, (i32)Extent.height, 1 };

		vkCmdBlitImage(CmdBuf, OffscreenImage.m_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			TargetImage.m_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			1, &BlitRegion, VK_FILTER_LINEAR);

		TargetImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

		vkEndCommandBuffer(CmdBuf);
	}
}


void PreBakedRenderer::RecordToneMappingCommandBuffers(WindowContext& WindowContext)
{
	int NumImages = WindowContext.GetNumImages();
	WindowContext.m_toneMappingCmdBufs.resize(NumImages);
	m_vkCore.CreateCommandBuffers(NumImages, WindowContext.m_toneMappingCmdBufs.data());

	for (int i = 0; i < NumImages; i++) {
		VkCommandBuffer CmdBuf = WindowContext.m_toneMappingCmdBufs[i];
		VulkanBaseImage& TargetImage = WindowContext.GetTargetImage(i);
		VulkanTexture& OffscreenColorImage = WindowContext.m_offscreenImages[i].m_color;

		BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		OffscreenColorImage.TransitionLayout(CmdBuf,
											VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
											VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        TargetImage.TransitionLayout(CmdBuf, 
										VK_IMAGE_LAYOUT_UNDEFINED, 
										VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

		m_vkCore.BeginDynamicRendering(CmdBuf, TargetImage.m_view, NULL, NULL, NULL, 
									   &WindowContext.GetExtent());
        m_toneMappingPipeline.Bind(CmdBuf, WindowContext.m_toneMappingDescSets[i]);
		m_toneMappingPipeline.RecordCommandBuffer(CmdBuf);

        vkCmdEndRendering(CmdBuf);
			
		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "Failed to record tone mapping command buffer\n");
	}
}


void PreBakedRenderer::RecordSwapChainColorToPresentCommandBuffers(WindowContext& WindowContext)
{
    int NumImages = WindowContext.GetNumImages();
	WindowContext.m_swapChainColorToPresentCmdBufs.resize(NumImages);
	m_vkCore.CreateCommandBuffers(NumImages, WindowContext.m_swapChainColorToPresentCmdBufs.data());

    bool IsPanel = WindowContext.GetViewTarget() == VIEW_TARGET_IMGUI_PANEL;
    VkImageLayout TargetLayout = IsPanel ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

	for (int i = 0; i < NumImages; i++) {
		VkCommandBuffer CmdBuf = WindowContext.m_swapChainColorToPresentCmdBufs[i];
		VulkanBaseImage& TargetImage = WindowContext.GetTargetImage(i);

		BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		TargetImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, TargetLayout);

		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "Failed to record transition command buffer\n");
	}
}


void PreBakedRenderer::BeginRendering(VkCommandBuffer CmdBuf, VkImageView ImageView, VkImageView DepthView, const VkExtent2D& RenderExtent)
{
	VkClearValue ClearColor = {
		.color = {1.0f, 0.0f, 0.0f, 1.0f},
	};

	VkClearValue DepthValue = {
		.depthStencil = {.depth = 1.0f, .stencil = 0 }
	};

	m_vkCore.BeginDynamicRendering(CmdBuf, ImageView, &ClearColor, DepthView, &DepthValue, &RenderExtent);
}


void PreBakedRenderer::UpdateGUI(u32 ImageIndex)
{
	ImGuiIO& io = ImGui::GetIO();

	ImGui_ImplVulkan_NewFrame();
	ImGui_ImplGlfw_NewFrame();

	ImGui::NewFrame();

	ImGui::Begin("Vulkan Renderer", NULL, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Checkbox("Use PBR Shader", &m_isPBR);

	static const char* lightingModeNames[] = { "Unlit", "Normals", "Ambient", "Full" };
	for (int i = 0; i < NUM_LIGHTING_MODES; ++i) {
		ImGui::RadioButton(lightingModeNames[i], (int*)&m_lightingMode, i);
	}

	ImGui::DragFloat("Exposure", &m_exposure, 0.01f, 0.0f, 10.0f);
	ImGui::DragFloat("IBL Intensity", &m_iblIntensity, 0.01f, 0.0f, 5.0f);

	static const char* LightTypeNames[] = { "Directional", "Point", "Spot" };   // match your LIGHT_TYPE_* order

	int NumLights = m_pModel->GetNumLights();

	for (int i = 0; i < NumLights; i++) {
		LightSource& l = m_lights[i];

		ImGui::PushID(i);   // the same widget labels repeat for each light

		char Label[64];
		snprintf(Label, sizeof(Label), "Light %d (%s)", i, LightTypeNames[l.LightType]);

		if (ImGui::CollapsingHeader(Label)) {
			bool Enabled = l.Config.x > 0.0f;
			ImGui::Checkbox("Enabled", &Enabled);
			if (Enabled) {
				l.Config.x = 1.0f;
			} else {
				l.Config.x = 0.0f;
			}

			bool CastsShadows = l.Config.y > 0.0f;
			ImGui::Checkbox("Casts Shadows", &CastsShadows);
			if (CastsShadows) {
				l.Config.y = 1.0f;
			} else {
				l.Config.y = 0.0f;
			}

			ImGui::ColorEdit3("Color", &l.Color.x);
			ImGui::DragFloat("Ambient", &l.AmbientIntensity, 0.01f, 0.0f, 1.0f);
			ImGui::DragFloat("Diffuse", &l.DiffuseIntensity, 0.01f, 0.0f, 100.0f);

			float Bias = l.Config.z;
			ImGui::DragFloat("Shadow Bias", &Bias, 0.0001f, 0.0f, 0.01f);
			l.Config.z = Bias;

			float FilterSize = l.Config.w;
			ImGui::DragFloat("Shadow Filter Size", &FilterSize, 0.1f, 0.0f, 10.0f);
			l.Config.w = FilterSize;

			if (l.LightType != LIGHT_TYPE_DIR) {
				ImGui::DragFloat3("Position", &l.WorldPos.x, 0.05f);
				ImGui::DragFloat("Atten Constant", &l.Atten_Constant, 0.01f, 0.0f, 10.0f);
				ImGui::DragFloat("Atten Linear", &l.Atten_Linear, 0.01f, 0.0f, 10.0f);
				ImGui::DragFloat("Atten Exp", &l.Atten_Exp, 0.01f, 0.0f, 10.0f);
			}

			if (l.LightType != LIGHT_TYPE_POINT) {
				vec3 LightDir(-l.Direction.x, -l.Direction.y, l.Direction.z);
				ImGui::gizmo3D("##Dir1", LightDir, 200.0f, imguiGizmo::modeDirection);
				l.Direction = glm::vec3(-LightDir.x, -LightDir.y, LightDir.z);
			}

			if (l.LightType == LIGHT_TYPE_SPOT) {
				// Cutoff is stored as a cosine; edit it in degrees
				float AngleDeg = glm::degrees(acosf(l.Cutoff));
				if (ImGui::DragFloat("Cone Angle", &AngleDeg, 0.1f, 1.0f, 89.0f)) {
					l.Cutoff = cosf(glm::radians(AngleDeg));
				}
			}
		}

		ImGui::PopID();
	}
  
    ImGui::Checkbox("Enable Tone Mapping", &m_enableToneMapping);
	ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);

	ImGui::End();

    m_hoveredPanelId = NO_PANEL_ID;

    for (int i = 0; i < (int)m_panels.size(); i++) {
        ImVec2 PanelSize = ImVec2((float)m_panelExtents[i].width, (float)m_panelExtents[i].height);
        std::string PanelTitle = "Panel Window " + std::to_string(i + 1);
		ImGui::Begin(PanelTitle.c_str(), NULL, ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::Image((ImTextureID)m_panels[i].m_imGUITextureIDs[ImageIndex], PanelSize);
		if (ImGui::IsItemHovered()) {
			m_hoveredPanelId = i;  // input goes to the panel camera while the image is hovered
		}
		ImGui::End();
	}

	ImGui::Render();
}


void PreBakedRenderer::UpdateUniformBuffers(WindowContext& WindowContext, int ImageIndex)
{
	glm::mat4 World = glm::mat4(1.0f);

	glm::mat4 VP = WindowContext.m_gameCamera.GetVPMatrix();

	int NumLights = m_pModel->GetNumLights();

	if (NumLights == 0) {
		NumLights = 1; // Single default directional light
	}

	LightingProgram::UpdateUniformBuffers(m_device,
		WindowContext.m_gameCamera.GetPosition(),
		VP,
		World,
		WindowContext.m_gameCamera.GetPersProjInfo(),
		m_pModel->GetTransformations(),
		NumLights,
		m_lights,
		WindowContext.m_modelContext.m_uniformBuffersVS[ImageIndex],
		WindowContext.m_modelContext.m_uniformBuffersFS[ImageIndex],
		WindowContext.m_uniformBuffersLightTransforms[ImageIndex],
		SHADOW_MAP_WIDTH,
		SHADOW_MAP_HEIGHT,
		m_exposure,
		m_iblIntensity);

	glm::mat4 VPNoTranslate = WindowContext.m_gameCamera.GetVPMatrixNoTranslate();

	WindowContext.m_skybox.Update(ImageIndex, VPNoTranslate, m_exposure);
}

}