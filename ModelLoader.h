#pragma once
#include <vector>
#include <string>
#include "Renderer.h"

bool LoadObjModel(
    const std::string& path,
    std::vector<Renderer::ModelVertex>& outVertices,
    std::vector<uint32_t>& outIndices
);