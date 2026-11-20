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

// Must be in sync with demolition_scene.h
#define SHAPE_SPHERE 0
#define SHAPE_CONE 1
#define SHAPE_CYLINDER 2
#define SHAPE_BOX 3
#define SHAPE_TORUS 4
#define SHAPE_CLUSTER 5

layout(location = 0) out vec4 FragColor;

uniform vec3 gCameraWorldPos;
uniform vec3 gCenter;
uniform float gRadius;
uniform float gBoundingRadius;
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
uniform int gShape = SHAPE_SPHERE;
uniform float gConeHeight = 1.0;
uniform vec3 gHalfBoxSize = vec3(1.0);
uniform vec2 gTorusRadii = vec2(1.0, 0.5);
uniform vec3 gLightDir;
uniform vec3 gLightColor;
uniform int gSelfShadowNumSteps = 0;
uniform float gSelfShadowAbsorption = 0.0;
uniform float gSelfShadowAmbient = 0.0;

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
bool CalcSphereIntersection(vec3 O, vec3 D, vec3 C, float R, out float tNear, out float tFar)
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


// h = half height, r1 = bottom radius, r2 = top radius (0 for a cone)
// Code by Inigo Quilez: https://iquilezles.org/articles/distfunctions/
float CappedConeDistance(vec3 p, float h, float r1, float r2)
{
    vec2 q  = vec2(length(p.xz), p.y);
    vec2 k1 = vec2(r2, h);
    vec2 k2 = vec2(r2 - r1, 2.0 * h);
    vec2 ca = vec2(q.x - min(q.x, (q.y < 0.0) ? r1 : r2), abs(q.y) - h);
    vec2 cb = q - k1 + k2 * clamp(dot(k1 - q, k2) / dot(k2, k2), 0.0, 1.0);
    float s = (cb.x < 0.0 && ca.y < 0.0) ? -1.0 : 1.0;
    return s * sqrt(min(dot(ca, ca), dot(cb, cb)));
}


// h = half height, r = radius
// Code by Inigo Quilez: https://iquilezles.org/articles/distfunctions/
float CappedCylinderDistance(vec3 p, float h, float r)
{
    vec2 d = abs(vec2(length(p.xz), p.y)) - vec2(r, h);
    return min(max(d.x, d.y), 0.0) + length(max(d, 0.0));
}


// b - half size of box
// Code by Inigo Quilez: https://iquilezles.org/articles/distfunctions/
float BoxDistance(vec3 p, vec3 b)
{
    vec3 q = abs(p) - b;
    return length(max(q,0.0)) + min(max(q.x,max(q.y,q.z)),0.0);
}


// Code by Inigo Quilez: https://iquilezles.org/articles/distfunctions/
float TorusDistance(vec3 p, vec2 t)
{
    vec2 q = vec2(length(p.xz) - t.x, p.y);
    return length(q) - t.y;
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


float ShapeDistance(vec3 p)          // p relative to the centre
{
    float Dist = 0.0;

    switch (gShape) {
    case SHAPE_CONE: 
        Dist = CappedConeDistance(p, gConeHeight, gRadius, 0.0);
        break;

    case SHAPE_CYLINDER: 
        Dist = CappedCylinderDistance(p, gConeHeight, gRadius); 
        break;

    case SHAPE_BOX:
        Dist = BoxDistance(p, gHalfBoxSize);
        break;

    case SHAPE_TORUS:
        Dist = TorusDistance(p, gTorusRadii);
        break;

    default:         
        Dist = length(p) - gRadius;
    }

    return Dist;
}


float LightTransmittance(vec3 p)
{
    // How far until we leave the bounding sphere toward the light
    float tN, tF;
    CalcSphereIntersection(p, gLightDir, gCenter, gBoundingRadius, tN, tF);
    float StepLen = tF / float(gSelfShadowNumSteps);

    float Density = 0.0;
    for (int j = 1; j <= gSelfShadowNumSteps; j++) {
        vec3 q = p + gLightDir * (StepLen * float(j));
        float d = ShapeDistance(q - gCenter) - FractalNoise(q) * gDisplacement;
        Density += clamp(-d / (0.1 * gBoundingRadius), 0.0, 1.0);   // soft "how far inside"
    }

    return exp(-gSelfShadowAbsorption * Density * StepLen);   // Beer-Lambert
}



void main()
{
    vec3 O = gCameraWorldPos;
    vec3 D = normalize(WorldPos - gCameraWorldPos);
    float tNear, tFar;

    if (!CalcSphereIntersection(O, D, gCenter, gBoundingRadius, tNear, tFar)) {
        discard;
    }

    vec3 Color = vec3(0.0);
    float alpha = 0.0;
    float Fade = 1.0 - smoothstep(0.8, 1.0, gAge);
    float s = tNear;
    float MinStep = 0.01 * gBoundingRadius; // minimum step size to avoid artifacts
    float InsideStep = 2 * gBoundingRadius / float(gNumSteps);
    int MaxIterations = 2 * gNumSteps;
    vec3 WorldPosFromDepth = ReconstructWorldPosFromPixel(ivec2(gl_FragCoord.xy), vec2(textureSize(gDepthTex, 0)));
    float tMax = min(tFar, length(WorldPosFromDepth - O));
    if (tMax <= tNear) {
        discard; // the pixel is occluded by geometry in front of the explosion
    }

    int i;

    for (i = 0; i < MaxIterations && s <= tMax; i++) {
        vec3 p = O + D * s;
        float n = FractalNoise(p);
        float d = ShapeDistance(p - gCenter) - n * gDisplacement;

        if (d > 0.0) {
            s += max(d * 0.6, MinStep); // jump forward if outside the surface
        }
        else {
            float t = clamp(n * 0.8 + 0.5 - gAge * 0.6, 0.0, 1.0);  
            vec4 Gradient = texture(gGradientTex, vec2(t, 0.5));            
            Gradient.a *= Fade;
            vec3 Sample = Gradient.rgb;

            if (gSelfShadowNumSteps > 0) {
                float T = LightTransmittance(p);
                vec3 SmokeAlbedo = vec3(0.2);
                vec3 Smoke = SmokeAlbedo * gLightColor * (gSelfShadowAmbient + (1.0 - gSelfShadowAmbient) * T);
                float Emissive = smoothstep(0.2, 0.45, t);
                Sample = mix(Smoke, Gradient.rgb, Emissive);
            }

            Color += (1 - alpha) * Gradient.a * Sample; 
            alpha += (1 - alpha) * Gradient.a; 

            if (alpha > 0.99 || s >= tMax) {
                break;
            }

            s = min(s + InsideStep, tMax);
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
