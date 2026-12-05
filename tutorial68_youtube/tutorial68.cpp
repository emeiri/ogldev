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

    Tutorial 68 - Volumetric Explosions
*/

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <algorithm>

#include "demolition.h"
#include "demolition_base_gl_app.h"

#define WINDOW_WIDTH  2560
#define WINDOW_HEIGHT 1440


class VolumetricExplosions : public BaseGLApp {
public:
    VolumetricExplosions() : BaseGLApp(WINDOW_WIDTH, WINDOW_HEIGHT, "Tutorial 68 - Volumetric Explosions")
    {
    }

    ~VolumetricExplosions() {}


    void Start()
    {
        std::string AssetPath = "../Content/glTF-Sample-Assets/Sponza/Sponza.glb";
        ModelLoadFlags flags;
        flags.ConvertToLeftHanded = true;
        //m_pScene = m_pRenderingSystem->CreateScene(AssetPath, flags);
        m_pScene = m_pRenderingSystem->CreateEmptyScene();
        m_pScene->SetClearColor(Vector4f(45.0f/255.0f, 40.0f/255.0f, 42.0f/255.0f, 1.0f));

        m_pScene->GetConfig()->ControlHDR(true);
        m_pScene->GetConfig()->ControlBloom(true);

        Explosion explosion;

        for (int i = 1; i <= 20; i++) {
            explosion.m_pos = glm::vec3(RandomFloatRange(-5.0f, 5.0f), RandomFloatRange(-5.0f, 5.0f), (float)(i * 10));
            explosion.m_radius = (float)i * 0.5f;
            explosion.m_displacement = RandomFloatRange(0.1f, 1.0f);
            explosion.m_noiseScale = RandomFloatRange(0.1f, 0.5f);
            explosion.m_speed = RandomFloatRange(0.05f, 0.5f);
            explosion.m_lifeTimeInSeconds = RandomFloatRange(0.75f, 2.5f);
            m_pScene->GetExplosions().push_back(explosion);
        }

        DirectionalLight DirLight;
        DirLight.Color = Vector3f(1.0f, 1.0f, 1.0f);
        DirLight.AmbientIntensity = 0.2f;
        DirLight.DiffuseIntensity = 0.8f;
        DirLight.WorldDirection = Vector3f(1.0f, -1.0f, 0.0f);
        m_pScene->GetDirLights().push_back(DirLight);

        m_pRenderingSystem->SetScene(m_pScene);

        m_pRenderingSystem->Execute();
    }


    void OnFrame(double DeltaTime)
    {
        for (Explosion& e : m_pScene->GetExplosions()) {
            if (!e.m_pauseAge) {
                e.m_age += (float)DeltaTime / e.m_lifeTimeInSeconds;
                if (e.m_age > 1.0f) {
                    e.m_age = 0.0f;
                }
            }
        }
    }


protected:
    void OnFrameGUI()
    {
        m_pScene->StartSceneGUI("Tutorial 68 - Volumetric Explosions");
        m_pScene->EndSceneGUI();
    }


private:

    Scene* m_pScene = NULL;
};



int main(int argc, char* arg[])
{
    VolumetricExplosions demo;
    demo.Start();
}
