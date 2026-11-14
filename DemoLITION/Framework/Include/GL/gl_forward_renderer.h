/*

        Copyright 2022 Etay Meiri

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

#include "ogldev_shadow_mapping_technique_point_light.h"
#include "ogldev_shadow_cube_map_fbo.h"
#include "ogldev_framebuffer.h"
#include "demolition_rendering_system.h"
#include "Int/core_model.h"
#include "gl_forward_lighting.h"
#include "gl_forward_skinning.h"
#include "gl_shadow_mapping_technique.h"
#include "gl_scene.h"
#include "GL/gl_picking_texture.h"
#include "GL/gl_picking_technique.h"
#include "GL/gl_pbr_forward_lighting.h"
#include "GL/gl_infinite_grid.h"
#include "GL/gl_skybox.h"
#include "GL/gl_full_screen_technique.h"
#include "GL/gl_ssao_technique.h"
#include "GL/gl_ssao_combine_technique.h"
#include "GL/gl_normal_technique.h"
#include "GL/gl_buffer.h"
#include "GL/gl_tone_map_technique.h"
#include "GL/gl_hdr_technique.h"
#include "GL/gl_geometry_technique.h"
#include "GL/gl_ssgi_technique.h"
#include "GL/gl_bright_filter_technique.h"
#include "GL/gl_blur_filter1_technique.h"
#include "GL/gl_blur_filter2_technique.h"
#include "GL/gl_terrain_technique.h"


enum RENDER_PASS {
    RENDER_PASS_UNINITIALIZED = 0,
    RENDER_PASS_LIGHTING_DIR = 1,
    RENDER_PASS_LIGHTING_SPOT = 2,
    RENDER_PASS_LIGHTING_POINT = 3,
    RENDER_PASS_SHADOW_DIR = 4,    
    RENDER_PASS_SHADOW_SPOT = 5,
    RENDER_PASS_SHADOW_POINT = 6,
    RENDER_PASS_PICKING = 7,
    RENDER_PASS_NORMAL = 8,
    RENDER_PASS_GBUFFER = 9,
};


enum LIGHTING_TECHNIQUE {
    FORWARD_LIGHTING,
    FORWARD_SKINNING,
    PBR_GLTF2_LIGHTING,
    PBR_GLTF2_SKINNING,
    UNDEFINED_TECHNIQUE
};


enum LIGHT_TYPE {
    LIGHT_TYPE_DIR,
    LIGHT_TYPE_POINT,
    LIGHT_TYPE_SPOT
};


struct LightSource {
    // Offset 0
    glm::vec3 Color;                // ALL                12 bytes
    LIGHT_TYPE LightType;           // ALL                4 bytes

    // Offset 16
    glm::vec3 Direction;            // Dir and spot       12 bytes
    float AmbientIntensity;         // ALL                4 bytes

    // Offset 32
    glm::vec3 WorldPos;             // spot and point     12 bytes
    float DiffuseIntensity;         // ALL                4 bytes

    // Offset 48
    float Atten_Constant;           // Spot and point     4 bytes
    float Atten_Linear;             // Spot and point     4 bytes
    float Atten_Exp;                // Spot and point     4 bytes
    float Cutoff;                   // spot               4 bytes
};


static_assert(sizeof(LightSource) == 64, "LightSource struct must be 64 bytes");

#define MAX_NUM_LIGHTS 4

class RenderingSystemGL;

class ForwardRenderer : public DemolitionRenderCallbacks {
 public:

    ForwardRenderer();

    ~ForwardRenderer();

    void InitForwardRenderer(RenderingSystemGL* pRenderingSystemGL);

    void ReloadShaders();

    void SetCamera(GLMCameraFirstPerson* pCamera) 
    {
        m_pCurCamera = pCamera; 
    }

    void Render(void* pWindow, GLScene* pScene, GameCallbacks* pGameCallbacks, 
                double TotalRuntime, double DeltaTime);

    //
    // Implementation of DemolitionRenderCallbacks interface
    //
    virtual void DrawStart_CB(uint DrawIndex);

    virtual void ControlSpecularExponent_CB(bool IsEnabled);

    virtual void SetMaterial_CB(const CoreMaterial& material);

    virtual void SetWorldMatrix_CB(const Matrix4f& World);

    GLuint GetSSAOTextureHandle() const { return m_ssaoFBO.GetTexture(); }
 
private:

    void HandleEmptyRenderList(GLScene* pScene);
    void RenderTerrain(SceneConfig* pConfig);
    void ExecuteRenderGraph(GLScene* pScene, void* pWindow, double DeltaTime, double TotalRuntime);
    void PickingPass(void* pWindow, GLScene* pScene);
    void PickingRenderScene(GLScene* pScene);
    int GetPickedObjectIndex(void* pWindow, GLScene* pScene);
    void PostPickingPass(void* pWindow, GLScene* pScene);
    void SavePickedObject(GLScene* pScene, int ObjectIndex);
    void PrePass(GLScene* pScene);
    void ShadowMapPass(GLScene* pScene);
    void ShadowMapPassPoint(const std::list<CoreSceneObject*>& RenderList, const std::vector<PointLight>& PointLights);
    void ShadowMapPassDirAndSpot(const std::list<CoreSceneObject*>& RenderList);
    void PostProcessPass(GLScene* pScene);
    void NormalPass(GLScene* pScene);
    void LightingPass(GLScene* pScene, double TotalRuntime);
    void ExplosionPass(GLScene* pScene, double DeltaTime, double TotalRuntime);
    void LightingPassFBOSetup(GLScene* pScene);
    void HDRPassGPU(float& AvgLogLum, float& Exposure);
    void HDRPassCPU(float& AvgLogLum, float& Exposure);
    void UpdateLightSources(GLScene* pScene);
    void SetupLightSourcesArray(GLScene* pScene);
    void SSAOPass(GLScene* pScene);
    void SSAOCombinePass();
    void ToneMappingPass(GLScene* pScene, float AverageLuminance, float Exposure);
    void GBufferPass(GLScene* pScene);
    void BrightPass(GLScene* pScene, float AverageLuminance);
    void BlurFilter1Pass(GLScene* pScene);
    void BlurFilter2Pass(GLScene* pScene);
    void SSGIPass(GLScene* pScene);
    void FullScreenQuadBlit(GLScene* pScene);
    void BindShadowMaps();
    void RenderObjectList(GLScene* pScene, double TotalRuntime);
    void RenderWithForwardLighting(GLScene* pScene, CoreSceneObject* pSceneObject, double TotalRuntime);
    void StartRenderWithForwardLighting(GLScene* pScene, CoreModel* pModel, double TotalRuntime);
    void RenderInfiniteGrid(GLScene* pScene);
    void GetWVP(CoreSceneObject* pSceneObject, Matrix4f& WVP);
    void SwitchToLightingTech(LIGHTING_TECHNIQUE Tech);
    LIGHTING_TECHNIQUE GetLightingTech(GLScene* pScene, CoreModel* pModel);
    void ApplySceneConfig(GLScene* pScene);
    void InitShadowMapping();
    void InitTechniques();
    void SetWorldMatrix_CB_ShadowPassDir(const Matrix4f& World);
    void SetWorldMatrix_CB_ShadowPassSpot(const Matrix4f& World);
    void SetWorldMatrix_CB_ShadowPassPoint(const Matrix4f& World);
    void SetWorldMatrix_CB_LightingPass(const Matrix4f& World);
    void SetWorldMatrix_CB_PickingPass(const Matrix4f& World);
    void SetWorldMatrix_CB_NormalPass(const Matrix4f& World);	
    void SetWorldMatrix_CB_GBufferPass(const Matrix4f& World);
    void RenderEntireRenderList(const std::list<CoreSceneObject*>& RenderList);
    Matrix4f GetViewProjectionMatrix();
    void RenderSingleObject(CoreSceneObject* pSceneObject);
    void SetRenderToDefaultFB();

    int m_windowWidth = -1;
    int m_windowHeight = -1;

    RENDER_PASS m_curRenderPass = RENDER_PASS_UNINITIALIZED;
    CoreSceneObject* m_pCurSceneObject = NULL;

    RenderingSystemGL* m_pRenderingSystemGL = NULL;    
    GLMCameraFirstPerson* m_pCurCamera = NULL;

    Framebuffer m_lightingFBO;
    Framebuffer m_normalFBO;
    Framebuffer m_ssaoFBO;
    Framebuffer m_hdrFBO;
    Framebuffer m_ssgiFBO;
	Framebuffer m_brightFilterFBO[2];
    GLBuffer m_ssaoParams;
    Texture m_ssaoRotTexture;
    GLBuffer m_lightParams;
    std::vector<LightSource> m_lightSources;
    std::vector<float> m_hdrData;
    GLBuffer m_luminanceBuffer;

    // Shadow stuff
    Framebuffer m_shadowMapFBO;
    ShadowCubeMapFBO m_shadowCubeMapFBO;
    Matrix4f m_lightPersProjMatrix;
    Matrix4f m_lightOrthoProjMatrix;
    Matrix4f m_lightViewMatrix;

    LIGHTING_TECHNIQUE m_curLightingTechId = UNDEFINED_TECHNIQUE;
    BaseLightingTechnique* m_pCurLightingTech = &m_lightingTech;
    ForwardLightingTechnique m_lightingTech;    
    ForwardSkinningTechnique m_skinningTech;
    NormalTechnique m_normalTech;
    ShadowMappingTechnique m_shadowMapTech;
    ShadowMappingPointLightTechnique m_shadowMapPointLightTech;
    PickingTechnique m_pickingTech;
    PBRForwardLightingTechnique m_pbrLightingTech;
    PBRSkinningTechnique m_pbrSkinnedTech;
    PickingTexture m_pickingTexture;
    FullScreenTechnique m_fullScreenTech;
    BrightFilterTechnique m_brightFilterTech;
    SSAOTechnique m_ssaoTech;
    SSAOCombineTechnique m_ssaoCombineTech;
    ToneMapTechnique m_toneMapTech;
    ToneMapTechnique m_toneMapTechWithBloom;
    HDRTechnique m_hdrTech;
    GeometryTechnique m_geometryTech;
    SSGITechnique m_ssgiTech;
    BlurFilter1Technique m_blurFilter1Tech;
    BlurFilter2Technique m_blurFilter2Tech;
    TerrainTechnique m_terrainTech;

    int m_hdrNumGroupsX = 0;
    int m_hdrNumGroupsY = 0;

    InfiniteGrid m_infiniteGrid;

    SkyBox m_skybox;
};

