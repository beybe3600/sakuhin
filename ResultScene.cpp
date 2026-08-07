#include "ResultScene.h"

void ResultScene::Init()
{
    prevEnterState = false;
}

void ResultScene::Update(float dt)
{
    bool enterHeld = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;

    if (enterHeld && !prevEnterState)
    {
        RequestSceneChange(SceneID::Title); // ★ここでループが閉じる
    }
    prevEnterState = enterHeld;
}

void ResultScene::Render()
{
    renderer.Begin();
    // TODO: 「Enemies Defeated!」等のリザルト表示
    renderer.End();
}