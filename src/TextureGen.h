#pragma once

#include <glad/glad.h>

#include <cstdint>
#include <vector>

namespace TextureGen
{
float Hash(int x, int y, int seed = 0);
float ValueNoise(float x, float y, int seed = 0);
float Fbm(float x, float y, int octaves = 4, int seed = 0);

GLuint CreateWallpaper();
GLuint CreateCarpet();
GLuint CreateCeiling();
GLuint CreateLightPanel();
void Release(GLuint& texture);
}
