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
uniform sampler2D gDepthTex;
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
uniform mat4 gInvViewProj;

in vec3 WorldPos;

vec3 ReconstructWorldPosFromPixel(ivec2 pixelCoord, vec2 screenSize)
{
    // 1. Fetch exact depth texel without filtering or UV normalization
    float depth = texelFetch(gDepthTex, pixelCoord, 0).r;

    // 2. Convert pixel center to UV, then to NDC [-1, 1]
    vec2 uv = (vec2(pixelCoord) + 0.5) / screenSize;
    vec4 clipPos = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);

    // 3. Transform and perspective divide
    vec4 worldPos = gInvViewProj * clipPos;
    return worldPos.xyz / worldPos.w;
}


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
    vec3 WorldPosFromDepth = ReconstructWorldPosFromPixel(ivec2(gl_FragCoord.xy), vec2(textureSize(gDepthTex, 0)));
    float tMax = min(tFar, length(WorldPosFromDepth - O));
    if (tMax <= tNear) {
        discard; // the pixel is occluded by geometry in front of the explosion
    }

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
            s = min(s, tMax);
        }
    }    

   // FragColor = vec4(WorldPosFromDepth, 1.0);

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
