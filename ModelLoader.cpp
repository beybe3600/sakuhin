#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"
#include "ModelLoader.h"
#include <Windows.h>
#include <algorithm>
#include <map>

bool LoadObjModel(
    const std::string& path,
    std::vector<Renderer::ModelVertex>& outVertices,
    std::vector<uint32_t>& outIndices,
    const std::vector<std::string>* excludeShapes,
    std::vector<ObjPartBounds>* outParts,
    float uScale,
    std::vector<ObjSubMesh>* outSubMeshes)
{
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    // .mtlはOBJと同じフォルダから探す(指定しないと作業ディレクトリから探してしまう)
    std::string baseDir;
    size_t slash = path.find_last_of("/\\");
    if (slash != std::string::npos) baseDir = path.substr(0, slash + 1);

    bool ok = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err,
                               path.c_str(), baseDir.c_str());
    if (!warn.empty()) OutputDebugStringA(warn.c_str());
    if (!err.empty())  OutputDebugStringA(err.c_str());
    if (!ok) return false;

    outVertices.clear();
    outIndices.clear();
    if (outParts) outParts->clear();

    // マテリアル番号ごとにインデックスを集め、最後にマテリアル順に連結する
    std::map<int, std::vector<uint32_t>> buckets;

    for (const auto& shape : shapes)
    {
        if (excludeShapes &&
            std::find(excludeShapes->begin(), excludeShapes->end(), shape.name) != excludeShapes->end())
        {
            continue;
        }

        ObjPartBounds part{ shape.name };
        bool firstVertex = true;

        for (size_t i = 0; i < shape.mesh.indices.size(); ++i)
        {
            const auto& index = shape.mesh.indices[i];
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

            // 三角形化されているので、面番号は i / 3
            int mat = -1;
            if (i / 3 < shape.mesh.material_ids.size())
                mat = shape.mesh.material_ids[i / 3];
            if (mat < 0 || mat >= (int)materials.size()) mat = -1;

            // 法線。OBJにvnがあればそれを使う
            if (index.normal_index >= 0)
            {
                v.normal.x = attrib.normals[3 * index.normal_index + 0];
                v.normal.y = attrib.normals[3 * index.normal_index + 1];
                v.normal.z = attrib.normals[3 * index.normal_index + 2];
            }

            buckets[mat].push_back((uint32_t)outVertices.size());
            outVertices.push_back(v);

            // vnが無い面は、三角形の向き(OBJは反時計回りが表)から面の法線を求める
            if (i % 3 == 2)
            {
                bool hasNormal = true;
                for (size_t k = i - 2; k <= i; ++k)
                    if (shape.mesh.indices[k].normal_index < 0) hasNormal = false;

                if (!hasNormal)
                {
                    Renderer::ModelVertex* tri = &outVertices[outVertices.size() - 3];
                    DirectX::XMVECTOR p0 = DirectX::XMLoadFloat3(&tri[0].pos);
                    DirectX::XMVECTOR p1 = DirectX::XMLoadFloat3(&tri[1].pos);
                    DirectX::XMVECTOR p2 = DirectX::XMLoadFloat3(&tri[2].pos);
                    DirectX::XMVECTOR n = DirectX::XMVector3Normalize(
                        DirectX::XMVector3Cross(DirectX::XMVectorSubtract(p1, p0),
                                                DirectX::XMVectorSubtract(p2, p0)));
                    for (int k = 0; k < 3; ++k) DirectX::XMStoreFloat3(&tri[k].normal, n);
                }
            }
        }

        if (outParts && !firstVertex) outParts->push_back(part);
    }

    if (outSubMeshes) outSubMeshes->clear();
    for (const auto& bucket : buckets)
    {
        const int mat = bucket.first;
        const std::vector<uint32_t>& list = bucket.second;
        if (outSubMeshes)
        {
            ObjSubMesh sub;
            sub.material   = mat >= 0 ? materials[mat].name : std::string();
            sub.startIndex = (uint32_t)outIndices.size();
            sub.indexCount = (uint32_t)list.size();
            outSubMeshes->push_back(sub);
        }
        outIndices.insert(outIndices.end(), list.begin(), list.end());
    }
    return true;
}