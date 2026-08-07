#pragma once
#include "Scene.h"
#include "Renderer.h"

class ResultScene : public Scene
{
public:
    explicit ResultScene(Renderer& renderer) : renderer(renderer) {}

    void Init() override;
    void Update(float dt) override;
    void Render() override;

private:
    Renderer& renderer;
    bool prevEnterState = false;
};