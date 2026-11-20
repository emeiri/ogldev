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


#include "GL/gl_explosion_technique.h"


bool ExplosionTechnique::Init()
{
    if (!Technique::Init()) {
        return false;
    }

    if (!AddShader(GL_VERTEX_SHADER, "Framework/Shaders/GL/explosion.vs")) {
        return false;
    }

    if (!AddShader(GL_FRAGMENT_SHADER, "Framework/Shaders/GL/explosion.fs")) {
        return false;
    }

    if (!Finalize()) {
        return false;
    }

    GET_UNIFORM(gWVP);
    GET_UNIFORM(gWorld);
    GET_UNIFORM(gCameraWorldPos);
    GET_UNIFORM(gNumSteps);
    GET_UNIFORM(gNumOctaves);
    GET_UNIFORM(gPersistence);
    GET_UNIFORM(gLacunarity);
    GET_UNIFORM(gCenter);
    GET_UNIFORM(gRadius);
    GET_UNIFORM(gBoundingRadius);
    GET_UNIFORM(gNoiseTex);
    GET_UNIFORM(gGradientTex);
    GET_UNIFORM(gTime);
    GET_UNIFORM(gDisplacement);
    GET_UNIFORM(gNoiseScale);
    GET_UNIFORM(gHalfBoxSize);
    GET_UNIFORM(gTorusRadii);
    GET_UNIFORM(gSpeed);
    GET_UNIFORM(gAge);
    GET_UNIFORM(gHeatMap);
    GET_UNIFORM(gDepthTex);
    GET_UNIFORM(gInvViewProj);
    GET_UNIFORM(gShape);
    GET_UNIFORM(gConeHeight);
    GET_UNIFORM(gSelfShadowNumSteps);
    GET_UNIFORM(gSelfShadowAbsorption);
    GET_UNIFORM(gSelfShadowAmbient);
    GET_UNIFORM(gLightDir);
    GET_UNIFORM(gLightColor);

    return InitCommon();
}


bool ExplosionTechnique::InitCommon()
{
    return true;
}


void ExplosionTechnique::SetWVP(const Matrix4f& WVP)
{
    glUniformMatrix4fv(m_gWVPLoc, 1, GL_TRUE, (const GLfloat*)WVP.m);
}


void ExplosionTechnique::SetWorld(const Matrix4f& World)
{
    glUniformMatrix4fv(m_gWorldLoc, 1, GL_TRUE, (const GLfloat*)World.m);
}


void ExplosionTechnique::SetCameraWorldPos(const Vector3f& CameraWorldPos)
{
    glUniform3f(m_gCameraWorldPosLoc, CameraWorldPos.x, CameraWorldPos.y, CameraWorldPos.z);
}


void ExplosionTechnique::SetNumSteps(int NumSteps)
{
    glUniform1i(m_gNumStepsLoc, NumSteps);
}


void ExplosionTechnique::SetNumOctaves(int NumOctaves)
{
    glUniform1i(m_gNumOctavesLoc, NumOctaves);
}


void ExplosionTechnique::SetPersistence(float Persistence)
{
    glUniform1f(m_gPersistenceLoc, Persistence);
}


void ExplosionTechnique::SetLacunarity(float Lacunarity)
{
    glUniform1f(m_gLacunarityLoc, Lacunarity);
}


void ExplosionTechnique::SetCenter(const Vector3f& Center)
{
    glUniform3f(m_gCenterLoc, Center.x, Center.y, Center.z);
}


void ExplosionTechnique::SetRadius(float Radius)
{
    glUniform1f(m_gRadiusLoc, Radius);
}


void ExplosionTechnique::SetNoiseTexUnit(unsigned int TextureUnit)
{
    glUniform1i(m_gNoiseTexLoc, TextureUnit);
}


void ExplosionTechnique::SetGradientTexUnit(unsigned int TextureUnit)
{
    glUniform1i(m_gGradientTexLoc, TextureUnit);
}


void ExplosionTechnique::SetDepthTexUnit(unsigned int TextureUnit)
{
    glUniform1i(m_gDepthTexLoc, TextureUnit);
}


void ExplosionTechnique::SetTime(float Time)
{
    glUniform1f(m_gTimeLoc, Time);
}


void ExplosionTechnique::SetDisplacement(float Displacement)
{
    glUniform1f(m_gDisplacementLoc, Displacement);
}


void ExplosionTechnique::SetNoiseScale(float NoiseScale)
{
    glUniform1f(m_gNoiseScaleLoc, NoiseScale);
}


void ExplosionTechnique::SetSpeed(float Speed)
{
    glUniform1f(m_gSpeedLoc, Speed);
}


void ExplosionTechnique::SetAge(float Age)
{
    glUniform1f(m_gAgeLoc, Age);
}


void ExplosionTechnique::SetHeatMap(bool HeatMapEnabled)
{
    glUniform1i(m_gHeatMapLoc, HeatMapEnabled ? 1 : 0);
}


void ExplosionTechnique::SetInvViewProj(const Matrix4f& InvViewProj)
{
    glUniformMatrix4fv(m_gInvViewProjLoc, 1, GL_TRUE, (const GLfloat*)InvViewProj.m);
}


void ExplosionTechnique::SetShape(ExplosionShape Shape)
{
    glUniform1i(m_gShapeLoc, (int)Shape);
}


void ExplosionTechnique::SetConeHeight(float ConeHeight)
{
    glUniform1f(m_gConeHeightLoc, ConeHeight);
}


void ExplosionTechnique::SetBoundingRadius(float BoundingRadius)
{
    glUniform1f(m_gBoundingRadiusLoc, BoundingRadius);
}


void ExplosionTechnique::SetBoxSize(const glm::vec3& BoxSize)
{
    // The GUI shows the full size but the shader expects half size for the SDF calculation
    glUniform3f(m_gHalfBoxSizeLoc, BoxSize.x / 2.0f, BoxSize.y / 2.0f, BoxSize.z / 2.0f);
}


void ExplosionTechnique::SetTorusRadii(const glm::vec2& TorusRadii)
{
    glUniform2f(m_gTorusRadiiLoc, TorusRadii.x, TorusRadii.y);
}


void ExplosionTechnique::SetSelfShadowing(int NumSteps, float Absorption, float Ambient)
{
    glUniform1i(m_gSelfShadowNumStepsLoc, NumSteps);
    glUniform1f(m_gSelfShadowAbsorptionLoc, Absorption);
    glUniform1f(m_gSelfShadowAmbientLoc, Ambient);
}


void ExplosionTechnique::SetLightDir(const glm::vec3& LightDir)
{
    if (LightDir.x != 0.0f || LightDir.y != 0.0f || LightDir.z != 0.0f) {
        glm::vec3 NormalizedLightDir = -glm::normalize(LightDir);
        glUniform3f(m_gLightDirLoc, NormalizedLightDir.x, NormalizedLightDir.y, NormalizedLightDir.z);
    }
}


void ExplosionTechnique::SetLightColor(const glm::vec3& LightColor)
{
    glUniform3f(m_gLightColorLoc, LightColor.x, LightColor.y, LightColor.z);
}