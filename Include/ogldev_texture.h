/*

        Copyright 2011 Etay Meiri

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

#ifndef TEXTURE_H
#define TEXTURE_H

#include <string>

#include <GL/glew.h>
#include "gli/gli.hpp"

struct GLTextureConfig {
    GLenum m_wrapMode = GL_REPEAT;
    int m_numChannels = 0;
    bool m_isFloat = false;
    bool m_genMipmaps = true;
   // GLenum m_internalFormat = GL_RGBA;
};


class BaseTexture
{
protected:
    BaseTexture() {}

    GLenum m_textureTarget = 0;
    GLuint m_textureObj = 0;

    bool m_isKTX = false;
    gli::gl::format m_ktxFormat;    
};

class Texture : public BaseTexture
{
public:
    Texture(GLenum TextureTarget, const std::string& FileName, GLTextureConfig* pConfig = NULL);

    Texture(GLenum TextureTarget, GLTextureConfig* pConfig = NULL);

    // Should be called once to load the texture
    bool Load(bool IsSRGB = false);

    void Load(const std::string& Filename, bool IsSRGB = false);

    void Load(unsigned int BufferSize, const void* pImageData, bool IsSRGB);

    void Load(int Width, int Height, int BPP, const void* pImageData);

    void Load3D(int Depth,int Width, int Height, int BPP, const void* pImageData);

    void LoadRaw(int Width, int Height, int BPP, const void* pImageData, bool IsSRGB);

    void LoadF32(int Width, int Height, const float* pImageData);

    void Update(const void* pImageData);

    // Must be called at least once for the specific texture unit
    void Bind(GLenum TextureUnit);

    void GetImageSize(int& ImageWidth, int& ImageHeight)
    {
        ImageWidth = m_imageWidth;
        ImageHeight = m_imageHeight;
    }

    GLuint GetTexture() const { return m_textureObj; }

    GLuint64 GetBindlessHandle() const { return m_bindlessHandle; }

private:
    void LoadInternal(const void* pImageData, bool IsSRGB);
    void LoadInternalNonDSA(const void* pImageData, bool IsSRGB);
    void LoadInternalDSA(const void* pImageData, bool IsSRGB);

    void BindInternalNonDSA(GLenum TextureUnit);
    void BindInternalDSA(GLenum TextureUnit);

    std::string m_fileName;
    GLuint64 m_bindlessHandle = -1;
    int m_imageDepth = 0;  // For 3D textures
    int m_imageWidth = 0;
    int m_imageHeight = 0;
    int m_imageBPP = 0;
    GLTextureConfig m_config;
};


#endif  /* TEXTURE_H */
