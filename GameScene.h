#pragma once
#include "Scene.h"
#include "Renderer.h"
#include "Camera.h"
#include "Plane.h"
#include "ModelLoader.h"
#include "Weapon.h"
#include "Particle.h"
#include "Model.h"
#include "Enemy.h"

class GameScene : public Scene
{
public:
    explicit GameScene(Renderer& renderer) : renderer(renderer) {}

    void Init() override;
    void Update(float dt) override;
    void Render() override;
    void OnMouseMove(int x, int y) override;
    void OnMouseWheel(int delta) override;
    void DrawDebugUI(); 
private:
    std::vector<Renderer::Vertex> modelVerts;
    std::vector<uint32_t> modelIdx;
    std::vector<FlameParticle> flameParticles;
    std::vector<SmokeParticle> smokeParticles;

   
    XMFLOAT3 prevEnginePos[3] = {};
    bool firstEngineUpdate = true;
    void SpawnSmokeParticles(const XMFLOAT3& enginePos, const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir);
    void UpdateSmokeParticles(float dt);
    void SpawnFlameParticles(const XMFLOAT3& enginePos, const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir);
    void UpdateFlameParticles(float dt);
    bool CheckClearCondition() const;
    void SpawnWingVapor(const XMFLOAT3& wingPos, const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir);
    static const XMFLOAT3 engineOffsets[3];
    static const XMFLOAT3 gunOffsets[2];
    static const XMFLOAT3 wingVaporOffsets[2];
    Model enemyModel;
    std::vector<Enemy> enemies;
    Model playerModel;
    XMFLOAT3 prevPlanePos = { 0.0f, 0.0f, 0.0f };
    bool firstPlaneUpdate = true;

    Renderer& renderer;
    Camera camera;
    Plane plane;
    Weapon weapon;
};