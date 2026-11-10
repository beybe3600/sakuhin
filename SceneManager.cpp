#include "SceneManager.h"
#include "GameScene.h"
#include "ResultScene.h"

SceneManager::SceneManager(Renderer& renderer)
    : renderer(renderer)
{
    ChangeScene(SceneID::Title);
}

std::unique_ptr<Scene> SceneManager::CreateScene(SceneID id)
{
    switch (id)
    {
    // タイトルはGameScene内のPhase::Titleが担当する。
    // 世界を作り直さずにカメラだけを動かしたいので、同じシーンで扱っている。
    case SceneID::Title:  return std::make_unique<GameScene>(renderer);
    case SceneID::Game:   return std::make_unique<GameScene>(renderer);
    case SceneID::Result: return std::make_unique<ResultScene>(renderer);
    default:              return nullptr;
    }
}

void SceneManager::ChangeScene(SceneID id)
{
    currentScene = CreateScene(id);
    if (currentScene) currentScene->Init();
}

void SceneManager::Update(float dt)
{
    if (!currentScene) return;

    currentScene->Update(dt);

    SceneID next = currentScene->GetNextScene();
    if (next != SceneID::None)
    {
        ChangeScene(next);
    }
}

void SceneManager::Render()
{
    if (currentScene) currentScene->Render();
}

void SceneManager::OnMouseDelta(int dx, int dy)
{
    if (currentScene) currentScene->OnMouseDelta(dx, dy);
}

void SceneManager::OnMouseWheel(int delta)
{
    if (currentScene) currentScene->OnMouseWheel(delta);
}