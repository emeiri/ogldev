/*

        Copyright 2023 Etay Meiri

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

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "3rdparty/ImGui/imGuIZMO.quat/imGuIZMOquat.h"

#include "Int/core_scene.h"
#include "Int/core_rendering_system.h"

#define NUM_SCENE_OBJECTS 1024

SceneObject::SceneObject()
{
    memset(&m_rotations[0], 0, sizeof(m_rotations));
}

void SceneObject::SetRotation(const Vector3f& Rot)
{
    m_rotations[0] = Rot;
    m_numRotations = 1;
}


void SceneObject::SetRotation(float x, float y, float z)
{
    m_rotations[0].x = x;
    m_rotations[0].y = y;
    m_rotations[0].z = z;
    m_numRotations = 1;
}

void SceneObject::RotateBy(float x, float y, float z)
{
    m_rotations[0].x += x;
    m_rotations[0].y += y;
    m_rotations[0].z += z;
    m_numRotations = 1;
   // m_rotations[0].Print();
}


void SceneObject::PushRotation(const Vector3f& Rot)
{
    if (m_numRotations >= MAX_NUM_ROTATIONS) {
        printf("Exceeded max number of rotations - %d\n", m_numRotations);
        assert(0);
    }
        
    m_rotations[m_numRotations] = Rot;
    m_numRotations++;
}


bool QuaternionIsZero(const glm::quat& q)
{
    bool r = (q.x == 0 && q.y == 0 && q.z == 0.0f && q.w == 0.0f);
    return r;
}

Matrix4f SceneObject::GetMatrix() const
{
    Matrix4f Scale;
    Scale.InitScaleTransform(m_scale);

    Matrix4f Rotation;

    if (QuaternionIsZero(m_quaternion)) {
        CalcRotationStack(Rotation);
       // printf("%p GetMatrix \n", this);// Rotation.Print();
    } else {
       // printf("%p ", this); GLM_PRINT_QUAT("rendering quat: ", m_quaternion);
        Rotation.InitRotateTransform(m_quaternion);
    }

    Matrix4f Translation;
    Translation.InitTranslationTransform(m_pos);

    Matrix4f WorldTransformation = Translation * Rotation * Scale;

    return WorldTransformation;
}


void SceneObject::CalcRotationStack(Matrix4f& Rot) const
{
    if (m_numRotations == 0) {
        Rot.InitIdentity();
    } else {
        Rot.InitRotateTransform(m_rotations[0]);

        if (m_numRotations > MAX_NUM_ROTATIONS) {
            printf("Invalid number of rotations - %d\n", m_numRotations);
            assert(0);
        }
        for (int i = 1; i < m_numRotations; i++) {
            Matrix4f r;
            r.InitRotateTransform(m_rotations[i]);
            Rot = r * Rot;
        }
    }    
}

Vector3f SceneObject::GetForwardDir() const
{
    Vector3f Ret;

    if (QuaternionIsZero(m_quaternion)) {
        if (m_numRotations == 0) {
            Ret = Vector3f(0.0f, 0.0f, 1.0f);
        } else {
            if (m_numRotations > 1) {
                printf("Getting the forward direction with multiple rotations is unimplemented\n");
                assert(0);
                exit(1);
            }

            Ret.x = -sinf(ToRadian(m_rotations[0].y));
            Ret.y = 0.0f;
            Ret.z = cosf(ToRadian(m_rotations[0].y));
        }
    } else {
        // printf("%p ", this); GLM_PRINT_QUAT("rendering quat: ", m_quaternion);
        glm::vec3 DefaultForward(0.0f, 0.0f, 1.0f);
        glm::vec3 Forward = m_quaternion * DefaultForward;
        Ret = Forward;
    }

    if (!Ret.IsZero()) {
        Ret = Ret.Normalize();
    }

    return Ret;
}


SceneConfig::SceneConfig()
{

}



Scene::Scene()
{     
}


CoreScene::CoreScene(CoreRenderingSystem* pRenderingSystem)
{
    m_pCoreRenderingSystem = pRenderingSystem;
    CreateDefaultCamera();
    m_sceneObjects.resize(NUM_SCENE_OBJECTS);
}

void CoreScene::LoadScene(const std::string& Filename, const ModelLoadFlags& Flags)
{
    CoreModel* pModel = (CoreModel*)m_pCoreRenderingSystem->LoadModel(Filename.c_str(), Flags);
    SceneObject* pSceneObject = CreateSceneObject(pModel);
    AddToRenderList(pSceneObject);

    if (pModel->GetCameras().size() == 0) {
        printf("Warning! '%s' does not include a camera. Falling back to default.\n", Filename.c_str());
    } else {
        m_defaultCamera = pModel->GetCameras()[0];
    }    

    m_pointLights = pModel->GetPointLights();
    m_spotLights = pModel->GetSpotLights();
    m_dirLights = pModel->GetDirLights();
}


void CoreScene::InitializeDefault()
{
    SceneObject* pSceneObject = CreateSceneObject("square");
    AddToRenderList(pSceneObject);
    pSceneObject->SetRotation(Vector3f(-90.0f, 0.0f, 0.0f));
    pSceneObject->SetScale(Vector3f(1000.0f, 1000.0f, 1000.0f));
    pSceneObject->SetFlatColor(Vector4f(0.5f, 0.5f, 0.5f, 1.0f));
}


void CoreScene::CreateDefaultCamera()
{
    Vector3f Pos(0.0f, 0.0f, 0.0f);
    Vector3f Target(0.0f, 0.f, 1.0f);
    Vector3f Up(0.0, 1.0f, 0.0f);

    float FOV = 45.0f;
    float zNear = 0.2f;
    float zFar = 200.0f;
    int WindowWidth = 0;
    int WindowHeight = 0;
    m_pCoreRenderingSystem->GetWindowSize(WindowWidth, WindowHeight);

    PersProjInfo persProjInfo = { FOV, (float)WindowWidth, (float)WindowHeight, zNear, zFar };

    Vector3f Center = Pos + Target;
    m_defaultCamera.Init(Pos.ToGLM(), Center.ToGLM(), Up.ToGLM(), persProjInfo);
}


void CoreScene::SetCamera(const Vector3f& Pos, const Vector3f& Target)
{
    m_defaultCamera.Init(Pos.ToGLM(), Target.ToGLM());
}


void CoreScene::SetCameraZRange(float Near, float Far)
{
    m_defaultCamera.Init(Near, Far);
}


void CoreScene::SetCameraAcceleration(float Acceleration)
{
    m_defaultCamera.SetAcceleration(Acceleration);
}


void CoreScene::AddToRenderList(SceneObject* pSceneObject)
{
    CoreSceneObject* pCoreSceneObject = (CoreSceneObject*)pSceneObject;
    std::list<CoreSceneObject*>::const_iterator it = std::find(m_renderList.begin(), m_renderList.end(), pCoreSceneObject);

    if (it == m_renderList.end()) {
        m_renderList.push_back(pCoreSceneObject);
    }
}


bool CoreScene::RemoveFromRenderList(SceneObject* pSceneObject)
{
    std::list<CoreSceneObject*>::const_iterator it = std::find(m_renderList.begin(), m_renderList.end(), pSceneObject);

    bool ret = false;

    if (it != m_renderList.end()) {
        m_renderList.erase(it);
        ret = true;
    }

    return ret;
}



std::list<SceneObject*> CoreScene::GetSceneObjectsList()
{
    // TODO: not very efficient. Currently used only by the GUI. For small lists it should be ok.

    std::list<SceneObject*> ObjectList;

    for (std::list<CoreSceneObject*>::const_iterator it = m_renderList.begin(); it != m_renderList.end(); it++) {
        ObjectList.push_back(*it);
    }

    return ObjectList;
}


void CoreScene::SceneObjectGUI()
{
    if (ImGui::TreeNode("Scene Objects")) {

        for (std::list<CoreSceneObject*>::const_iterator it = m_renderList.begin(); it != m_renderList.end(); it++) {            
            if (ImGui::TreeNode((*it)->GetName().c_str())) {
                Vector3f Pos = (*it)->GetPosition();
                ImGui::Text("Position %.3f,%.3f,%.3f", Pos.x, Pos.y, Pos.z);
                ImGui::SliderFloat3("Position", &Pos.x, -5.0f, 5.0f);
                (*it)->SetPosition(Vector3f(Pos.x, Pos.y, Pos.z));
                float Scale = (*it)->GetScale();
                //ImGui::Text("Scale %.3f", Scale);
                ImGui::SliderFloat("Scale", &Scale, 0.0f, 10.0f);
                (*it)->SetScale(Scale);
                Vector3f Rot = (*it)->GetRotation();
                ImGui::Text("Rotation %.3f,%.3f,%.3f", Rot.x, Rot.y, Rot.z);
                ImGui::SliderFloat3("Rotation", &Rot.x, -180.0f, 180.0f);
                (*it)->SetRotation(Rot);
                Vector3f ColorMod = (*it)->GetColorMod();
                ImGui::SliderFloat3("Color Mod", &ColorMod.x, 0.0f, 10.0f);
                (*it)->SetColorMod(ColorMod);
                int CubeMipmapLevel = (*it)->GetCubeMipmapLevel();
                int MaxMipampLevels = GetSkyboxMipmapLevels();
                ImGui::SliderInt("Cube mipmap level", &CubeMipmapLevel, 0, MaxMipampLevels, "", 0);
                (*it)->SetCubeMipmapLevel(CubeMipmapLevel);
                ImGui::TreePop();
            }
        }

        ImGui::TreePop();
    }
}


void CoreScene::SSAOGUI()
{
    if (ImGui::TreeNode("SSAO")) {
        SSAOParams& ssoaParams = m_config.GetSSAOParams();

        bool EnableSSAO = m_config.IsSSAOEnabled();
        if (ImGui::Checkbox("SSAO Enable", &EnableSSAO) && EnableSSAO) {
            // SSAO is not supported together with HDR/bloom
            m_config.ControlBloom(false);
            m_config.ControlHDR(false);
        }
        m_config.ControlSSAO(EnableSSAO);
        ImGui::SliderFloat("SSAO Scale", &ssoaParams.scale, 0.0f, 2.0f);
        ImGui::SliderFloat("SSAO Bias", &ssoaParams.bias, 0.0f, 0.3f);
        ImGui::SliderFloat("SSAO Radius", &ssoaParams.radius, 0.05f, 0.5f);
        ImGui::SliderFloat("SSAO OccScale", &ssoaParams.occScale, 0.1f, 50.0f);
        ImGui::SliderFloat("SSAO AttScale", &ssoaParams.attScale, 0.5f, 1.5f);
        ImGui::SliderFloat("SSAO DistScale", &ssoaParams.distScale, 0.0f, 1.0f);
        m_pCoreRenderingSystem->ImGuiTextureWindow("SSAO");

        ImGui::TreePop();
    }
}


void CoreScene::StartSceneGUI(const char* pTitle)
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    bool my_tool_active = false;
    ImGui::Begin(pTitle, &my_tool_active);
    
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);

    GeneralGUI();

    LightingGUI();

    SceneObjectGUI();

    SSAOGUI();

    HDRAndToneMappingGUI();

    TerrainGUI();

    ExplosionGUI();
}


void CoreScene::EndSceneGUI()
{
    ImGui::End();

    ImGui::Render();

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}


void CoreScene::LightingGUI()
{
    if (ImGui::TreeNode("Lighting")) {
        if (m_pointLights.size() > 0) {
            if (ImGui::TreeNode("Point Lights")) {
                for (int i = 0; i < m_pointLights.size(); i++) {
                    PointLight& l = m_pointLights[i];
                    ImGui::ColorEdit3("Color", &l.Color.x);
                    ImGui::SliderFloat("Ambient Intensity", &l.AmbientIntensity, 0.0f, 10.0f);
                    ImGui::SliderFloat("Diffuse Intensity", &l.DiffuseIntensity, 0.0f, 10.0f);
                    Vector3f& Pos = l.WorldPosition;
                    ImGui::Text("Position: %.3f, %.3f, %.3f", Pos.x, Pos.y, Pos.z);
                    ImGui::SliderFloat3("Position", &Pos.x, -50.0f, 50.0f);
                }

                ImGui::TreePop();
            }
        }

        if (m_dirLights.size() > 0) {
            if (ImGui::TreeNode("Dir Lights")) {
                for (int i = 0; i < m_dirLights.size(); i++) {
                    std::string str = "[" + std::to_string(i) + "]";
                    if (ImGui::TreeNode(str.c_str())) {
                        DirectionalLight& l = m_dirLights[i];
                        ImGui::ColorEdit3("Color", &l.Color.x);
                        ImGui::SliderFloat("Ambient Intensity", &l.AmbientIntensity, 0.0f, 10.0f);
                        ImGui::SliderFloat("Diffuse Intensity", &l.DiffuseIntensity, 0.0f, 10.0f);

                        vec3 LightDir(-l.WorldDirection.x, -l.WorldDirection.y, -l.WorldDirection.z);
                        ImGui::gizmo3D("##Dir1", LightDir, 200.0f, imguiGizmo::modeDirection);
                        l.WorldDirection = glm::vec3(-LightDir.x, -LightDir.y, -LightDir.z);

                        //l.WorldDirection = glm::normalize(l.WorldDirection);
                        ImGui::TreePop();
                    }
                }

                ImGui::TreePop();
            }
        }

        if (m_spotLights.size() > 0) {
            if (ImGui::TreeNode("Spot Lights")) {
                for (int i = 0; i < m_spotLights.size(); i++) {
                    std::string str = "[" + std::to_string(i) + "]";
                    if (ImGui::TreeNode(str.c_str())) {
                        SpotLight& l = m_spotLights[i];
                        ImGui::ColorEdit3("Color", &l.Color.x);
                        ImGui::SliderFloat("Ambient Intensity", &l.AmbientIntensity, 0.0f, 10.0f);
                        ImGui::SliderFloat("Diffuse Intensity", &l.DiffuseIntensity, 0.0f, 10.0f);
                        Vector3f& Pos = l.WorldPosition;
                        ImGui::Text("Position: %.3f, %.3f, %.3f", Pos.x, Pos.y, Pos.z);
                        ImGui::SliderFloat3("Position", &Pos.x, -50.0f, 50.0f);
                        Vector3f& Dir = l.WorldDirection;
                        ImGui::Text("Direction: %.3f, %.3f, %.3f", Dir.x, Dir.y, Dir.z);
                        ImGui::SliderFloat3("Direction", &Dir.x, -1.0f, 1.0f);
                        Dir = Dir.Normalize();
                        ImGui::TreePop();
                    }
                }

                ImGui::TreePop();
            }
        }

        ImGui::TreePop();
    }
}


void CoreScene::GeneralGUI()
{
    if (ImGui::TreeNode("General")) {
        glm::vec3 CameraPos = m_defaultCamera.GetPos().ToGLM();
        ImGui::Text("Camera Position: %.3f, %.3f, %.3f", CameraPos.x, CameraPos.y, CameraPos.z);
        ImGui::SliderFloat3("Camera Position", &CameraPos.x, -1000.0f, 1000.0f);
        m_defaultCamera.SetPos(Vector3f(CameraPos));

        bool DisablePBR = m_config.IsPBRDisabled();
        ImGui::Checkbox("Disable PBR", &DisablePBR);
        m_config.ForcePBRDisabled(DisablePBR);

        bool EnableShadowMapping = m_config.IsShadowMappingEnabled();
        ImGui::Checkbox("Enable Shadow Mapping", &EnableShadowMapping);
        m_config.ControlShadowMapping(EnableShadowMapping);

        ImGui::Text("Render Mode:");
        RENDER_MODE RenderMode = m_config.GetRenderMode();
        ImGui::RadioButton("Full", (int*)&RenderMode, RENDER_MODE_FULL);
        ImGui::SameLine();
        ImGui::RadioButton("Texture only", (int*)&RenderMode, RENDER_MODE_TEXTURE_ONLY);
        ImGui::SameLine();
        ImGui::RadioButton("Lighting only", (int*)&RenderMode, RENDER_MODE_LIGHTING_ONLY);
        ImGui::SameLine();
        ImGui::RadioButton("Normals", (int*)&RenderMode, RENDER_MODE_NORMALS);
        ImGui::SameLine();
        ImGui::RadioButton("Tex Coords", (int*)&RenderMode, RENDER_MODE_TEXCOORDS);
        ImGui::SameLine();
        ImGui::RadioButton("Base Color", (int*)&RenderMode, RENDER_MODE_BASE_COLOR);
        ImGui::RadioButton("PBR diffuse contribution", (int*)&RenderMode, RENDER_MODE_PBR_DIFFUSE_CONTRIB);
        ImGui::SameLine();
        ImGui::RadioButton("PBR F", (int*)&RenderMode, RENDER_MODE_PBR_F);
        m_config.SetRenderMode(RenderMode);

        ImGui::TreePop();
    }
}

void CoreScene::HDRAndToneMappingGUI()
{
    if (ImGui::TreeNode("HDR & Tone Mapping")) {
        bool EnableHDR = m_config.IsHDREnabled();
        if (ImGui::Checkbox("HDR Enabled", &EnableHDR) && EnableHDR) {
            m_config.ControlSSAO(false);    // SSAO is not supported together with HDR
        }
        m_config.ControlHDR(EnableHDR);

        float AverageLuminance = 0.0f;
        float Exposure = 0.0f;
        m_config.GetHDRParams(AverageLuminance, Exposure);
        ImGui::Text("HDR average luminance %.4f", AverageLuminance);
        ImGui::Text("HDR exposure %.4f", Exposure);

        ImGui::Text("Tone mapping method:");
        TONE_MAP_METHOD ToneMappingMethod = m_config.GetToneMapMethod();
        ImGui::RadioButton("None", (int*)&ToneMappingMethod, TONE_MAP_METHOD_NONE);
        ImGui::SameLine();
        ImGui::RadioButton("Reinhard", (int*)&ToneMappingMethod, TONE_MAP_METHOD_REINHARD);
        ImGui::SameLine();
        ImGui::RadioButton("Bruno Opsenica", (int*)&ToneMappingMethod, TONE_MAP_METHOD_BRUNO_OPSENICA);
        ImGui::SameLine();
        ImGui::RadioButton("With exposure", (int*)&ToneMappingMethod, TONE_MAP_METHOD_WITH_EXPOSURE);
        m_config.SetToneMapMethod(ToneMappingMethod);

        bool EnableGamma = m_config.IsGammaCorrectionEnabled();
        ImGui::Checkbox("Enable Gamma correction", &EnableGamma);
        m_config.ControlGammaCorrection(EnableGamma);

        bool EnableBloom = m_config.IsBloomEnabled();
        if (ImGui::Checkbox("Bloom Enabled", &EnableBloom) && EnableBloom) {
            m_config.ControlSSAO(false);    // bloom requires HDR which is not supported together with SSAO
        }
        m_config.ControlBloom(EnableBloom);

        if (EnableBloom) {
            float LuminanceThreshold = m_config.GetLuminanceThreshold();
            ImGui::SliderFloat("Luminance threshold", &LuminanceThreshold, 0.01f, 5.0f);
            m_config.SetLuminanceThreshold(LuminanceThreshold);

            float BloomStrength = m_config.GetBloomStrength();
            ImGui::SliderFloat("Bloom strength", &BloomStrength, 0.0f, 1.0f);
            m_config.SetBloomStrength(BloomStrength);

            float SigmaH = m_config.GetBloomSigmaH();
            ImGui::SliderFloat("Bloom Sigma H", &SigmaH, 0.0f, 100.0f);
            m_config.SetBloomSigmaH(SigmaH);

            float SigmaV = m_config.GetBloomSigmaV();
            ImGui::SliderFloat("Bloom Sigma V", &SigmaV, 0.0f, 100.0f);
            m_config.SetBloomSigmaV(SigmaV);
        }

        ImGui::TreePop();
    }
}


void CoreScene::TerrainGUI()
{
    if (m_config.GetTerrainGrid()) {
        if (ImGui::TreeNode("Terrain")) {
            float MaxHeight = m_config.GetTerrainMaxHeight();
            ImGui::SliderFloat("Max Height", &MaxHeight, 0.0f, 1000.0f);
            m_config.SetTerrainMaxHeight(MaxHeight);

            float TexTileSizeInWorldUnits = m_config.GetTerrainTexTileSizeInWorldUnits();
            ImGui::SliderFloat("Texture tile size in world units", &TexTileSizeInWorldUnits, 1.0f, 200.0f);
            m_config.SetTerrainTexTileSizeInWorldUnits(TexTileSizeInWorldUnits);

            float HorizontalScale = m_config.GetTerrainHorizontalScale();
            ImGui::SliderFloat("Horizontal Scale", &HorizontalScale, 1.0f, 10.0f);
            m_config.SetTerrainHorizontalScale(HorizontalScale);

            float LowHeightPercent = m_config.GetTerrainLowHeightPercent();
            float HighHeightPercent = m_config.GetTerrainHighHeightPercent();
            ImGui::SliderFloat("Low Height Percent", &LowHeightPercent, 0.0f, 1.0f);
            // Prevent Low from crossing High
            if (LowHeightPercent > HighHeightPercent) {
                LowHeightPercent = HighHeightPercent;
            }
            m_config.SetTerrainLowHeightPercent(LowHeightPercent);
            ImGui::SliderFloat("High Height Percent", &HighHeightPercent, 0.0f, 1.0f);
            // Prevent High from dropping below Low
            if (HighHeightPercent < LowHeightPercent) {
                HighHeightPercent = LowHeightPercent;
            }
            m_config.SetTerrainHighHeightPercent(HighHeightPercent);

            glm::vec3 dir = m_config.GetTerrainSunlightDir();
            vec3 SunlightDir(dir.x, dir.y, dir.z);
            ImGui::gizmo3D("##Dir1", SunlightDir, 200.0f, imguiGizmo::modeDirection);
            glm::vec3 LightDirection = glm::vec3(SunlightDir.x, SunlightDir.y, SunlightDir.z);
            m_config.SetTerrainSunlightDir(LightDirection);

            float AmbientFactor = m_config.GetTerrainAmbientFactor();
            ImGui::SliderFloat("Ambient Factor", &AmbientFactor, 0.0f, 1.0f);
            m_config.SetTerrainAmbientFactor(AmbientFactor);

            ImGui::Text("Terrain Render Mode:");
            TERRAIN_RENDER_MODE RenderMode = m_config.GetTerrainRenderMode();
            ImGui::RadioButton("Full", (int*)&RenderMode, TERRAIN_RENDER_MODE_FULL);
            ImGui::SameLine();
            ImGui::RadioButton("Height", (int*)&RenderMode, TERRAIN_RENDER_MODE_HEIGHT);
            ImGui::SameLine();
            ImGui::RadioButton("Lighting only", (int*)&RenderMode, TERRAIN_RENDER_MODE_LIGHTING_ONLY);
            ImGui::SameLine();
            ImGui::RadioButton("Normals", (int*)&RenderMode, TERRAIN_RENDER_MODE_NORMALS);
            ImGui::SameLine();
            ImGui::RadioButton("Simple Tex Coords", (int*)&RenderMode, TERRAIN_RENDER_MODE_SIMPLE_TEXCOORDS);
            m_config.SetTerrainRenderMode(RenderMode);

            ImGui::TreePop();
        }
    }
}


void CoreScene::ExplosionGUI()
{
    if (m_explosions.size() > 0) {
        if (ImGui::TreeNode("Explosions")) {
            if (ImGui::TreeNode("General")) {
                ExplosionsConfig& explosionsConfig = m_config.GetExplosionsConfig();
                ImGui::SliderInt("Num Steps", &explosionsConfig.m_numSteps, 8, 256);
                ImGui::SliderInt("Num octaves", &explosionsConfig.m_numOctaves, 1, 6);
                ImGui::SliderFloat("Persistence", &explosionsConfig.m_persistence, 0.3f, 0.7f);
                ImGui::SliderFloat("Lacunarity", &explosionsConfig.m_lacunarity, 1.5f, 3.0f);
                ImGui::Checkbox("Heat Map", &explosionsConfig.m_isHeatMap);
                ImGui::Checkbox("Shadows Enabled", &explosionsConfig.m_isShadowsEnabled);
                ImGui::TreePop();
            }

            if (ImGui::TreeNode("Explosions")) {
                for (int i = 0; i < m_explosions.size(); i++) {
                    std::string str = "[" + std::to_string(i) + "]";
                    if (ImGui::TreeNode(str.c_str())) {
                        Explosion& explosion = m_explosions[i];
                        ImGui::Checkbox("Enabled##1", &explosion.m_enabled);

                        if (explosion.m_enabled) {
                            ImGui::Text("Shape:");
                            ExplosionShape Shape = explosion.m_shape;
                            ImGui::RadioButton("Sphere", (int*)&Shape, EXPLOSION_SHAPE_SPHERE);
                            ImGui::SameLine();
                            ImGui::RadioButton("Cone", (int*)&Shape, EXPLOSION_SHAPE_CONE);
                            ImGui::SameLine();
                            ImGui::RadioButton("Cylinder", (int*)&Shape, EXPLOSION_SHAPE_CYLINDER);
                            ImGui::SameLine();
                            ImGui::RadioButton("Box", (int*)&Shape, EXPLOSION_SHAPE_BOX);
                            ImGui::SameLine();
                            ImGui::RadioButton("Torus", (int*)&Shape, EXPLOSION_SHAPE_TORUS);
                            ImGui::SameLine();
                            //  ImGui::RadioButton("Cluster", (int*)&Shape, EXPLOSION_SHAPE_CLUSTER);
                            explosion.m_shape = Shape;

                            ImGui::Text("Position: %.3f, %.3f, %.3f", explosion.m_pos.x, explosion.m_pos.y, explosion.m_pos.z);
                            ImGui::SliderFloat3("Position", &explosion.m_pos.x, -20.0f, 20.0f);

                            switch (explosion.m_shape) {
                            case EXPLOSION_SHAPE_CONE:
                            case EXPLOSION_SHAPE_CYLINDER:
                                ImGui::SliderFloat("Cone Height", &explosion.m_coneHeight, 0.1f, 5.0f);
                            case EXPLOSION_SHAPE_SPHERE:
                                ImGui::SliderFloat("Radius", &explosion.m_radius, 0.1f, 5.0f);
                                break;

                            case EXPLOSION_SHAPE_BOX:
                                ImGui::SliderFloat3("Box Size", &explosion.m_boxSize.x, 0.1f, 5.0f);
                                break;

                            case EXPLOSION_SHAPE_TORUS:
                                ImGui::SliderFloat2("Torus Radii", &explosion.m_torusRadii.x, 0.1f, 5.0f);
                                break;

                            default:
                                break;
                            }

                            ImGui::SliderFloat("Displacement", &explosion.m_displacement, 0.0f, 1.5f);
                            ImGui::SliderFloat("Scale", &explosion.m_noiseScale, 0.05f, 2.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
                            ImGui::SliderFloat("Speed", &explosion.m_speed, 0.0f, 1.0f);
                            ImGui::SliderFloat("Life Time (s)", &explosion.m_lifeTimeInSeconds, 0.1f, 10.0f);
                            ImGui::Checkbox("Pause Age", &explosion.m_pauseAge);
                            if (explosion.m_pauseAge) {
                                ImGui::SliderFloat("Age", &explosion.m_age, 0.0f, 1.0f);
                            }

                            ImGui::Text("Self Shadowing:");
                            ImGui::Checkbox("Enabled##2", &explosion.m_selfShadow.m_enabled);

                            if (explosion.m_selfShadow.m_enabled) {
                                ImGui::SliderInt("Num Light Steps", &explosion.m_selfShadow.m_numSteps, 1, 10);
                                ImGui::SliderFloat("Absorption", &explosion.m_selfShadow.m_absorption, 0.1f, 4.0f);
                                ImGui::SliderFloat("Ambient", &explosion.m_selfShadow.m_ambient, 0.0f, 1.0f);
                            }
                        }
                        ImGui::TreePop();
                    }
                }
                ImGui::TreePop();
            }

            ImGui::TreePop();
        }
    }
}


SceneObject* CoreScene::CreateSceneObject(Model* pModel)
{
    if (m_numSceneObjects == NUM_SCENE_OBJECTS) {
        printf("%s:%d - out of scene objects space\n", __FILE__, __LINE__);
        exit(0);
    }
    
    CoreSceneObject* pCoreSceneObject = CreateSceneObjectInternal((CoreModel*)pModel);

    return pCoreSceneObject;
}


SceneObject* CoreScene::CreateSceneObject(const std::string& BasicShape)
{
    CoreModel* pModel = (CoreModel*)m_pCoreRenderingSystem->GetModel(BasicShape);

    CoreSceneObject* pCoreSceneObject = CreateSceneObjectInternal(pModel);

    return pCoreSceneObject;
}


CoreSceneObject* CoreScene::CreateSceneObjectInternal(CoreModel* pModel)
{
    m_sceneObjects[m_numSceneObjects].SetModel(pModel);

    CoreSceneObject* pCoreSceneObject = &(m_sceneObjects[m_numSceneObjects]);
    int Id = m_numSceneObjects;
    pCoreSceneObject->SetId(Id);
    pCoreSceneObject->SetName("SceneObject_" + std::to_string(Id));
    pCoreSceneObject->InitMeshTransforms();

    m_numSceneObjects++;

    return pCoreSceneObject;
}


const std::vector<PointLight>& CoreScene::GetPointLights()
{
    if (m_pointLights.size() > 0) {
        return m_pointLights;
    }

    for (std::list<CoreSceneObject*>::const_iterator it = m_renderList.begin(); it != m_renderList.end(); it++) {
        CoreSceneObject* pSceneObject = *it;

        const std::vector<PointLight>& PointLights = pSceneObject->GetModel()->GetPointLights();

        if (PointLights.size() > 0) {
            return PointLights;
        }
    }

    return m_pointLights;
}


const std::vector<SpotLight>& CoreScene::GetSpotLights()
{ 
    if (m_spotLights.size() > 0) {
        return m_spotLights;
    }

    for (std::list<CoreSceneObject*>::const_iterator it = m_renderList.begin(); it != m_renderList.end(); it++) {
        CoreSceneObject* pSceneObject = *it;

        const std::vector<SpotLight>& SpotLights = pSceneObject->GetModel()->GetSpotLights();

        if (SpotLights.size() > 0) {
            return SpotLights;
        }
    }

    return m_spotLights;
}


const std::vector<DirectionalLight>& CoreScene::GetDirLights()
{ 
    if (m_dirLights.size() > 0) {
        return m_dirLights;
    }

    for (std::list<CoreSceneObject*>::const_iterator it = m_renderList.begin(); it != m_renderList.end(); it++) {
        CoreSceneObject* pSceneObject = *it;

        const std::vector<DirectionalLight>& DirLights = pSceneObject->GetModel()->GetDirLights();

        if (DirLights.size() > 0) {
            return DirLights;
        }
    }

    return m_dirLights;

}

