#pragma once

enum class SceneID
{
    Title,
    Game,
    Result,
    None // 遷移なし（このシーンを継続）
};

class Scene
{
public:
    virtual ~Scene() = default;

    virtual void Init() = 0;
    virtual void Update(float dt) = 0;
    virtual void Render() = 0;

    // マウスの相対移動量(Raw Input)。カーソル位置ではないので画面端で止まらない
    virtual void OnMouseDelta(int dx, int dy) {}
    virtual void OnMouseWheel(int delta) {}

    SceneID GetNextScene() const { return nextScene; }

protected:
    void RequestSceneChange(SceneID next) { nextScene = next; }

private:
    SceneID nextScene = SceneID::None;
};