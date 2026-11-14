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

#version 450

struct Vertex {
    float Position[3];
    float inTexCoord0[2];
    float inTexCoord1[2];
    float Normal[3];
    float Tangent[3];
    float Bitangent[3];
    float Color[4];
};

layout(std430, binding = 0) restrict readonly buffer Vertices {
    Vertex in_Vertices[];
};

uniform mat4 gWVP = mat4(1.0);
uniform mat4 gWorld = mat4(1.0);

out vec3 WorldPos;

void main()
{
    Vertex v = in_Vertices[gl_VertexID];
    vec4 Pos4 = vec4(v.Position[0], v.Position[1], v.Position[2], 1.0);
    WorldPos = (gWorld * Pos4).xyz;
    gl_Position = gWVP * Pos4;
}
