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

#define NAME_OF_THE_GAME "Pong"


VkFormat OffscreenColorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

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

	m_imGUIRenderer.Destroy();

	for (MeshCmdBufs& v : m_lightPassCmdBufs) {
		m_vkCore.FreeCommandBuffers((u32)v.m_cbs.size(), v.m_cbs.data());
	}

	for (MeshCmdBufs& v : m_pbrLightPassCmdBufs) {
		m_vkCore.FreeCommandBuffers((u32)v.m_cbs.size(), v.m_cbs.data());
	}

	m_skybox.Destroy();

	for (std::vector<VkCommandBuffer>& v : m_shadowPassCmdBufs) {
		m_vkCore.FreeCommandBuffers((u32)v.size(), v.data());
	}

    for (VkCommandBuffer& cb : m_swapChainColorToPresentCmdBufs) {
        m_vkCore.FreeCommandBuffers(1, &cb);
    }

	m_modelContext.Destroy(m_device);

	vkDestroyShaderModule(m_device, m_vs, NULL);
	vkDestroyShaderModule(m_device, m_fs, NULL);
	vkDestroyShaderModule(m_device, m_pbrFs, NULL);

	for (OgldevVK::LightingProgram& p : m_pipelines) {
		p.Destroy();
	}

	for (OgldevVK::LightingProgram& p : m_pbrPipelines) {
		p.Destroy();
	}

	m_shadowProgram.Destroy();
    m_toneMappingPipeline.Destroy();    

	for (int i = 0; i < (int)m_offscreenImages.size(); i++) {
		m_offscreenImages[i].Destroy(m_device);
	}

	for (int Image = 0; Image < (int)m_shadowMaps.size(); Image++) {
		for (int Light = 0; Light < (int)m_shadowMaps[Image].size(); Light++) {
			m_shadowMaps[Image][Light].Destroy(m_device);
		}
	}

	for (OgldevVK::BufferAndMemory& ub : m_uniformBuffersLightTransforms) {
		ub.Destroy(m_device);
	}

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
	m_pWindow = OgldevVK::glfw_vulkan_init(m_windowSize[0].m_width, m_windowSize[0].m_height, m_appName.c_str());

	if (m_windowSize[1].m_width > 0 && m_windowSize[1].m_height > 0) {
        std::string Title2 = m_appName + " (2)";
		m_pWindow2 = OgldevVK::glfw_vulkan_create_window(m_windowSize[1].m_width, m_windowSize[1].m_height, Title2.c_str());
	}

	m_vkCore.Init(m_appName.c_str(), m_pWindow, (OgldevVK::InitFlags)(OgldevVK::OGLDEV_VK_INIT_COMPUTE_ENABLED));

	if (m_pWindow2) {
		m_pVulkanWindow2 = m_vkCore.AddWindow(m_pWindow2);
		printf("Secondary window added, swap chain format: %d\n", (int)m_pVulkanWindow2->GetSwapChainFormat());
		printf("Secondary window swap chain extent: %d x %d\n", m_pVulkanWindow2->GetSwapChainExtent().width,
			   m_pVulkanWindow2->GetSwapChainExtent().height);
		printf("Secondary window num images: %d\n", m_pVulkanWindow2->GetNumImages());
	}

	m_device = m_vkCore.GetDevice();
	m_numImages = m_vkCore.GetNumImages();
	m_pQueue = m_vkCore.GetQueue();
	LoadPBRTextures();
	CreateShaders();
	CreateDescriptorPool();
	InitBigTextureArray();
	CreateOffscreenImages();
	CreateShadowMaps();
	CreatePipelines();
	CreateMesh(AssetPath);
	m_skybox.Init(m_vkCore, m_descPool, m_envMap, OffscreenColorFormat);
	CreateCommandBuffers();
	RecordCommandBuffers();
	InitDefaultCamera();
	InitCameraFromModel();

    // The object is ready to receive callbacks
	OgldevVK::glfw_vulkan_set_callbacks(m_pWindow, this);

	if (m_pWindow2) {
        OgldevVK::glfw_vulkan_set_callbacks(m_pWindow2, this);
    }

	m_imGUIRenderer.Init(&m_vkCore);
}


void PreBakedRenderer::RenderScene()
{
	u32 ImageIndex = m_pQueue->AcquireNextImage();

	UpdateUniformBuffers(ImageIndex);

	std::vector<VkCommandBuffer> SubmissionCmdBufs;

	int NumActiveLights = m_modelContext.m_pModel->GetNumLights();

	for (int LightIndex = 0; LightIndex < NumActiveLights; LightIndex++) {
		SubmissionCmdBufs.push_back(m_shadowPassCmdBufs[ImageIndex][LightIndex]);
	}

	SubmissionCmdBufs.push_back(m_isPBR ? m_pbrLightPassCmdBufs[m_lightingMode].m_cbs[ImageIndex] :
		                                  m_lightPassCmdBufs[m_lightingMode].m_cbs[ImageIndex]);

    if (m_enableToneMapping) {
	    SubmissionCmdBufs.push_back(m_toneMappingCmdBufs[ImageIndex]);
	} else {
  	    SubmissionCmdBufs.push_back(m_fallbackCopyCmdBufs[ImageIndex]);
    }

	if (m_showGui) {
		UpdateGUI();
		VkCommandBuffer ImGUICmdBuf = m_imGUIRenderer.PrepareCommandBuffer(ImageIndex);
		SubmissionCmdBufs.push_back(ImGUICmdBuf);
	} else {
		SubmissionCmdBufs.push_back(m_swapChainColorToPresentCmdBufs[ImageIndex]);
	}

	m_pQueue->SubmitAsync(SubmissionCmdBufs);
	m_pQueue->Present(ImageIndex);

    if (m_pWindow2) {
        OgldevVK::VulkanQueue* pQueue2 = m_pVulkanWindow2->GetQueue();
		u32 ImageIndex = pQueue2->AcquireNextImage();
        VkCommandBuffer CmdBuf = m_secondaryWindowCmdBufs[ImageIndex];
		pQueue2->SubmitAsync({ CmdBuf });
        pQueue2->Present(ImageIndex);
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
		}
		break;

	case GLFW_KEY_ESCAPE:
	case GLFW_KEY_Q:
		if (Press) {
			glfwSetWindowShouldClose(pWindow, GLFW_TRUE);
		}
		break;

	case GLFW_KEY_C:
		m_pGameCamera->Print();
		break;

	default:
		Handled = false;
	}

	if (!Handled) {
		Handled = GLFWCameraHandler(m_pGameCamera->m_movement, Key, Action, Mods);

		if (!Handled && m_pGameCallbacks) {
			m_pGameCallbacks->OnKey(Key, Scancode, Action, Mods);
		}
	}
}


void PreBakedRenderer::MouseMove(GLFWwindow* pWindow, double x, double y)
{
	m_pGameCamera->SetMousePos((float)x, (float)y);
}


void PreBakedRenderer::MouseButton(GLFWwindow* pWindow, int Button, int Action, int Mods)
{
	if (m_showGui && IsMouseControlledByImGUI()) {
		return;
	}

	m_pGameCamera->HandleMouseButton(Button, Action, Mods);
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
		m_pGameCamera->Update(dt);
		RenderScene();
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


void PreBakedRenderer::InitDefaultCamera()
{
	glm::vec3 DefaultPos(0.0f, 0.0f, -5.0f);
	glm::vec3 DefaultTarget(0.0f, 0.0f, 1.0f);
	glm::vec3 DefaultUp(0.0f, 1.0f, 0.0f);
	PersProjInfo DefaultPersProj;
	DefaultPersProj.Width = (float)m_windowSize[0].m_width;
	DefaultPersProj.Height = (float)m_windowSize[0].m_height;
	DefaultPersProj.FOV = 45.0f;
	DefaultPersProj.zNear = 0.1f;
	DefaultPersProj.zFar = 1000.0f;
	m_defaultCameraPers.Init(DefaultPos, DefaultTarget, DefaultUp, DefaultPersProj);
}


void PreBakedRenderer::InitCameraFromModel()
{
	if (m_modelContext.m_pModel->GetCameras().size() == 0) {
		printf("No cameras found in the model, using default camera\n");
		m_pGameCamera = &m_defaultCameraPers;
	} else {
		m_pGameCamera = (GLMCameraFirstPerson*)&m_modelContext.m_pModel->GetCameras()[0];
	}
}


void PreBakedRenderer::CreateCommandBuffers()
{
	m_lightPassCmdBufs.resize(OgldevVK::NUM_LIGHTING_MODES);

	for (MeshCmdBufs& v : m_lightPassCmdBufs) {
		v.m_cbs.resize(m_numImages);
		m_vkCore.CreateCommandBuffers(m_numImages, v.m_cbs.data());
	}

	m_pbrLightPassCmdBufs.resize(OgldevVK::NUM_LIGHTING_MODES);

	for (MeshCmdBufs& v : m_pbrLightPassCmdBufs) {
		v.m_cbs.resize(m_numImages);
		m_vkCore.CreateCommandBuffers(m_numImages, v.m_cbs.data());
	}

	m_shadowPassCmdBufs.resize(m_numImages);

	for (std::vector<VkCommandBuffer>& v : m_shadowPassCmdBufs) {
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
	u32 StorageImageCount = m_numImages;
	u32 MaxSets = (m_numImages * (OgldevVK::NUM_LIGHTING_MODES + 1)) +
		m_numImages + // +1 for the global texture array descriptor set
		m_numImages; // +1 for the skybox descriptor set

	m_descPool = m_vkCore.CreateDescPool(TextureCount, UniformBufferCount, StorageBufferCount, StorageImageCount, MaxSets);
}


void PreBakedRenderer::InitBigTextureArray()
{
	m_bigTextureArray.Init(m_vkCore.GetDevice(), m_descPool, MAX_TEXTURES, BIG_TEXTURE_ARRAY_BINDING);
}


void PreBakedRenderer::CreateOffscreenImages()
{
	m_offscreenImages.resize(m_numImages);

	VkExtent2D SwapChainExtent = m_vkCore.GetSwapChainExtent();
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();
	VkImageUsageFlags ColorUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
		VK_IMAGE_USAGE_SAMPLED_BIT |
		VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	VkImageUsageFlags DepthUsage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

	for (int i = 0; i < (int)m_offscreenImages.size(); i++) {
		m_vkCore.CreateTexture(m_offscreenImages[i].m_color, SwapChainExtent.width, SwapChainExtent.height,
			ColorUsage, OffscreenColorFormat, false);

		m_vkCore.CreateTexture(m_offscreenImages[i].m_depth, SwapChainExtent.width, SwapChainExtent.height,
			DepthUsage, DepthFormat, false);

	}
}


void PreBakedRenderer::CreateShadowMaps()
{
	m_vkCore.CreateCommandBuffers(1, &m_utilCmdBuf);

	m_shadowMaps.resize(m_numImages);

	VkImageUsageFlags DepthUsage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();

	for (int Image = 0; Image < m_numImages; Image++) {
		m_shadowMaps[Image].resize(MAX_NUM_LIGHTS);
		for (int l = 0; l < MAX_NUM_LIGHTS; l++) {
			m_vkCore.CreateTexture(m_shadowMaps[Image][l], SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT,
				DepthUsage, DepthFormat, false);
			OgldevVK::BeginCommandBuffer(m_utilCmdBuf, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

			VkClearValue DepthValue = {
				.depthStencil = {.depth = 1.0f, .stencil = 0 }
			};

			VkExtent2D RenderExtent = { SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT };

			m_vkCore.BeginDynamicRendering(m_utilCmdBuf, NULL, NULL,
				m_shadowMaps[Image][l].m_view, &DepthValue, &RenderExtent);
			vkCmdEndRendering(m_utilCmdBuf);
			m_shadowMaps[Image][l].TransitionLayout(m_utilCmdBuf, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
			vkEndCommandBuffer(m_utilCmdBuf);
			m_pQueue->SubmitSync(m_utilCmdBuf);
			m_pQueue->WaitIdle();
		}
	}
}


void PreBakedRenderer::CreateMesh(const std::string& AssetPath)
{
	m_modelContext.m_pModel = new OgldevVK::VkModel();

	// We don't really need a vector here, but we need to pass a vector to the CreateTextureArray function
	std::vector<OgldevVK::ModelDesc> ModelDescs(1);

	m_modelContext.m_pModel->Init(&m_vkCore, true, false);
	ModelLoadFlags Flags;
	Flags.ConvertToLeftHanded = true;
	m_modelContext.m_pModel->LoadAssimpModel(AssetPath, Flags);
	CreateUniformBuffers(0);
	CreateDescriptorSets(0, ModelDescs[0]);

	m_toneMappingPipeline.AllocDescSets(m_toneMappingDescSets);
    m_toneMappingPipeline.UpdateDescriptorSets(m_toneMappingDescSets, m_offscreenImages);

	m_bigTextureArray.CreateTextureArray(ModelDescs);

	LoadLightsFromModel();
}


void PreBakedRenderer::LoadLightsFromModel()
{
	int NumTotalLights = 0;

	const std::vector<DirectionalLight>& DirLights = m_modelContext.m_pModel->GetDirLights();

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

	const std::vector<PointLight>& PointLights = m_modelContext.m_pModel->GetPointLights();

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

	const std::vector<SpotLight>& SpotLights = m_modelContext.m_pModel->GetSpotLights();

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
	m_vs = OgldevVK::CreateShaderModuleFromText(m_device, "../VulkanCore/Shaders/lighting.vert");

	m_fs = OgldevVK::CreateShaderModuleFromText(m_device, "../VulkanCore/Shaders/lighting.frag");

	m_pbrFs = OgldevVK::CreateShaderModuleFromText(m_device, "../VulkanCore/Shaders/lighting_pbr.frag");
}


void PreBakedRenderer::CreatePipelines()
{
	for (int i = 0; i < OgldevVK::NUM_LIGHTING_MODES; i++) {
		m_pipelines[i].Init(m_vkCore, OffscreenColorFormat, m_descPool, m_bigTextureArray.GetDescSetLayout(),
			m_bigTextureArray.GetDescSet(), m_vs, m_fs, (OgldevVK::LIGHTING_MODE)i);

		m_pbrPipelines[i].Init(m_vkCore, OffscreenColorFormat, m_descPool, m_bigTextureArray.GetDescSetLayout(),
			m_bigTextureArray.GetDescSet(), m_vs, m_pbrFs, (OgldevVK::LIGHTING_MODE)i);
	}

	m_shadowProgram.Init(m_vkCore, m_descPool, m_pipelines[0].GetDescSetLayouts(), SHADOW_MAP_WIDTH, SHADOW_MAP_HEIGHT);
    m_toneMappingPipeline.Init(m_vkCore, m_descPool);    
}


void PreBakedRenderer::CreateUniformBuffers(int MeshIndex)
{
	// VS uniform buffers (actually using SSBOs)
	size_t NumMeshes = m_modelContext.m_pModel->GetNumMeshes();
	size_t UniformBufferSizeVS = OgldevVK::LightingProgram::GetUniformBufferSizeVS(NumMeshes);

	m_modelContext.m_uniformBuffersVS.resize(m_numImages);

	for (int i = 0; i < m_numImages; i++) {
		m_modelContext.m_uniformBuffersVS[i] = m_vkCore.CreateSSBO(UniformBufferSizeVS);
	}

	// FS uniform buffers
	size_t UniformBufferSizeFS = OgldevVK::LightingProgram::GetUniformBufferSizeFS();
	m_modelContext.m_uniformBuffersFS = m_vkCore.CreateUniformBuffers(UniformBufferSizeFS);

	// Light uniform buffers
	size_t UniformBufferSizeLightTransforms = OgldevVK::LightingProgram::GetUniformBufferSizeLightTransforms();
	m_uniformBuffersLightTransforms = m_vkCore.CreateUniformBuffers(UniformBufferSizeLightTransforms);
}


void PreBakedRenderer::CreateDescriptorSets(int MeshIndex, OgldevVK::ModelDesc& md)
{
	m_modelContext.m_pModel->UpdateModelDesc(md, true);

	// We don't care which pipeline we use to create the desc sets
	m_pipelines[0].AllocDescSets(m_modelContext.m_descSets);
	m_pipelines[0].UpdateDescriptorSets(md, m_modelContext.m_descSets,
		m_modelContext.m_uniformBuffersVS,
		m_modelContext.m_uniformBuffersFS,
		m_uniformBuffersLightTransforms,
		m_shadowMaps,
		m_envMap,
		m_irradianceMap,
		m_brdfLUT);
}


void PreBakedRenderer::RecordCommandBuffers()
{
	// Bake the baseline mesh draw calls (No conditional post-process paths inside here anymore!)
	for (int LightMode = 0; LightMode < OgldevVK::NUM_LIGHTING_MODES; LightMode++) {
		RecordCommandBuffersInternal(LightMode, false, m_lightPassCmdBufs[LightMode].m_cbs);
		RecordCommandBuffersInternal(LightMode, true, m_pbrLightPassCmdBufs[LightMode].m_cbs);
	}

	RecordShadowPassCommandBuffers();
    
	RecordToneMappingCommandBuffers();    

	RecordFallbackCopyCommandBuffers();

	RecordSwapChainColorToPresentCommandBuffers();
    
	if (m_pWindow2) {
		RecordSecondaryWindowCommandBuffers();
	}
}


void PreBakedRenderer::RecordShadowPassCommandBuffers()
{
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();

	for (uint ImageIndex = 0; ImageIndex < (uint)m_numImages; ImageIndex++) {

		for (uint LightIndex = 0; LightIndex < MAX_NUM_LIGHTS; LightIndex++) {

			VkCommandBuffer& CmdBuf = m_shadowPassCmdBufs[ImageIndex][LightIndex];
			OgldevVK::VulkanTexture& ShadowMap = m_shadowMaps[ImageIndex][LightIndex];

			OgldevVK::BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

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
				m_modelContext.m_descSets[ImageIndex],
				m_bigTextureArray.GetDescSet(), LightIndex);

			m_modelContext.m_pModel->RecordCommandBufferIndirect(CmdBuf);
			vkCmdEndRendering(CmdBuf);

			ShadowMap.TransitionLayout(CmdBuf, SrcDepthLayout);
			VkResult res = vkEndCommandBuffer(CmdBuf);
			CHECK_VK_RESULT(res, "vkEndCommandBuffer\n");
		}
	}
}


void PreBakedRenderer::RecordCommandBuffersInternal(int LightingMode, bool IsPBR, std::vector<VkCommandBuffer>& CmdBufs)
{
	VkFormat DepthFormat = m_vkCore.GetDepthFormat();

	for (uint i = 0; i < CmdBufs.size(); i++) {
		VkCommandBuffer& CmdBuf = CmdBufs[i];
		OgldevVK::VulkanTexture& OffscreenColorImage = m_offscreenImages[i].m_color;
		OgldevVK::VulkanTexture& OffscreenDepthImage = m_offscreenImages[i].m_depth;

		OgldevVK::BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		VkImageLayout SrcColorLayout = VK_IMAGE_LAYOUT_UNDEFINED;

		OffscreenColorImage.TransitionLayout(CmdBuf, SrcColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

		// Depth handling (Remains untouched and safe from previous fixes)
		VkImageLayout SrcDepthLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		OffscreenDepthImage.TransitionLayout(CmdBuf, SrcDepthLayout, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

		// Draw Geometry
		BeginRendering(CmdBuf, OffscreenColorImage.m_view, OffscreenDepthImage.m_view);
		if (IsPBR) {
			m_pbrPipelines[LightingMode].Bind(i, CmdBuf, m_modelContext.m_descSets[i], m_modelContext.m_baseTextureIndex);
		} else {
			m_pipelines[LightingMode].Bind(i, CmdBuf, m_modelContext.m_descSets[i], m_modelContext.m_baseTextureIndex);
		}
		m_modelContext.m_pModel->RecordCommandBufferIndirect(CmdBuf);

		m_skybox.RecordCommandBuffer(CmdBuf, i);

		vkCmdEndRendering(CmdBuf);

		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "vkEndCommandBuffer\n");
	}
}


void PreBakedRenderer::RecordFallbackCopyCommandBuffers()
{
	m_fallbackCopyCmdBufs.resize(m_numImages);
	m_vkCore.CreateCommandBuffers(m_numImages, m_fallbackCopyCmdBufs.data());
	VkExtent2D SwapChainExtent = m_vkCore.GetSwapChainExtent();

	for (int i = 0; i < (int)m_numImages; i++) {
		VkCommandBuffer CmdBuf = m_fallbackCopyCmdBufs[i];
		OgldevVK::VulkanBaseImage& SwapChainImage = m_vkCore.GetSwapChainImage(i);
		OgldevVK::VulkanTexture& OffscreenImage = m_offscreenImages[i].m_color;

		OgldevVK::BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		OffscreenImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

		SwapChainImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

		VkImageBlit BlitRegion{};
		BlitRegion.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		BlitRegion.srcOffsets[0] = { 0, 0, 0 };
		BlitRegion.srcOffsets[1] = { (i32)SwapChainExtent.width, (i32)SwapChainExtent.height, 1 };

		BlitRegion.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		BlitRegion.dstOffsets[0] = { 0, 0, 0 };
		BlitRegion.dstOffsets[1] = { (i32)SwapChainExtent.width, (i32)SwapChainExtent.height, 1 };

		vkCmdBlitImage(CmdBuf, OffscreenImage.m_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			SwapChainImage.m_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			1, &BlitRegion, VK_FILTER_LINEAR);

		SwapChainImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

		vkEndCommandBuffer(CmdBuf);
	}
}


void PreBakedRenderer::RecordToneMappingCommandBuffers()
{
	m_toneMappingCmdBufs.resize(m_numImages);
	m_vkCore.CreateCommandBuffers(m_numImages, m_toneMappingCmdBufs.data());

	for (int i = 0; i < m_numImages; i++) {
		VkCommandBuffer CmdBuf = m_toneMappingCmdBufs[i];
		OgldevVK::VulkanBaseImage& SwapChainImage = m_vkCore.GetSwapChainImage(i);
		OgldevVK::VulkanTexture& OffscreenColorImage = m_offscreenImages[i].m_color;

		OgldevVK::BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		OffscreenColorImage.TransitionLayout(CmdBuf,
											VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
											VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        SwapChainImage.TransitionLayout(CmdBuf, 
										VK_IMAGE_LAYOUT_UNDEFINED, 
										VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

		m_vkCore.BeginDynamicRenderingSwapChain(CmdBuf, i, NULL, NULL);
        m_toneMappingPipeline.Bind(CmdBuf, m_toneMappingDescSets[i]);
		m_toneMappingPipeline.RecordCommandBuffer(CmdBuf);

        vkCmdEndRendering(CmdBuf);
			
		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "Failed to record tone mapping command buffer\n");
	}
}


void PreBakedRenderer::RecordSwapChainColorToPresentCommandBuffers()
{
	m_swapChainColorToPresentCmdBufs.resize(m_numImages);
	m_vkCore.CreateCommandBuffers(m_numImages, m_swapChainColorToPresentCmdBufs.data());

	for (int i = 0; i < m_numImages; i++) {
		VkCommandBuffer CmdBuf = m_swapChainColorToPresentCmdBufs[i];
		OgldevVK::VulkanBaseImage& SwapChainImage = m_vkCore.GetSwapChainImage(i);

		OgldevVK::BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		SwapChainImage.TransitionLayout(CmdBuf,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "Failed to record transition command buffer\n");
	}
}


void PreBakedRenderer::RecordSecondaryWindowCommandBuffers()
{
    assert(m_pVulkanWindow2);
	int NumImages = m_pVulkanWindow2->GetNumImages();
	m_secondaryWindowCmdBufs.resize(NumImages);
	m_vkCore.CreateCommandBuffers(NumImages, m_secondaryWindowCmdBufs.data());
    
	VkClearColorValue ClearColor = { 1.0f, 0.0f, 0.0f, 0.0f };

	VkImageSubresourceRange ImageRange = {
		.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
		.baseMipLevel = 0,
		.levelCount = 1,
		.baseArrayLayer = 0,
		.layerCount = 1
	};


	for (int i = 0; i < NumImages; i++) {
		VkCommandBuffer CmdBuf = m_secondaryWindowCmdBufs[i];
		OgldevVK::VulkanBaseImage& SwapChainImage = m_pVulkanWindow2->GetSwapChainImage(i);

		OgldevVK::BeginCommandBuffer(CmdBuf, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);

		SwapChainImage.TransitionLayout(CmdBuf,
            VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

        vkCmdClearColorImage(CmdBuf, SwapChainImage.m_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
							 &ClearColor, 1, &ImageRange);

        SwapChainImage.TransitionLayout(CmdBuf, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

		VkResult res = vkEndCommandBuffer(CmdBuf);
		CHECK_VK_RESULT(res, "Failed to record transition command buffer\n");
	}
}


void PreBakedRenderer::BeginRendering(VkCommandBuffer CmdBuf, VkImageView ImageView, VkImageView DepthView)
{
	VkClearValue ClearColor = {
		.color = {1.0f, 0.0f, 0.0f, 1.0f},
	};

	VkClearValue DepthValue = {
		.depthStencil = {.depth = 1.0f, .stencil = 0 }
	};

	m_vkCore.BeginDynamicRendering(CmdBuf, ImageView, &ClearColor, DepthView, &DepthValue);
}


void PreBakedRenderer::UpdateGUI()
{
	ImGuiIO& io = ImGui::GetIO();

	ImGui_ImplVulkan_NewFrame();
	ImGui_ImplGlfw_NewFrame();

	ImGui::NewFrame();

	ImGui::Begin("Vulkan Renderer", NULL, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Checkbox("Use PBR Shader", &m_isPBR);

	static const char* lightingModeNames[] = { "Unlit", "Normals", "Ambient", "Full" };
	for (int i = 0; i < OgldevVK::NUM_LIGHTING_MODES; ++i) {
		ImGui::RadioButton(lightingModeNames[i], (int*)&m_lightingMode, i);
	}

	ImGui::DragFloat("Exposure", &m_exposure, 0.01f, 0.0f, 10.0f);
	ImGui::DragFloat("IBL Intensity", &m_iblIntensity, 0.01f, 0.0f, 5.0f);

	static const char* LightTypeNames[] = { "Directional", "Point", "Spot" };   // match your LIGHT_TYPE_* order

	int NumLights = m_modelContext.m_pModel->GetNumLights();

	for (int i = 0; i < NumLights; i++) {
		OgldevVK::LightSource& l = m_lights[i];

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

	ImGui::Render();
}


void PreBakedRenderer::UpdateUniformBuffers(int ImageIndex)
{
	glm::mat4 World = glm::mat4(1.0f);

	glm::mat4 VP = m_pGameCamera->GetVPMatrix();

	int NumLights = m_modelContext.m_pModel->GetNumLights();

	if (NumLights == 0) {
		NumLights = 1; // Single default directional light
	}

	OgldevVK::LightingProgram::UpdateUniformBuffers(m_device,
		m_pGameCamera->GetPosition(),
		VP,
		World,
		m_pGameCamera->GetPersProjInfo(),
		m_modelContext.m_pModel->GetTransformations(),
		NumLights,
		m_lights,
		m_modelContext.m_uniformBuffersVS[ImageIndex],
		m_modelContext.m_uniformBuffersFS[ImageIndex],
		m_uniformBuffersLightTransforms[ImageIndex],
		SHADOW_MAP_WIDTH,
		SHADOW_MAP_HEIGHT,
		m_exposure,
		m_iblIntensity);

	glm::mat4 VPNoTranslate = m_pGameCamera->GetVPMatrixNoTranslate();

	m_skybox.Update(ImageIndex, VPNoTranslate, m_exposure);
}

}