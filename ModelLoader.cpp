#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"
#include "ModelLoader.h"
#include <Windows.h>

bool LoadObjModel(
    const std::string& path,
    std::vector<Renderer::ModelVertex>& outVertices,
    std::vector<uint32_t>& outIndices)
{
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    bool ok = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, path.c_str());
    if (!warn.empty()) OutputDebugStringA(warn.c_str());
    if (!err.empty())  OutputDebugStringA(err.c_str());
    if (!ok) return false;

    outVertices.clear();
    outIndices.clear();

    for (const auto& shape : shapes)
    {
        for (const auto& index : shape.mesh.indices)
        {
            Renderer::ModelVertex v{};
            v.pos.x = attrib.vertices[3 * index.vertex_index + 0];
            v.pos.y = attrib.vertices[3 * index.vertex_index + 1];
            v.pos.z = attrib.vertices[3 * index.vertex_index + 2];

            if (index.texcoord_index >= 0)
            {
                v.uv.x = attrib.texcoords[2 * index.texcoord_index + 0];
                v.uv.y = 1.0f - attrib.texcoords[2 * index.texcoord_index + 1]; // V”½“]
            }
            else
            {
                v.uv = { 0.0f, 0.0f };
            }

            outVertices.push_back(v);
            outIndices.push_back((uint32_t)outIndices.size());
        }
    }
    return true;
}