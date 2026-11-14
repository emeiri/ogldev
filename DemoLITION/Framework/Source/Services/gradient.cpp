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


#include <vector>
#include <glm/glm.hpp>
#include <cassert>

struct GradientStop {
    float Position;   // Normalized noise value [0.0, 1.0]
    glm::vec4 Color;  // RGBA floats (RGB > 1.0 triggers HDR bloom)
};

void CreateFireGradient(std::vector<glm::vec4>& GradientLUT, int Size)
{
    assert(Size > 0);

    // Key colours ordered from lowest noise value (0.0) to highest (1.0)
    std::vector<GradientStop> Stops = {
        { 0.00f, glm::vec4(0.00f, 0.00f, 0.00f, 0.00f) }, // Empty / fully transparent edge
        { 0.20f, glm::vec4(0.05f, 0.05f, 0.05f, 0.25f) }, // Dark smoke with low alpha
        { 0.45f, glm::vec4(0.80f, 0.10f, 0.02f, 0.85f) }, // Deep red outer flame
        { 0.65f, glm::vec4(1.00f, 0.45f, 0.05f, 0.95f) }, // Bright orange mid flame
        { 0.85f, glm::vec4(1.50f, 1.20f, 0.20f, 1.00f) }, // Intense yellow (starts exceeding 1.0)
        { 1.00f, glm::vec4(3.00f, 2.80f, 2.20f, 1.00f) }  // White-hot core (> 1.0 for HDR bloom)
    };

    GradientLUT.resize(Size);

    for (int i = 0; i < Size; ++i) {
        // Map pixel index [0, Size - 1] to [0.0, 1.0]
        float t = (Size > 1) ? (float)(i) / (Size - 1) : 0.0f;

        // Clamp to boundary stops if outside range
        if (t <= Stops.front().Position) {
            GradientLUT[i] = Stops.front().Color;
            continue;
        }

        if (t >= Stops.back().Position) {
            GradientLUT[i] = Stops.back().Color;
            continue;
        }

        // Find the two key stops surrounding 't' and interpolate
        for (size_t s = 0; s < Stops.size() - 1; ++s) {
            const GradientStop& Current = Stops[s];
            const GradientStop& Next = Stops[s + 1];

            if (t >= Current.Position && t <= Next.Position) {
                float Range = Next.Position - Current.Position;
                float Local = (Range > 0.0f) ? (t - Current.Position) / Range : 0.0f;

                GradientLUT[i] = glm::mix(Current.Color, Next.Color, Local);
                break;
            }
        }
    }
}
