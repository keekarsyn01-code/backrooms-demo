#include "MeshBuilder.h"

#include <cmath>
#include <cstddef>

void Mesh::Upload()
{
    if (vao != 0)
    {
        Release();
    }
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                 indices.data(), GL_STATIC_DRAW);

    const auto stride = static_cast<GLsizei>(sizeof(Vertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, custom)));
    glBindVertexArray(0);
}

void Mesh::Draw() const
{
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Mesh::Release()
{
    if (ebo != 0) glDeleteBuffers(1, &ebo);
    if (vbo != 0) glDeleteBuffers(1, &vbo);
    if (vao != 0) glDeleteVertexArrays(1, &vao);
    ebo = 0;
    vbo = 0;
    vao = 0;
}

void SceneMeshes::UploadAll()
{
    floor.Upload();
    ceiling.Upload();
    wall.Upload();
    light.Upload();
}

void SceneMeshes::ReleaseAll()
{
    floor.Release();
    ceiling.Release();
    wall.Release();
    light.Release();
}

Vertex MeshBuilder::MakeVertex(const glm::vec3& position, const glm::vec3& normal,
                               const glm::vec2& uv, float custom)
{
    Vertex vertex;
    vertex.position = position;
    vertex.normal = normal;
    vertex.uv = uv;
    vertex.custom = custom;
    return vertex;
}

void MeshBuilder::AddQuad(Mesh& mesh, const Vertex& a, const Vertex& b,
                          const Vertex& c, const Vertex& d)
{
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(), {a, b, c, d});
    mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void MeshBuilder::Build(const Layout& layout, SceneMeshes& meshes)
{
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 down(0.0f, -1.0f, 0.0f);

    for (int z = 0; z < Layout::kHeight; ++z)
    {
        for (int x = 0; x < Layout::kWidth; ++x)
        {
            if (!layout.IsFloor(x, z))
            {
                continue;
            }
            const float h00 = layout.floorH[layout.CornerIndex(x, z)];
            const float h10 = layout.floorH[layout.CornerIndex(x + 1, z)];
            const float h01 = layout.floorH[layout.CornerIndex(x, z + 1)];
            const float h11 = layout.floorH[layout.CornerIndex(x + 1, z + 1)];
            const glm::vec3 p00(static_cast<float>(x), h00, static_cast<float>(z));
            const glm::vec3 p10(static_cast<float>(x + 1), h10, static_cast<float>(z));
            const glm::vec3 p01(static_cast<float>(x), h01, static_cast<float>(z + 1));
            const glm::vec3 p11(static_cast<float>(x + 1), h11, static_cast<float>(z + 1));
            const glm::vec3 floorNormal = glm::normalize(glm::cross(p01 - p00, p11 - p00));

            AddQuad(meshes.floor,
                MakeVertex(p00, floorNormal, glm::vec2(p00.x, p00.z) / 2.0f, layout.StainAt(p00.x, p00.z)),
                MakeVertex(p01, floorNormal, glm::vec2(p01.x, p01.z) / 2.0f, layout.StainAt(p01.x, p01.z)),
                MakeVertex(p11, floorNormal, glm::vec2(p11.x, p11.z) / 2.0f, layout.StainAt(p11.x, p11.z)),
                MakeVertex(p10, floorNormal, glm::vec2(p10.x, p10.z) / 2.0f, layout.StainAt(p10.x, p10.z)));

            AddQuad(meshes.ceiling,
                MakeVertex(p00 + glm::vec3(0.0f, Layout::kCeilingHeight, 0.0f), down, glm::vec2(p00.x, p00.z) / 2.0f),
                MakeVertex(p10 + glm::vec3(0.0f, Layout::kCeilingHeight, 0.0f), down, glm::vec2(p10.x, p10.z) / 2.0f),
                MakeVertex(p11 + glm::vec3(0.0f, Layout::kCeilingHeight, 0.0f), down, glm::vec2(p11.x, p11.z) / 2.0f),
                MakeVertex(p01 + glm::vec3(0.0f, Layout::kCeilingHeight, 0.0f), down, glm::vec2(p01.x, p01.z) / 2.0f));

            struct WallSide
            {
                int neighborX;
                int neighborZ;
                glm::vec3 bottomA;
                glm::vec3 bottomB;
                glm::vec3 normal;
            };
            const WallSide sides[] = {
                {x - 1, z, glm::vec3(x, h01, z + 1), glm::vec3(x, h00, z), glm::vec3(1, 0, 0)},
                {x + 1, z, glm::vec3(x + 1, h10, z), glm::vec3(x + 1, h11, z + 1), glm::vec3(-1, 0, 0)},
                {x, z - 1, glm::vec3(x, h00, z), glm::vec3(x + 1, h10, z), glm::vec3(0, 0, 1)},
                {x, z + 1, glm::vec3(x + 1, h11, z + 1), glm::vec3(x, h01, z + 1), glm::vec3(0, 0, -1)}
            };
            for (const WallSide& side : sides)
            {
                if (layout.IsFloor(side.neighborX, side.neighborZ))
                {
                    continue;
                }
                const glm::vec3 topA = side.bottomA + glm::vec3(0.0f, Layout::kCeilingHeight, 0.0f);
                const glm::vec3 topB = side.bottomB + glm::vec3(0.0f, Layout::kCeilingHeight, 0.0f);
                const float uA = std::abs(side.normal.x) > 0.5f ? side.bottomA.z / 2.0f : side.bottomA.x / 2.0f;
                const float uB = std::abs(side.normal.x) > 0.5f ? side.bottomB.z / 2.0f : side.bottomB.x / 2.0f;
                AddQuad(meshes.wall,
                    MakeVertex(side.bottomA, side.normal, glm::vec2(uA, 0.0f)),
                    MakeVertex(side.bottomB, side.normal, glm::vec2(uB, 0.0f)),
                    MakeVertex(topB, side.normal, glm::vec2(uB, 1.0f)),
                    MakeVertex(topA, side.normal, glm::vec2(uA, 1.0f)));
            }
        }
    }

    for (std::size_t index = 0; index < layout.lights.size(); ++index)
    {
        const Light& light = layout.lights[index];
        const glm::vec3 direction(light.dirX, 0.0f, light.dirZ);
        const glm::vec3 perpendicular(-light.dirZ, 0.0f, light.dirX);
        const glm::vec3 center = light.position;
        const glm::vec3 a = center - direction + perpendicular * 0.5f;
        const glm::vec3 b = center - direction - perpendicular * 0.5f;
        const glm::vec3 c = center + direction - perpendicular * 0.5f;
        const glm::vec3 d = center + direction + perpendicular * 0.5f;
        const float lightIndex = static_cast<float>(index);
        AddQuad(meshes.light,
            MakeVertex(a, down, glm::vec2(0.0f, 0.0f), lightIndex),
            MakeVertex(b, down, glm::vec2(1.0f, 0.0f), lightIndex),
            MakeVertex(c, down, glm::vec2(1.0f, 1.0f), lightIndex),
            MakeVertex(d, down, glm::vec2(0.0f, 1.0f), lightIndex));
    }

    meshes.UploadAll();
}
