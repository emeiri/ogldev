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

#include <list>

#include "ogldev_glm_camera.h"
#include "demolition_lights.h"
#include "demolition_model.h"
#include "demolition_keys.h"

// Nobody needs more than 640k
#define MAX_NUM_ROTATIONS 8

class SceneObject : public Object {
public:
    // Position
    void SetPosition(float x, float y, float z) { m_pos.x = x; m_pos.y = y; m_pos.z = z; }
    void SetPosition(const Vector3f& Pos) { m_pos = Pos; }
    void SetPosition(const SceneObject* pOtherObject) { m_pos = pOtherObject->GetPosition(); }
    void TranslateBy(float x, float y, float z) { m_pos.x += x; m_pos.y += y; m_pos.z += z; }
    void TranslateBy(const Vector3f& v) { m_pos.x += v.x; m_pos.y += v.y; m_pos.z += v.z; }
    const Vector3f& GetPosition() const { return m_pos; }
    const glm::vec3 GetGLMPos() const { return glm::vec3(m_pos.x, m_pos.y, m_pos.z); }

    // Rotation
    void SetRotation(float x, float y, float z);
    void SetRotation(const Vector3f& Rot);
    void PushRotation(const Vector3f& Rot);
    void ResetRotations() { m_numRotations = 0; }
    void RotateBy(float x, float y, float z);
    void SetQuaternion(const glm::quat& q) { m_quaternion = q; }
    const glm::quat& GetQuaternion() const { return m_quaternion; }
    const Vector3f& GetRotation() const { return m_rotations[0]; }

    // Scale
    void SetScale(float x, float y, float z) { m_scale.x = x; m_scale.y = y; m_scale.z = z; }    
    void SetScale(const Vector3f& Scale) { m_scale = Scale; }
    float GetScale() const { return m_scale.x; }
    
    Matrix4f GetMatrix() const;

    void SetFlatColor(float r, float g, float b) { m_flatColor.r = r; m_flatColor.g = g; m_flatColor.b = b; m_flatColor.a = 1.0; }
    void SetFlatColor(const Vector4f Col) { m_flatColor = Col; }
    const Vector4f& GetFlatColor() const { return m_flatColor; }

    void SetColorMod(float r, float g, float b) { m_colorMod.r = r; m_colorMod.g = g; m_colorMod.b = b; }
    void SetColorMod(float m) { m_colorMod = Vector3f(m); }
    void SetColorMod(const Vector3f& Col) { m_colorMod = Col; }
    Vector3f GetColorMod() const { return m_colorMod; }

    Vector3f GetForwardDir() const;

    void SetCubeMapping(bool Enable) { m_isCubemapping = Enable; }
    bool IsCubeMapping() const { return m_isCubemapping; }

    void SetCubeMipmapLevel(int Level) { m_cubeMipmapLevel = Level; }
    int GetCubeMipmapLevel() const { return m_cubeMipmapLevel; }

protected:
    SceneObject();
    void CalcRotationStack(Matrix4f& Rot) const;

    Vector3f m_pos = Vector3f(0.0f, 0.0f, 0.0f);
    Vector3f m_scale = Vector3f(1.0f, 1.0f, 1.0f);

private:
   
    Vector3f m_rotations[MAX_NUM_ROTATIONS] = {};
    int m_numRotations = 0;
    Vector4f m_flatColor = Vector4f(-1.0f, -1.0f, -1.0f, -1.0f);
    Vector3f m_colorMod = Vector3f(1.0f, 1.0f, 1.0f);
    glm::quat m_quaternion = glm::quat(0.0f, 0.0f, 0.0f, 0.0f);
    bool m_isCubemapping = false;
    int m_cubeMipmapLevel = 0;
};


struct InfiniteGridConfig {
    bool Enabled = false;
    float Size = 100.0f;
    float CellSize = 0.025f;
    Vector4f ColorThin = Vector4f(0.5f, 0.5f, 0.5f, 1.0f);
    Vector4f ColorThick = Vector4f(0.0f, 0.0f, 0.0f, 1.0f);
    float MinPixelsBetweenCells = 2.0f;
    bool ShadowsEnabled = false;
};

struct SSAOParams
{
    float scale = 1.0f;
    float bias = 0.2f;
    float radius = 0.2f;
    float occScale = 25.0f;
    float attScale = 1.0f;
    float distScale = 0.5f;
};


enum TONE_MAP_METHOD {
    TONE_MAP_METHOD_NONE = 0,
    TONE_MAP_METHOD_REINHARD = 1,
    TONE_MAP_METHOD_BRUNO_OPSENICA = 2,    // https://bruop.github.io/tonemapping/
    TONE_MAP_METHOD_WITH_EXPOSURE = 3
};

enum RENDER_MODE {
    RENDER_MODE_FULL = 0,
    RENDER_MODE_TEXTURE_ONLY = 1,
    RENDER_MODE_LIGHTING_ONLY = 2,
    RENDER_MODE_NORMALS = 3,
    RENDER_MODE_TEXCOORDS = 4,
    RENDER_MODE_BASE_COLOR = 5,
    RENDER_MODE_WHITE = 6,
    RENDER_MODE_PBR_DIFFUSE_CONTRIB = 7,
    RENDER_MODE_PBR_F = 8,
};


enum TERRAIN_RENDER_MODE {
    TERRAIN_RENDER_MODE_FULL = 0,
    TERRAIN_RENDER_MODE_HEIGHT = 1,
    TERRAIN_RENDER_MODE_LIGHTING_ONLY = 2,
    TERRAIN_RENDER_MODE_NORMALS = 3,
    TERRAIN_RENDER_MODE_SIMPLE_TEXCOORDS = 4
};


struct ModelLoadFlags {
    bool ConvertToLeftHanded = false;
};


struct ExplosionsConfig {
    int m_numSteps = 64;
    int m_numOctaves = 4;
    float m_persistence = 0.5f;       // amplitude of each octave is multiplied by this factor
    float m_lacunarity = 2.0f;        // frequency of each octave is multiplied by this factor
    bool m_isHeatMap = false;
    bool m_isShadowsEnabled = false;
};

class SceneConfig
{
public:

    SceneConfig();

    void ControlShadowMapping(bool EnableShadowMapping) { m_shadowMappingEnabled = EnableShadowMapping; }
    bool IsShadowMappingEnabled() const { return m_shadowMappingEnabled; }

    void ControlPicking(bool EnablePicking) { m_pickingEnabled = EnablePicking; }
    bool IsPickingEnabled() const { return m_pickingEnabled; }

    void ControlSkybox(bool EnableSkybox) { m_skyboxEnabled = EnableSkybox; }
    bool IsSkyboxEnabled() const { return m_skyboxEnabled; }

    InfiniteGridConfig& GetInfiniteGrid() { return m_infiniteGridConfig;  }

    void ControlRefRefract(bool Enable) { m_refRefractEnabled = Enable; }
    bool IsRefRefractEnabled() const { return m_refRefractEnabled; }

    void SetReflectionFactor(float f) { m_reflectionFactor = std::min(1.0f, std::max(f, 0.0f)); }
    float GetReflectionFactor() const { return m_reflectionFactor; }

    void SetMatRefRefractFactor(float f) { m_matRefRefractFactor = std::min(1.0f, std::max(f, 0.0f)); }
    float GetMatRefRefractFactor() const { return m_matRefRefractFactor; }

    void SetIndexOfRefraction(float f) { m_indexOfRefraction = f; }
    float GetIndexOfRefraction() const { return m_indexOfRefraction; }

    void SetFresnelPower(float f) { m_fresnelPower = f; }
    float GetFresnelPower() const { return m_fresnelPower; }

    void SetEnvMap(int EnvMap) { m_envMap = EnvMap; }
    int GetEnvMap() const { return m_envMap; }

    void SetIrradianceMap(int IrradianceMap) { m_irradianceMap = IrradianceMap; }
    int GetIrradianceMap() const { return m_irradianceMap; }

    SSAOParams& GetSSAOParams() { return m_ssaoParams; }

    void ControlSSAO(bool Enable) { m_ssaoEnabled = Enable; }
    bool IsSSAOEnabled() const { return m_ssaoEnabled; }

    void ControlHDR(bool Enable) { m_hdrEnabled = Enable; }
    bool IsHDREnabled() const { return m_hdrEnabled; }

    void ControlSSGI(bool Enable) { m_ssgiEnabled = Enable; }
    bool IsSSGIEnabled() const { return m_ssgiEnabled; }

    void ControlBloom(bool Enable) { 
        m_bloom.Enabled = Enable; 

        if (Enable) {
			m_hdrEnabled = true;    // bloom requires HDR
        }
    }

    bool IsBloomEnabled() const { return m_bloom.Enabled; }

    void SetHDRParams(float AverageLuminance, float Exposure) { m_hdrAverageLuminance = AverageLuminance; m_hdrExposure = Exposure; }

    void GetHDRParams(float& AverageLuminance, float& Exposure) { AverageLuminance = m_hdrAverageLuminance; Exposure = m_hdrExposure; }

    TONE_MAP_METHOD GetToneMapMethod() const { return m_toneMapMethod; }

    void SetToneMapMethod(TONE_MAP_METHOD Method) { m_toneMapMethod = Method; }

    void ControlGammaCorrection(bool Enable) { m_enableGamma = Enable; }

    bool IsGammaCorrectionEnabled() const { return m_enableGamma; }

    void SetLuminanceThreshold(float Scale) { m_bloom.LuminanceThreshold = Scale; }
    float GetLuminanceThreshold() const { return m_bloom.LuminanceThreshold; }

    void SetBloomStrength(float Strength) { m_bloom.Strength = Strength; }
    float GetBloomStrength() const { return m_bloom.Strength; }

    void SetBloomSigmaV(float SigmaV) { m_bloom.SigmaV = SigmaV; }
    float GetBloomSigmaV() const { return m_bloom.SigmaV; }

    void SetBloomSigmaH(float SigmaH) { m_bloom.SigmaH = SigmaH; }
    float GetBloomSigmaH() const { return m_bloom.SigmaH; }

    void ForcePBRDisabled(bool Disabled) { m_disablePBR = Disabled; }
    bool IsPBRDisabled() const { return m_disablePBR; }

    void SetProjectedTexture(int Texture) { m_projectedTexture = Texture; }
    int GetProjectedTexture() const { return m_projectedTexture; }

    void SetProjectionMatrix(const Matrix4f& m) { m_projectionMat = m; }
    const Matrix4f& GetProjectionMatrix() const { return m_projectionMat; }

    RENDER_MODE GetRenderMode() const { return m_renderMode; }
    void SetRenderMode(RENDER_MODE mode) { m_renderMode = mode; }

    void SetTerrainGrid(void* pGrid) { m_terrain.pGrid = pGrid; }
    void* GetTerrainGrid() const { return m_terrain.pGrid; }

    void SetTerrainHeightMap(int Tex) { m_terrain.m_heightMap = Tex; }
    int GetTerrainHeightMap() const { return m_terrain.m_heightMap; }

    void SetTerrainTexture(int Index, int Tex) {
        if (Index >= 0 && Index < ARRAY_SIZE_IN_ELEMENTS(m_terrain.m_textures)) {
            m_terrain.m_textures[Index] = Tex;
        } else {
            printf("Error! invalid terrain texture index %d\n", Index);
            assert(0);
            exit(0);
        }
    }

    int GetTerrainTexture(int Index) const {
        if (Index >= 0 && Index < ARRAY_SIZE_IN_ELEMENTS(m_terrain.m_textures)) {
            return m_terrain.m_textures[Index];
        } else {
            printf("Error! invalid terrain texture index %d\n", Index);
            assert(0);
            exit(0);
        }
    }

    int GetTerrainTextureCount() const { return ARRAY_SIZE_IN_ELEMENTS(m_terrain.m_textures); }

    void SetTerrainMaxHeight(float MaxHeight) { m_terrain.m_maxHeight = MaxHeight; }
    float GetTerrainMaxHeight() const { return m_terrain.m_maxHeight; }

    void SetTerrainHorizontalScale(float Scale) { m_terrain.m_horizontalScale = Scale; }
    float GetTerrainHorizontalScale() const { return m_terrain.m_horizontalScale; }

    void SetTerrainLowHeightPercent(float Percent) { m_terrain.m_lowHeightPercent = Percent; }
    float GetTerrainLowHeightPercent() const { return m_terrain.m_lowHeightPercent; }

    void SetTerrainHighHeightPercent(float Percent) { m_terrain.m_highHeightPercent = Percent; }
    float GetTerrainHighHeightPercent() const { return m_terrain.m_highHeightPercent; }

    void SetTerrainSunlightDir(const glm::vec3& Dir) { m_terrain.m_sunlightDir = Dir; }
    const glm::vec3& GetTerrainSunlightDir() const { return m_terrain.m_sunlightDir; }

    void SetTerrainAmbientFactor(float Factor) { m_terrain.m_ambientFactor = Factor; }
    float GetTerrainAmbientFactor() const { return m_terrain.m_ambientFactor; }

    void SetTerrainTexTileSizeInWorldUnits(float Size) { m_terrain.m_texTileSizeInWorldUnits = Size; }
    float GetTerrainTexTileSizeInWorldUnits() const { return m_terrain.m_texTileSizeInWorldUnits; }

    void SetTerrainRenderMode(TERRAIN_RENDER_MODE Mode) { m_terrainRenderMode = Mode; }
    TERRAIN_RENDER_MODE GetTerrainRenderMode() const { return m_terrainRenderMode; }

    ExplosionsConfig& GetExplosionsConfig() { return m_explosionsConfig; }

    Texture* pBRDF_LUT = NULL;      // TODO: should be in the material - for some reason crashes...

private:

    bool m_shadowMappingEnabled = false;
    bool m_pickingEnabled = false;
    bool m_skyboxEnabled = false;
    InfiniteGridConfig m_infiniteGridConfig;
    bool m_refRefractEnabled = false;
    float m_reflectionFactor = 0.1f;
    float m_matRefRefractFactor = 0.5f;
    float m_indexOfRefraction = 1.0f;
    float m_fresnelPower = 1.0f;
    int m_envMap = -1;
    int m_irradianceMap = -1;
    SSAOParams m_ssaoParams;
    bool m_ssaoEnabled = false;
    bool m_hdrEnabled = false;
    float m_hdrAverageLuminance = 0.0f;
    float m_hdrExposure = 0.0f;
    TONE_MAP_METHOD m_toneMapMethod = TONE_MAP_METHOD_REINHARD;
    bool m_enableGamma = false;
    bool m_ssgiEnabled = false;
    struct {
        bool Enabled = false;
        float Strength = 1.0f;
        float LuminanceThreshold = 1.0f;
        float SigmaV = 25.0f;
        float SigmaH = 25.0f;
    } m_bloom;  
    bool m_disablePBR = false;
    int m_projectedTexture = -1;
    Matrix4f m_projectionMat;
    RENDER_MODE m_renderMode = RENDER_MODE_FULL;
    struct {
        void* pGrid = NULL;
        int m_heightMap = -1;
        int m_textures[4] = {-1, -1, -1, -1};
        float m_maxHeight = 0.0f;
        float m_texTileSizeInWorldUnits = 20.0f;
        float m_horizontalScale = 1.0f;
        float m_lowHeightPercent = 0.2f;
        float m_highHeightPercent = 0.8f;
        glm::vec3 m_sunlightDir = glm::vec3(0.0f, 1.0f, 0.0f);
        float m_ambientFactor = 0.2f;
    } m_terrain;
    TERRAIN_RENDER_MODE m_terrainRenderMode = TERRAIN_RENDER_MODE_FULL;
    ExplosionsConfig m_explosionsConfig;
};


struct Key {
    u64 Pressed = 0;
    u64 Released = 0;
};

struct InputState {
    Key Keys[KEY_LAST];
};


// Must be in sync with the shader explosion.fs
enum ExplosionShape {
    EXPLOSION_SHAPE_SPHERE = 0,
    EXPLOSION_SHAPE_CONE = 1,
    EXPLOSION_SHAPE_CYLINDER = 2,
    EXPLOSION_SHAPE_BOX = 3,
    EXPLOSION_SHAPE_TORUS = 4,
    EXPLOSION_SHAPE_CLUSTER = 5
};

struct Explosion {
    glm::vec3 m_pos = glm::vec3(0.0f);
    float m_radius = 1.0f;
    float m_displacement = 0.5f;
    float m_noiseScale = 0.4f;
    float m_speed = 0.1f;
    float m_lifeTimeInSeconds = 2.0f;
    ExplosionShape m_shape = EXPLOSION_SHAPE_SPHERE;
    float m_age = 0.0f;    // 0.0 - 1.0, 1.0 means the explosion is dead/respawned
    bool m_pauseAge = false;  // if true, the explosion will not age and will stay alive until removed
    float m_coneHeight = 1.0f;   // only used for cone explosions
    glm::vec3 m_boxSize = glm::vec3(1.0f);   // only used for box explosions
    glm::vec2 m_torusRadii = glm::vec2(1.0f, 0.5f);   // only used for torus explosions
    struct {
        bool m_enabled = false;
        int m_numSteps = 6;
        float m_absorption = 4.0f;
        float m_ambient = 0.1f;
    } m_selfShadow;
    //int m_gradientTex = -1;
};

class Scene {
public:
    Scene();

    ~Scene() {}

    virtual SceneObject* CreateSceneObject(Model* pModel) = 0;

    virtual SceneObject* CreateSceneObject(const std::string& BasicShape) = 0;
       
    virtual void AddToRenderList(SceneObject* pSceneObject) = 0;

    virtual bool RemoveFromRenderList(SceneObject* pSceneObject) = 0;

    virtual std::list<SceneObject*> GetSceneObjectsList() = 0;

    virtual void SetCamera(const Vector3f& Pos, const Vector3f& Target) = 0;

    virtual void SetCameraZRange(float Near, float Far) = 0;

    virtual GLMCameraFirstPerson* GetCurrentCamera() = 0;
    
    virtual void SetCameraAcceleration(float Acceleration) = 0;

    virtual SceneObject* GetPickedSceneObject() const = 0;

    virtual SceneConfig* GetConfig() = 0;

    virtual void LoadSkybox(const char* pFilename) = 0;

    virtual void StartSceneGUI(const char* pTitle) = 0;

    virtual void EndSceneGUI() = 0;

    virtual const InputState& GetInputState() = 0;

    std::vector<PointLight>& GetPointLights() { return m_pointLights; }

    std::vector<SpotLight>& GetSpotLights() { return m_spotLights; }

    std::vector<DirectionalLight>& GetDirLights() { return m_dirLights; }

    std::vector<Explosion>& GetExplosions() { return m_explosions; }

    void SetClearColor(const Vector4f& Color) { m_clearColor = Color; m_clearFrame = true; }

    void DisableClear() { m_clearFrame = false;  }   

protected:
    bool m_clearFrame = false;
    Vector4f m_clearColor;

    std::vector<PointLight> m_pointLights;
    std::vector<SpotLight> m_spotLights;
    std::vector<DirectionalLight> m_dirLights;
    std::vector<Explosion> m_explosions;
};


