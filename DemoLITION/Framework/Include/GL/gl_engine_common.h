/*

        Copyright 2014 Etay Meiri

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

#define COLOR_TEXTURE_UNIT                          GL_TEXTURE0
#define COLOR_TEXTURE_UNIT_INDEX                    0
#define SPECULAR_EXPONENT_UNIT                      GL_TEXTURE1
#define SPECULAR_EXPONENT_UNIT_INDEX                1
#define SHADOW_TEXTURE_UNIT                         GL_TEXTURE2
#define SHADOW_TEXTURE_UNIT_INDEX                   2
#define SHADOW_CUBE_MAP_TEXTURE_UNIT                GL_TEXTURE3
#define SHADOW_CUBE_MAP_TEXTURE_UNIT_INDEX          3
#define SHADOW_MAP_RANDOM_OFFSET_TEXTURE_UNIT       GL_TEXTURE4
#define SHADOW_MAP_RANDOM_OFFSET_TEXTURE_UNIT_INDEX 4
#define NORMAL_TEXTURE_UNIT                         GL_TEXTURE5
#define NORMAL_TEXTURE_UNIT_INDEX                   5
#define HEIGHT_TEXTURE_UNIT                         GL_TEXTURE6
#define HEIGHT_TEXTURE_UNIT_INDEX                   6
#define BRDF_LUT_TEXTURE_UNIT                       GL_TEXTURE7
#define BRDF_LUT_TEXTURE_UNIT_INDEX                 7
#define ROUGHNESS_TEXTURE_UNIT                      GL_TEXTURE8
#define ROUGHNESS_TEXTURE_UNIT_INDEX                8
#define METALLIC_TEXTURE_UNIT                       GL_TEXTURE9
#define METALLIC_TEXTURE_UNIT_INDEX                 9
#define AO_TEXTURE_UNIT                             GL_TEXTURE10
#define AO_TEXTURE_UNIT_INDEX                       10
#define EMISSIVE_TEXTURE_UNIT                       GL_TEXTURE11
#define EMISSIVE_TEXTURE_UNIT_INDEX                 11
#define SKYBOX_TEXTURE_UNIT                         GL_TEXTURE12
#define SKYBOX_TEXTURE_UNIT_INDEX                   12
#define ENVMAP_TEXTURE_UNIT                         GL_TEXTURE13
#define ENVMAP_TEXTURE_UNIT_INDEX                   13
#define IRRADIANCE_TEXTURE_UNIT                     GL_TEXTURE14
#define IRRADIANCE_TEXTURE_UNIT_INDEX               14
#define CLEARCOAT_TEXTURE_UNIT                      GL_TEXTURE15
#define CLEARCOAT_TEXTURE_UNIT_INDEX                15
#define CLEARCOAT_ROUGHNESS_TEXTURE_UNIT            GL_TEXTURE16
#define CLEARCOAT_ROUGHNESS_TEXTURE_UNIT_INDEX      16
#define CLEARCOAT_NORMAL_TEXTURE_UNIT               GL_TEXTURE17
#define CLEARCOAT_NORMAL_TEXTURE_UNIT_INDEX         17
#define PROJECTED_TEXTURE_UNIT                      GL_TEXTURE18
#define PROJECTED_TEXTURE_UNIT_INDEX                18
#define NOISE_VOLUME_TEXTURE_UNIT                   GL_TEXTURE19
#define NOISE_VOLUME_TEXTURE_UNIT_INDEX             19
#define GRADIENT_LUT_TEXTURE_UNIT                   GL_TEXTURE20
#define GRADIENT_LUT_TEXTURE_UNIT_INDEX             20

#define DEPTH_TEXTURE_UNIT                          SHADOW_TEXTURE_UNIT
#define DEPTH_TEXTURE_UNIT_INDEX                    SHADOW_TEXTURE_UNIT_INDEX