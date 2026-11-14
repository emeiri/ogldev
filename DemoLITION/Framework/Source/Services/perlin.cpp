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

#include <glm/glm.hpp>
#include <glm/gtc/noise.hpp>

#include "3rdparty/stb_image_write.h"

#include "ogldev_util.h"
#include "Services/perlin.h"


void CreatePerlinMap(const PerlinConfig& Config, std::vector<float>& HeightMap)
{
    HeightMap.resize(Config.width * Config.height);

    std::vector<glm::vec2> OctaveOffsets(Config.octaves);
    srand(Config.seed);

    for (int i = 0; i < Config.octaves; i++) {
        float offsetX = (float)(rand() % 200000 - 100000);
        float offsetY = (float)(rand() % 200000 - 100000);
        OctaveOffsets[i] = glm::vec2(offsetX, offsetY);
    }

    float MinValue = std::numeric_limits<float>::max();
    float MaxValue = std::numeric_limits<float>::lowest();

    float SafeScale = Config.scale;
    if (SafeScale <= 0.0f) {
        SafeScale = 0.0001f;
    }

    for (int row = 0; row < Config.height; row++) {
        for (int col = 0; col < Config.width; col++) {

            float Sum = 0.0f;
            float Freq = 1.0f;
            float Amplitude = 1.0f;

            for (int Oct = 0; Oct < Config.octaves; Oct++) {
                float SampleX = col / SafeScale * Freq + OctaveOffsets[Oct].x;
                float SampleY = row / SafeScale * Freq + OctaveOffsets[Oct].y;

                float p = glm::perlin(glm::vec2(SampleX, SampleY)) * Amplitude;

                Sum += p;

                Freq *= Config.lacunarity;
                Amplitude *= Config.persistence;
            }

            HeightMap[row * Config.width + col] = Sum;

            MinValue = std::min(MinValue, Sum);
            MaxValue = std::max(MaxValue, Sum);
        }
    }

    if (MaxValue != MinValue) {
        float Range = MaxValue - MinValue;
        for (int i = 0; i < HeightMap.size(); ++i) {
            float NormalizedHeight = (HeightMap[i] - MinValue) / Range;
            HeightMap[i] = NormalizedHeight;
        }
    }   
}


void CreateNoiseVolume(int Size, std::vector<float>& NoiseVolume, bool Normalize)
{
    NoiseVolume.resize(Size * Size * Size);

    float MinValue = std::numeric_limits<float>::max();
    float MaxValue = std::numeric_limits<float>::lowest();

    const float Features = 4.0f;            // noise cells across one tile
    glm::vec3 Period(Features);

    for (int z = 0; z < Size; z++) {
        for (int y = 0; y < Size; y++) {
            for (int x = 0; x < Size; x++) {
                glm::vec3 p = glm::vec3(x, y, z) * (Features / Size);
                float Val = glm::perlin(p, Period);
                NoiseVolume[(z * Size + y) * Size + x] = Val;

                MinValue = std::min(MinValue, Val);
                MaxValue = std::max(MaxValue, Val);
            }
        }
    }

    if (Normalize && (MaxValue != MinValue)) {
        float Range = MaxValue - MinValue;
        for (int i = 0; i < NoiseVolume.size(); ++i) {
            float NormalizedHeight = (NoiseVolume[i] - MinValue) / Range;
            NoiseVolume[i] = NormalizedHeight;
        }
    }
}
