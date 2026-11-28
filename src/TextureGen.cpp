#include "TextureGen.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace
{
constexpr int kTextureSize = 512;
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
constexpr GLenum GL_TEXTURE_MAX_ANISOTROPY_EXT = 0x84FE;
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
constexpr GLenum GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT = 0x84FF;
#endif

float Smooth(float value)
{
    return value * value * (3.0f - 2.0f * value);
}

int WrapCoordinate(int value, int period)
{
    const int remainder = value % period;
    return remainder < 0 ? remainder + period : remainder;
}

float TileableValueNoise(float x, float y, const int period, int seed)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fractionX = Smooth(x - static_cast<float>(x0));
    const float fractionY = Smooth(y - static_cast<float>(y0));
    const int wrappedX0 = WrapCoordinate(x0, period);
    const int wrappedY0 = WrapCoordinate(y0, period);
    const int wrappedX1 = WrapCoordinate(x0 + 1, period);
    const int wrappedY1 = WrapCoordinate(y0 + 1, period);
    const float a = TextureGen::Hash(wrappedX0, wrappedY0, seed);
    const float b = TextureGen::Hash(wrappedX1, wrappedY0, seed);
    const float c = TextureGen::Hash(wrappedX0, wrappedY1, seed);
    const float d = TextureGen::Hash(wrappedX1, wrappedY1, seed);
    const float lower = a + (b - a) * fractionX;
    const float upper = c + (d - c) * fractionX;
    return lower + (upper - lower) * fractionY;
}

float TileableFbm(float x, float y, const int basePeriod, const int octaves, int seed)
{
    float result = 0.0f;
    float amplitude = 0.5f;
    float normalization = 0.0f;
    int period = basePeriod;
    for (int octave = 0; octave < octaves; ++octave)
    {
        result += TileableValueNoise(x, y, period, seed + octave * 19) * amplitude;
        normalization += amplitude;
        x *= 2.0f;
        y *= 2.0f;
        period *= 2;
        amplitude *= 0.5f;
    }
    return normalization > 0.0f ? result / normalization : 0.0f;
}

GLuint UploadTexture(const std::vector<std::uint8_t>& pixels)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kTextureSize, kTextureSize, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    if (glfwExtensionSupported("GL_EXT_texture_filter_anisotropic") == GLFW_TRUE)
    {
        float maximumAnisotropy = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maximumAnisotropy);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        std::min(16.0f, maximumAnisotropy));
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

void WritePixel(std::vector<std::uint8_t>& pixels, int x, int y, const glm::vec3& color)
{
    const int offset = (y * kTextureSize + x) * 4;
    pixels[offset] = static_cast<std::uint8_t>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f);
    pixels[offset + 1] = static_cast<std::uint8_t>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f);
    pixels[offset + 2] = static_cast<std::uint8_t>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f);
    pixels[offset + 3] = 255;
}
}

namespace TextureGen
{
float Hash(int x, int y, int seed)
{
    std::uint32_t value = static_cast<std::uint32_t>(x) * 374761393u
        + static_cast<std::uint32_t>(y) * 668265263u
        + static_cast<std::uint32_t>(seed) * 2246822519u;
    value = (value ^ (value >> 13u)) * 1274126177u;
    value ^= value >> 16u;
    return static_cast<float>(value) / static_cast<float>(0xFFFFFFFFu);
}

float ValueNoise(float x, float y, int seed)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fractionX = Smooth(x - static_cast<float>(x0));
    const float fractionY = Smooth(y - static_cast<float>(y0));
    const float a = Hash(x0, y0, seed);
    const float b = Hash(x0 + 1, y0, seed);
    const float c = Hash(x0, y0 + 1, seed);
    const float d = Hash(x0 + 1, y0 + 1, seed);
    const float lower = a + (b - a) * fractionX;
    const float upper = c + (d - c) * fractionX;
    return lower + (upper - lower) * fractionY;
}

float Fbm(float x, float y, int octaves, int seed)
{
    float result = 0.0f;
    float amplitude = 0.5f;
    float normalization = 0.0f;
    for (int octave = 0; octave < octaves; ++octave)
    {
        result += ValueNoise(x, y, seed + octave * 19) * amplitude;
        normalization += amplitude;
        x *= 2.03f;
        y *= 2.03f;
        amplitude *= 0.5f;
    }
    return normalization > 0.0f ? result / normalization : 0.0f;
}

GLuint CreateWallpaper()
{
    std::vector<std::uint8_t> pixels(kTextureSize * kTextureSize * 4);
    const glm::vec3 base(0.80f, 0.74f, 0.48f);
    for (int y = 0; y < kTextureSize; ++y)
    {
        for (int x = 0; x < kTextureSize; ++x)
        {
            const float stripe = x % 64 < 2 ? 0.955f : 1.0f;
            const float panelVariation = 0.975f + 0.025f * Hash(x / 64, y / 96, 53);
            const float threads = 0.985f + 0.015f * Hash(x, y / 3, 31);
            const float stains = Fbm(x / 74.0f, y / 64.0f, 5, 13);
            const float stainDarkening = 0.85f + 0.15f * stains;
            const float dripField = Fbm(x / 4.0f, y / 155.0f, 3, 67);
            const float drip = dripField > 0.63f ? 0.93f : 1.0f;
            const float speckle = Hash(x, y, 101) > 0.994f ? 0.93f : 1.0f;
            const float baseboard = y < static_cast<int>(kTextureSize * 0.12f) ? 0.72f : 1.0f;
            const float baseboardGrain = y < static_cast<int>(kTextureSize * 0.12f)
                ? 0.92f + 0.08f * Hash(x / 2, y, 89) : 1.0f;
            glm::vec3 color = base * stripe * panelVariation * threads
                * stainDarkening * drip * speckle * baseboard * baseboardGrain;
            if (y == static_cast<int>(kTextureSize * 0.12f))
            {
                color *= 0.58f;
            }
            else if (y == static_cast<int>(kTextureSize * 0.12f) + 1)
            {
                color *= 0.74f;
            }
            WritePixel(pixels, x, y, color);
        }
    }
    return UploadTexture(pixels);
}

GLuint CreateCarpet()
{
    std::vector<std::uint8_t> pixels(kTextureSize * kTextureSize * 4);
    const glm::vec3 base(0.43f, 0.335f, 0.17f);
    for (int y = 0; y < kTextureSize; ++y)
    {
        for (int x = 0; x < kTextureSize; ++x)
        {
            const float grain = 0.66f + 0.58f * Hash(x, y, 29);
            const float broad = TileableValueNoise(x / 256.0f, y / 256.0f, 2, 7);
            const float lowFrequency = TileableFbm(x / 64.0f, y / 64.0f, 8, 4, 7);
            const float fiber = x % 4 == 0 ? 0.94f : (y % 4 == 0 ? 1.025f : 1.0f);
            const float darkFleck = Hash(x, y, 151) > 0.997f ? 0.82f : 1.0f;
            const float broadVariation = 0.94f + 0.08f * broad;
            const float lowVariation = 0.88f + 0.18f * lowFrequency;
            const glm::vec3 color = base * grain * lowVariation * broadVariation * fiber * darkFleck;
            WritePixel(pixels, x, y, color);
        }
    }
    return UploadTexture(pixels);
}

GLuint CreateCeiling()
{
    std::vector<std::uint8_t> pixels(kTextureSize * kTextureSize * 4);
    const glm::vec3 base(0.71f, 0.69f, 0.59f);
    for (int y = 0; y < kTextureSize; ++y)
    {
        for (int x = 0; x < kTextureSize; ++x)
        {
            const bool seam = x % 128 < 2 || y % 128 < 2;
            const float tileShade = 0.94f + 0.09f * Hash(x / 128, y / 128, 61);
            const float noise = 0.95f + 0.08f * Hash(x, y, 43);
            const float pores = Hash(x / 2, y / 2, 73) > 0.992f ? 0.93f : 1.0f;
            glm::vec3 color = base * tileShade * noise * pores;
            if (seam)
            {
                color = glm::vec3(0.15f, 0.145f, 0.125f);
            }
            WritePixel(pixels, x, y, color);
        }
    }
    return UploadTexture(pixels);
}

GLuint CreateLightPanel()
{
    std::vector<std::uint8_t> pixels(kTextureSize * kTextureSize * 4);
    for (int y = 0; y < kTextureSize; ++y)
    {
        for (int x = 0; x < kTextureSize; ++x)
        {
            const bool border = x < 8 || x >= kTextureSize - 8 || y < 8 || y >= kTextureSize - 8;
            const bool fineLine = y % 24 == 0 && !border;
            const bool prism = x % 9 == 0 || y % 9 == 0;
            glm::vec3 color(1.0f, 0.86f, 0.48f);
            if (border)
            {
                color = glm::vec3(0.55f, 0.45f, 0.24f);
            }
            else if (fineLine)
            {
                color *= 0.90f;
            }
            else if (prism)
            {
                color *= 0.955f + 0.025f * Hash(x, y, 91);
            }
            WritePixel(pixels, x, y, color);
        }
    }
    return UploadTexture(pixels);
}

void Release(GLuint& texture)
{
    if (texture != 0)
    {
        glDeleteTextures(1, &texture);
        texture = 0;
    }
}
}
