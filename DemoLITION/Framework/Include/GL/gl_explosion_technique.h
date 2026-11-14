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
#include "ogldev_util.h"
#include "technique.h"

class ExplosionTechnique : public Technique
{
public:
    ExplosionTechnique() {}

    virtual bool Init();

    void SetWVP(const Matrix4f& WVP);
    void SetWorld(const Matrix4f& World);
    void SetCameraWorldPos(const Vector3f& CameraWorldPos);
    void SetCenter(const Vector3f& Center);
    void SetRadius(float Radius);
    void SetNoiseTexUnit(unsigned int TextureUnit);

private:
    bool InitCommon();

    DEF_LOC(gWVP);
    DEF_LOC(gWorld);
    DEF_LOC(gCameraWorldPos);
    DEF_LOC(gCenter);
    DEF_LOC(gRadius);
    DEF_LOC(gNoiseTex);
};

