#include "TitleScene.h"

void TitleScene::Init()
{
    prevEnterState = false;
}

void TitleScene::Update(float dt)
{
    bool enterHeld = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;

    if (enterHeld && !prevEnterState)
    {
        RequestSceneChange(SceneID::Game);
    }
    prevEnterState = enterHeld;
}

void TitleScene::Render()
{
    renderer.Begin();
    // TODO: タイトルロゴ・テキスト描画
    renderer.End();
}