#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "Layout.h"

#include <cstdint>
#include <vector>

struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    float custom = 0.0f;
};

struct Mesh
{
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;

    void Upload();
    void Draw() const;
    void Release();
};

struct SceneMeshes
{
    Mesh floor;
    Mesh ceiling;
    Mesh wall;
    Mesh light;

    void UploadAll();
    void ReleaseAll();
};

class MeshBuilder
{
public:
    static void Build(const Layout& layout, SceneMeshes& meshes);

private:
    static void AddQuad(Mesh& mesh, const Vertex& a, const Vertex& b,
                        const Vertex& c, const Vertex& d);
    static Vertex MakeVertex(const glm::vec3& position, const glm::vec3& normal,
                             const glm::vec2& uv, float custom = 0.0f);
};
