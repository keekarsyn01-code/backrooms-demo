#include "Minimap.h"

#include <glad/glad.h>

#include <algorithm>
#include <cmath>

void Minimap::AddQuad(float minX, float minY, float maxX, float maxY,
                      float red, float green, float blue, float alpha)
{
    const auto push = [&](float x, float y) {
        vertices_.push_back({x, y, red, green, blue, alpha});
    };
    push(minX, minY);
    push(maxX, minY);
    push(maxX, maxY);
    push(minX, minY);
    push(maxX, maxY);
    push(minX, maxY);
}

void Minimap::AddTriangle(float ax, float ay, float bx, float by, float cx, float cy,
                          float red, float green, float blue, float alpha)
{
    vertices_.push_back({ax, ay, red, green, blue, alpha});
    vertices_.push_back({bx, by, red, green, blue, alpha});
    vertices_.push_back({cx, cy, red, green, blue, alpha});
}

void Minimap::UploadAndDraw()
{
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex)),
                 vertices_.data(), GL_DYNAMIC_DRAW);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
    glBindVertexArray(0);
}

void Minimap::Initialize(const std::string& vertexPath, const std::string& fragmentPath)
{
    shader_ = std::make_unique<Shader>(vertexPath.c_str(), fragmentPath.c_str());
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * 4096, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(sizeof(float) * 2));
    glBindVertexArray(0);
}

void Minimap::Render(const Layout& layout, const Camera& camera,
                     const std::vector<bool>& visited, int screenWidth, int screenHeight)
{
    constexpr int kMapSize = 220;
    constexpr int kMargin = 16;
    const int viewportX = std::max(0, screenWidth - kMapSize - kMargin);
    const int viewportY = std::max(0, screenHeight - kMapSize - kMargin);
    glViewport(viewportX, viewportY, kMapSize, kMapSize);
    glEnable(GL_SCISSOR_TEST);
    glScissor(viewportX, viewportY, kMapSize, kMapSize);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader_->use();

    vertices_.clear();
    AddQuad(-1.0f, -1.0f, 1.0f, 1.0f, 0.025f, 0.022f, 0.016f, 0.76f);
    AddQuad(-1.0f, -1.0f, 1.0f, -0.965f, 0.48f, 0.43f, 0.28f, 0.9f);
    AddQuad(-1.0f, 0.965f, 1.0f, 1.0f, 0.48f, 0.43f, 0.28f, 0.9f);
    AddQuad(-1.0f, -0.965f, -0.965f, 0.965f, 0.48f, 0.43f, 0.28f, 0.9f);
    AddQuad(0.965f, -0.965f, 1.0f, 0.965f, 0.48f, 0.43f, 0.28f, 0.9f);

    int minX = Layout::kWidth;
    int minZ = Layout::kHeight;
    int maxX = 0;
    int maxZ = 0;
    for (int z = 0; z < Layout::kHeight; ++z)
    {
        for (int x = 0; x < Layout::kWidth; ++x)
        {
            if (layout.type[layout.Index(x, z)] == CellType::Floor)
            {
                minX = std::min(minX, x);
                minZ = std::min(minZ, z);
                maxX = std::max(maxX, x + 1);
                maxZ = std::max(maxZ, z + 1);
            }
        }
    }
    if (minX > maxX)
    {
        minX = 0;
        maxX = Layout::kWidth;
        minZ = 0;
        maxZ = Layout::kHeight;
    }

    const float centerX = (minX + maxX) * 0.5f;
    const float centerZ = (minZ + maxZ) * 0.5f;
    const float span = std::max(static_cast<float>(maxX - minX),
                                static_cast<float>(maxZ - minZ));
    const float halfSize = 0.86f;
    const auto mapPoint = [&](float x, float z) {
        return std::pair<float, float>{
            (x - centerX) / span * halfSize * 2.0f,
            -(z - centerZ) / span * halfSize * 2.0f};
    };

    for (int z = minZ; z < maxZ; ++z)
    {
        for (int x = minX; x < maxX; ++x)
        {
            if (layout.type[layout.Index(x, z)] != CellType::Floor)
            {
                continue;
            }
            const auto topLeft = mapPoint(static_cast<float>(x) + 0.05f,
                                          static_cast<float>(z) + 0.05f);
            const auto bottomRight = mapPoint(static_cast<float>(x) + 0.95f,
                                              static_cast<float>(z) + 0.95f);
            const bool isVisited = visited[static_cast<std::size_t>(layout.Index(x, z))];
            if (isVisited)
            {
                AddQuad(topLeft.first, bottomRight.second, bottomRight.first, topLeft.second,
                        0.91f, 0.84f, 0.62f, 0.96f);
            }
            else
            {
                AddQuad(topLeft.first, bottomRight.second, bottomRight.first, topLeft.second,
                        0.50f, 0.46f, 0.35f, 0.82f);
            }
        }
    }

    for (const Light& light : layout.lights)
    {
        const auto point = mapPoint(light.position.x, light.position.z);
        constexpr float kLightSize = 0.022f;
        AddQuad(point.first - kLightSize, point.second - kLightSize,
                point.first + kLightSize, point.second + kLightSize,
                1.0f, 0.76f, 0.16f, 1.0f);
    }

    const auto player = mapPoint(camera.Position.x, camera.Position.z);
    float forwardX = camera.Front.x;
    float forwardZ = camera.Front.z;
    const float forwardLength = std::sqrt(forwardX * forwardX + forwardZ * forwardZ);
    if (forwardLength < 0.001f)
    {
        forwardX = 0.0f;
        forwardZ = -1.0f;
    }
    else
    {
        forwardX /= forwardLength;
        forwardZ /= forwardLength;
    }
    const float directionX = forwardX;
    const float directionY = -forwardZ;
    const float perpendicularX = -directionY;
    const float perpendicularY = directionX;

    const auto addPlayerTriangle = [&](float length, float width,
                                       float red, float green, float blue, float alpha) {
        AddTriangle(
            player.first + directionX * length, player.second + directionY * length,
            player.first - directionX * length * 0.55f + perpendicularX * width,
            player.second - directionY * length * 0.55f + perpendicularY * width,
            player.first - directionX * length * 0.55f - perpendicularX * width,
            player.second - directionY * length * 0.55f - perpendicularY * width,
            red, green, blue, alpha);
    };
    addPlayerTriangle(0.085f, 0.055f, 0.02f, 0.02f, 0.016f, 1.0f);
    addPlayerTriangle(0.060f, 0.032f, 0.18f, 0.90f, 0.98f, 1.0f);

    UploadAndDraw();

    glViewport(0, 0, screenWidth, screenHeight);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void Minimap::Release()
{
    if (vbo_ != 0)
    {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0)
    {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    shader_.reset();
}
