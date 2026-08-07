#include "SceneManager.h"
#include "TitleScene.h"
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
    case SceneID::Title:  return std::make_unique<TitleScene>(renderer);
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

void SceneManager::OnMouseMove(int x, int y)
{
    if (currentScene) currentScene->OnMouseMove(x, y);
}

void SceneManager::OnMouseWheel(int delta)
{
    if (currentScene) currentScene->OnMouseWheel(delta);
}