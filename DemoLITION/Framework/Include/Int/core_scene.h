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

#include "demolition.h"
#include "Int/core_model.h"


class CoreSceneObject : public SceneObject {
public:
    CoreSceneObject() {}

    void SetModel(CoreModel* pModel)
    {
        if (m_pModel) {
            printf("%s:%d - model already initialized\n", __FILE__, __LINE__);
            exit(0);
        }

        m_pModel = pModel;
    }

    void InitMeshTransforms()
    {
        assert(m_pModel);
        size_t NumMeshes = m_pModel->GetNumMeshes();
        m_meshTransforms.resize(NumMeshes);
    }

    CoreModel* GetModel() const { return m_pModel; }

    void SetId(int id) { m_id = id; }

    int GetId() const { return m_id; }

private:
    CoreModel* m_pModel = NULL;
    std::vector<Matrix4f> m_meshTransforms;
    int m_id = -1;
};


class CoreRenderingSystem;

class CoreScene : public Scene, public Object {
public:
    CoreScene(CoreRenderingSystem* pRenderingSystem);

    virtual ~CoreScene() {}

    virtual void LoadScene(const std::string& Filename, const ModelLoadFlags& Flags);

    virtual SceneObject* CreateSceneObject(Model* pModel);

    virtual SceneObject* CreateSceneObject(const std::string& BasicShape);

    virtual std::list<SceneObject*> GetSceneObjectsList();

    virtual void StartSceneGUI(const char* pTitle);

    void TerrainGui();

    void ExplosionGUI();

    virtual void EndSceneGUI();

    virtual const InputState& GetInputState() { return m_inputState; }

    virtual InputState& GetInputStateInternal() { return m_inputState; }

    const std::vector<PointLight>& GetPointLights();

    const std::vector<SpotLight>& GetSpotLights();

    const std::vector<DirectionalLight>& GetDirLights();

    GLMCameraFirstPerson* GetCurrentCamera() { return &m_defaultCamera; }

    void InitializeDefault();    

    const std::list<CoreSceneObject*>& GetRenderList() { return m_renderList; }
    
    void AddToRenderList(SceneObject* pSceneObject);

    bool RemoveFromRenderList(SceneObject* pSceneObject);

    bool IsClearFrame() const { return m_clearFrame; }

    const Vector4f& GetClearColor() { return m_clearColor; }

    void SetCamera(const Vector3f& Pos, const Vector3f& Target);

    void SetCameraZRange(float Near, float Far);

    void SetCameraAcceleration(float Acceleration);

    void SetPickedSceneObject(CoreSceneObject* pSceneObject) { m_pPickedSceneObject = pSceneObject; }

    SceneObject* GetPickedSceneObject() const { return m_pPickedSceneObject; }

    SceneConfig* GetConfig() { return &m_config; }    

protected:

    virtual int GetSkyboxMipmapLevels() const { return 1; };

    CoreRenderingSystem* m_pCoreRenderingSystem = NULL;
    std::list<CoreSceneObject*> m_renderList;
    InputState m_inputState;

private:
    void CreateDefaultCamera();
    CoreSceneObject* CreateSceneObjectInternal(CoreModel* pModel);
    void LightingGUI();
    void GeneralGUI();
    void SceneObjectGUI();
    void SSAOGUI();
    void HDRAndToneMappingGUI();
    void TerrainGUI();

    GLMCameraFirstPerson m_defaultCamera;
    std::vector<CoreSceneObject> m_sceneObjects;
    int m_numSceneObjects = 0;
    CoreSceneObject* m_pPickedSceneObject = NULL;
    SceneConfig m_config;
};
