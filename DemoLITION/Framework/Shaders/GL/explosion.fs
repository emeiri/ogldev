/*

        Copyright 2024 Etay Meiri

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

#version 330

layout(location = 0) out vec4 FragColor;

uniform vec3 gCameraWorldPos;
uniform vec3 gCenter;
uniform float gRadius;      // m_radius + m_displacement (the bounding radius)
uniform sampler3D gNoiseTex;

in vec3 WorldPos;


// O - Camera pos
// D - vector from camera to pixel
bool IntersectSphere(vec3 O, vec3 D, vec3 C, float R, out float tNear, out float tFar)
{
    vec3 L = O - C;
    float b = dot(L, D);
    float c = dot(L, L) - R * R;
    float h = b * b - c;

    if (h < 0.0) {
        return false;               // miss
    }

    h = sqrt(h);
    tNear = -b - h;
    tFar  = -b + h;

    if (tFar < 0.0) {
        return false;               // sphere is behind the camera
    }

    tNear = max(tNear, 0.0);        // camera inside the sphere
    return true;
}

void main()
{
    vec3 O = gCameraWorldPos;
    vec3 D = normalize(WorldPos - gCameraWorldPos);
    float tNear, tFar;

    if (!IntersectSphere(O, D, gCenter, gRadius, tNear, tFar)) {
        discard;
    }

    // Step 1: fixed-step march from tNear to tFar
    const int NUM_STEPS = 64;
    float StepSize = (tFar - tNear) / float(NUM_STEPS);    

    for (int i = 0; i < NUM_STEPS; i++) {
        vec3 p = O + D * (tNear + (float(i) + 0.5) * StepSize);
        float noise = texture(gNoiseTex, p).r;
        float d = length(p - gCenter) - gRadius;     // the "real" sphere SDF goes here
        if (d < 0.0) {
            FragColor = vec4(noise, noise, noise, 1.0);
            return;
        }
    }

    discard;
}
