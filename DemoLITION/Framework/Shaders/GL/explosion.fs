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

#version 330

layout(location = 0) out vec4 FragColor;

uniform vec3 gCameraWorldPos;
uniform vec3 gCenter;
uniform float gRadius;
uniform sampler3D gNoiseTex;
uniform sampler2D gGradientTex;
uniform int gNumSteps = 64;
uniform int gNumOctaves = 4;
uniform float gTime = 1.0;
uniform float gNoiseScale = 1.0;
uniform float gPersistence = 0.5;
uniform float gLacunarity = 2.0;
uniform float gDisplacement = 0.5;
uniform float gSpeed = 1.0;
uniform float gAge = 0.0;
uniform int gHeatMap = 0;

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


float FractalNoise(vec3 pos)
{
    vec3 Animation = vec3(0.0, -gSpeed * gTime, 0.0);
    vec3 uvw = pos * gNoiseScale + Animation;
    float Amplitude = 1.0;
    float noiseValue = 0;
    float Total = 0.0;

    for (int i = 0 ; i < gNumOctaves ; i++) {
        float noise = texture(gNoiseTex, uvw).r;
        noiseValue += Amplitude * noise;
        Total += Amplitude;
        Amplitude *= gPersistence;
        uvw *= gLacunarity;
    }

    return noiseValue / Total;
}


void main()
{
    vec3 O = gCameraWorldPos;
    vec3 D = normalize(WorldPos - gCameraWorldPos);
    float BoundingRadius = gRadius + gDisplacement; // the bounding radius of the sphere with displacement
    float tNear, tFar;

    if (!IntersectSphere(O, D, gCenter, BoundingRadius, tNear, tFar)) {
        discard;
    }

    vec3 Color = vec3(0.0);
    float alpha = 0.0;
    float Fade = 1.0 - smoothstep(0.8, 1.0, gAge);
    float s = tNear;
    float MinStep = 0.01 * gRadius; // minimum step size to avoid artifacts
    float InsideStep = 2 * BoundingRadius / float(gNumSteps);
    int MaxIterations = 2 * gNumSteps;

    int i;
    
    for (i = 0; i < MaxIterations && s < tFar; i++) {
        vec3 p = O + D * s;
        float n = FractalNoise(p);
        float d = length(p - gCenter) - gRadius - n * gDisplacement;

        if (d > 0.0) {
            s += max(d * 0.6, MinStep); // jump forward if outside the surface
        }
        else {
            float t = clamp(n * 0.8 + 0.5 - gAge * 0.6, 0.0, 1.0);  
            vec4 Gradient = texture(gGradientTex, vec2(t, 0.5));            
            Gradient.a *= Fade;
            Color += (1 - alpha) * Gradient.a * Gradient.rgb; 
            alpha += (1 - alpha) * Gradient.a; 
            if (alpha > 0.99) {
                break;
            }
            s += InsideStep;
        }
    }

    if (gHeatMap == 1) {
        float h = float(i) / float(MaxIterations);
        FragColor = vec4(mix(vec3(0.0, 0.0, 1.0), vec3(1.0, 0.0, 0.0), h), 1.0);
        return;
    }

    if (alpha <= 0.0) {
        discard;
    }

    FragColor = vec4(Color, alpha);
}
