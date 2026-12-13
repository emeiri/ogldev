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

#pragma once

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"
#include "imGuIZMOquat.h"

#include "ogldev_vulkan_core.h"
#include "ogldev_vulkan_imgui.h"
#include "ogldev_vulkan_glfw.h"
#include "ogldev_vulkan_big_texture_array.h"
#include "ogldev_vulkan_model.h"
#include "ogldev_vulkan_skybox_hdr.h"
#include "ogldev_glm_camera.h"
#include "Pipelines/ogldev_vulkan_lighting_pipeline.h"
#include "Pipelines/ogldev_vulkan_shadow_pipeline.h"
#include "Pipelines/ogldev_vulkan_tone_mapping_pipeline.h"

namespace OgldevVK {

enum VIEW_TARGET {
	VIEW_TARGET_WINDOW,       // a window's swapchain
	VIEW_TARGET_IMGUI_PANEL   // m_viewImages, sampled by ImGui (Tutorial36)
};


struct ModelContext {
	std::vector<VkDescriptorSet> m_descSets;
	std::vector<BufferAndMemory> m_uniformBuffersVS;
	std::vector<BufferAndMemory> m_uniformBuffersFS;

	void Destroy(VkDevice Device)
	{
		for (BufferAndMemory& ub : m_uniformBuffersVS) {
			ub.Destroy(Device);
		}

		for (BufferAndMemory& ub : m_uniformBuffersFS) {
			ub.Destroy(Device);
		}
	}
};


struct MeshCmdBufs {
	std::vector<VkCommandBuffer> m_cbs; // Size: m_numImages
};


class WindowContext {

public:

	void Init(VulkanCore& vkCore, VIEW_TARGET ViewTarget, VulkanWindow* pVulkanWindow, const VkExtent2D& Extent);

	void RegisterWithImGui();

	void Destroy(VulkanCore& vkCore);

    const VkExtent2D& GetExtent() const { 
        if (m_viewTarget == VIEW_TARGET_IMGUI_PANEL) {
            return m_extent;
		} else {
			return m_pVulkanWindow->GetSwapChainExtent();
        }
    }

    int GetNumImages() const { return m_pVulkanWindow->GetNumImages(); }

    VulkanBaseImage& GetTargetImage(int Index) {
        if (m_viewTarget == VIEW_TARGET_IMGUI_PANEL) {
            return m_viewImages[Index];
        } else {
            return m_pVulkanWindow->GetSwapChainImage(Index);
        }
	}

    VIEW_TARGET GetViewTarget() const { return m_viewTarget; }

    VulkanWindow* m_pVulkanWindow = NULL;
	std::vector<OffscreenImage> m_offscreenImages;
    std::vector<VulkanTexture> m_viewImages;		// panel images, sampled by ImGui (Tutorial36)
    std::vector<VkDescriptorSet> m_imGUITextureIDs;	// panel descriptor sets, one per panel image (Tutorial36)
    VkSampler m_panelSampler = VK_NULL_HANDLE;	    // panel sampler, used to sample the panel images (Tutorial36)
	std::vector< std::vector<VulkanTexture > > m_shadowMaps;
	std::vector<BufferAndMemory> m_uniformBuffersLightTransforms;
	ModelContext m_modelContext;
	std::vector<VkDescriptorSet> m_toneMappingDescSets;
	std::vector<MeshCmdBufs> m_lightPassCmdBufs;	// dim: lighting modes
	std::vector<MeshCmdBufs> m_pbrLightPassCmdBufs;	// dim: lighting modes
	std::vector< std::vector<VkCommandBuffer> > m_shadowPassCmdBufs; // outer dim: m_numImages, inner dim: MAX_NUM_LIGHTS
	std::vector<VkCommandBuffer> m_swapChainColorToPresentCmdBufs;
	std::vector<VkCommandBuffer> m_toneMappingCmdBufs;
	std::vector<VkCommandBuffer> m_fallbackCopyCmdBufs;
	SkyboxHDR m_skybox;
	GLMCameraFirstPerson m_gameCamera;

private:

    VIEW_TARGET m_viewTarget = VIEW_TARGET_WINDOW;
    VkExtent2D m_extent = { 0, 0 };
};


class GameCallbacks {

public:

	virtual void UpdateGameState(float DeltaTime) {}

	virtual void OnKey(int Key, int Scancode, int Action, int Mods) {}

	virtual void OnMouseMove(double x, double y) {}

	virtual void OnMouseButton(int Button, int Action, int Mods) {}

};

class PreBakedRenderer : public GLFWCallbacks
{
public:

	PreBakedRenderer(int WindowWidth, int WindowHeight, const std::string& AppName, GameCallbacks* pGameCallbacks);

	PreBakedRenderer(int WindowWidth1, int WindowHeight1, 
					 int WindowWidth2, int WindowHeight2, 
					 const std::string& AppName, GameCallbacks* pGameCallbacks);

	~PreBakedRenderer();

	void Init(const std::string& AssetPath);

    void AddPanel(int Width, int Height);

	virtual void Key(GLFWwindow* pWindow, int Key, int Scancode, int Action, int Mods);

	virtual void MouseMove(GLFWwindow* pWindow, double x, double y);

	virtual void MouseButton(GLFWwindow* pWindow, int Button, int Action, int Mods);

	void Execute();

	VkModel& GetModel() { return *m_pModel; }

private:

	void InitDefaultCamera();

	void InitCameraFromModel();

	void DefaultCreateCameraPers();

	void DefaultCreateCameraPers(float FOV, float zNear, float zFar);

	void CreateCommandBuffers(WindowContext& WindowContext);

	void CreateDescriptorPool();

	void InitBigTextureArray();

	void CreateOffscreenImages(WindowContext& WindowContext);

	void CreateShadowMaps(WindowContext& WindowContext);

	void CreateMesh(const std::string& AssetPath);

	void LoadLightsFromModel();

	void LoadPBRTextures();

	void CreateShaders();

	void CreatePipelines();

    void CreateWindowContext(WindowContext& WindowContext);

	void CreateUniformBuffers(WindowContext& WindowContext, int MeshIndex);

	void CreateDescriptorSets(WindowContext& WindowContext);

	void RecordCommandBuffers(WindowContext& WindowContext);

	void RecordShadowPassCommandBuffers(WindowContext& WindowContext);

	void RecordCommandBuffersInternal(WindowContext& WindowContext, int LightingMode, bool IsPBR, std::vector<VkCommandBuffer>& CmdBufs);

	void RecordFallbackCopyCommandBuffers(WindowContext& WindowContext);

	void RecordToneMappingCommandBuffers(WindowContext& WindowContext);

	void RecordSwapChainColorToPresentCommandBuffers(WindowContext& WindowContext);

	void BeginRendering(VkCommandBuffer CmdBuf, VkImageView ImageView, VkImageView DepthView, const VkExtent2D& RenderExtent);

	void UpdateGUI(u32 ImageIndex);

	void UpdateUniformBuffers(WindowContext& WindowContext, int ImageIndex);

	void UpdateCameras(float dt);
	void RenderScenes();
	void RenderWindow(WindowContext& WindowContext);
    void AppendSceneCommandBuffers(WindowContext& WindowContext, u32 ImageIndex, std::vector<VkCommandBuffer>& CmdBufs);

    bool HasPanel() const { return m_panelExtent.width > 0 && m_panelExtent.height > 0; }

	GLFWwindow* m_pWindow = NULL;
	GLFWwindow* m_pWindow2 = NULL;
    VkExtent2D m_panelExtent = { 0, 0 };
    WindowContext m_mainWindowContext;
    WindowContext m_secondaryWindowContext;
    WindowContext m_panelContext;
	VulkanCore m_vkCore;
	VkModel* m_pModel = NULL;
	std::vector<ModelDesc> m_modelDescs = std::vector<ModelDesc>(1);
	int m_baseTextureIndex = 0;
	VkDescriptorPool m_descPool = VK_NULL_HANDLE;
	VkDevice m_device = NULL;
	VkCommandBuffer m_utilCmdBuf = VK_NULL_HANDLE;
	VkShaderModule m_vs = VK_NULL_HANDLE;
	VkShaderModule m_fs = VK_NULL_HANDLE;
	VkShaderModule m_pbrFs = VK_NULL_HANDLE;
	LightingProgram m_pipelines[NUM_LIGHTING_MODES];
	LightingProgram m_pbrPipelines[NUM_LIGHTING_MODES];
    ToneMappingProgram m_toneMappingPipeline;    
	ShadowProgram m_shadowProgram;
	GLMCameraFirstPerson m_defaultCameraPers;
	ImGUIRenderer m_imGUIRenderer;
	struct {
        int m_width = 0;
        int m_height = 0;
	} m_windowSize[2];
	BigTextureArray m_bigTextureArray;
	VulkanTexture m_brdfLUT;
	VulkanTexture m_irradianceMap;
	VulkanTexture m_envMap;        // prefiltered specular

	// GUI state
	bool m_showGui = false;
	bool m_isPBR = true;
    bool m_enableToneMapping = true;
    bool m_isPanelHovered = false;
    bool m_panelOwnsMouse = false;
	LIGHTING_MODE m_lightingMode = LIGHTING_MODE_FULL;
	std::string m_appName;
	GameCallbacks* m_pGameCallbacks = NULL;
	float m_exposure = 0.6f;
	float m_iblIntensity = 1.0f;
	std::vector<LightSource> m_lights;
};

}