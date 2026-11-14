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
    GET_UNIFORM(gCenter);
    GET_UNIFORM(gRadius);
    GET_UNIFORM(gNoiseTex);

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

