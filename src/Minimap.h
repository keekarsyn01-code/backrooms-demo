#pragma once

#include "Camera.h"
#include "Layout.h"
#include "Shader.h"

#include <memory>
#include <string>
#include <vector>

class Minimap
{
public:
    void Initialize(const std::string& vertexPath, const std::string& fragmentPath);
    void Render(const Layout& layout, const Camera& camera,
                const std::vector<bool>& visited, int screenWidth, int screenHeight);
    void Release();

private:
    struct Vertex
    {
        float x;
        float y;
        float r;
        float g;
        float b;
        float a;
    };

    void AddQuad(float minX, float minY, float maxX, float maxY,
                 float red, float green, float blue, float alpha);
    void AddTriangle(float ax, float ay, float bx, float by, float cx, float cy,
                     float red, float green, float blue, float alpha);
    void UploadAndDraw();

    std::unique_ptr<Shader> shader_;
    unsigned int vao_ = 0;
    unsigned int vbo_ = 0;
    std::vector<Vertex> vertices_;
};
