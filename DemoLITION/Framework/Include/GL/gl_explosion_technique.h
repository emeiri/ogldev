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

#include "ogldev_math_3d.h"
#include "technique.h"
#include "demolition_scene.h"

class ExplosionTechnique : public Technique
{
public:

    ExplosionTechnique() {}

    virtual bool Init();

    void SetWVP(const Matrix4f& WVP);
    void SetWorld(const Matrix4f& World);
    void SetCameraWorldPos(const Vector3f& CameraWorldPos);
    void SetNumSteps(int NumSteps);
    void SetNumOctaves(int NumOctaves);
    void SetPersistence(float Persistence);
    void SetLacunarity(float Lacunarity);
    void SetCenter(const Vector3f& Center);
    void SetRadius(float Radius);
    void SetBoundingRadius(float BoundingRadius);
    void SetNoiseTexUnit(unsigned int TextureUnit);
    void SetGradientTexUnit(unsigned int TextureUnit);
    void SetDepthTexUnit(unsigned int TextureUnit);
    void SetTime(float Time);
    void SetDisplacement(float Displacement);
    void SetNoiseScale(float NoiseScale);
    void SetSpeed(float Speed);
    void SetAge(float Age);
    void SetHeatMap(bool HeatMapEnabled);
    void SetInvViewProj(const Matrix4f& InvViewProj);
    void SetShape(ExplosionShape Shape);
    void SetConeHeight(float ConeHeight);
    void SetBoxSize(const glm::vec3& BoxSize);
    void SetTorusRadii(const glm::vec2& TorusRadii);
    void SetSelfShadowing(int NumSteps, float Absorption, float Ambient);
    void SetLightDir(const glm::vec3& LightDir);
    void SetLightColor(const glm::vec3& LightColor);

private:
    bool InitCommon();

    DEF_LOC(gWVP);
    DEF_LOC(gWorld);
    DEF_LOC(gCameraWorldPos);
    DEF_LOC(gNumSteps);
    DEF_LOC(gNumOctaves);
    DEF_LOC(gPersistence);
    DEF_LOC(gLacunarity);
    DEF_LOC(gCenter);
    DEF_LOC(gRadius);
    DEF_LOC(gBoundingRadius);
    DEF_LOC(gNoiseTex);
    DEF_LOC(gGradientTex);
    DEF_LOC(gTime);
    DEF_LOC(gDisplacement);
    DEF_LOC(gNoiseScale);
    DEF_LOC(gSpeed);
    DEF_LOC(gAge);
    DEF_LOC(gHeatMap);
    DEF_LOC(gDepthTex);
    DEF_LOC(gInvViewProj);
    DEF_LOC(gShape);
    DEF_LOC(gConeHeight);
    DEF_LOC(gHalfBoxSize);
    DEF_LOC(gTorusRadii);
    DEF_LOC(gSelfShadowNumSteps);
    DEF_LOC(gSelfShadowAbsorption);
    DEF_LOC(gSelfShadowAmbient);
    DEF_LOC(gLightDir);
    DEF_LOC(gLightColor);
};

