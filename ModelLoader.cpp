#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"
#include "ModelLoader.h"
#include <Windows.h>
#include <algorithm>

bool LoadObjModel(
    const std::string& path,
    std::vector<Renderer::ModelVertex>& outVertices,
    std::vector<uint32_t>& outIndices,
    const std::vector<std::string>* excludeShapes,
    std::vector<ObjPartBounds>* outParts,
    float uScale)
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
    if (outParts) outParts->clear();

    for (const auto& shape : shapes)
    {
        if (excludeShapes &&
            std::find(excludeShapes->begin(), excludeShapes->end(), shape.name) != excludeShapes->end())
        {
            continue;
        }

        ObjPartBounds part{ shape.name };
        bool firstVertex = true;

        for (const auto& index : shape.mesh.indices)
        {
            Renderer::ModelVertex v{};
            v.pos.x = attrib.vertices[3 * index.vertex_index + 0];
            v.pos.y = attrib.vertices[3 * index.vertex_index + 1];
            v.pos.z = attrib.vertices[3 * index.vertex_index + 2];

            if (firstVertex)
            {
                part.min = part.max = v.pos;
                firstVertex = false;
            }
            part.min.x = (std::min)(part.min.x, v.pos.x);
            part.min.y = (std::min)(part.min.y, v.pos.y);
            part.min.z = (std::min)(part.min.z, v.pos.z);
            part.max.x = (std::max)(part.max.x, v.pos.x);
            part.max.y = (std::max)(part.max.y, v.pos.y);
            part.max.z = (std::max)(part.max.z, v.pos.z);

            if (index.texcoord_index >= 0)
            {
                v.uv.x = attrib.texcoords[2 * index.texcoord_index + 0] * uScale;
                v.uv.y = 1.0f - attrib.texcoords[2 * index.texcoord_index + 1]; // V反転
            }
            else
            {
                v.uv = { 0.0f, 0.0f };
            }

            outVertices.push_back(v);
            outIndices.push_back((uint32_t)outIndices.size());
        }

        if (outParts && !firstVertex) outParts->push_back(part);
    }
    return true;
}