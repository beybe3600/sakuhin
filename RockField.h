#pragma once
#include <DirectXMath.h>
#include <vector>

// 海上に点々と立つ岩の配置と当たり判定。
// 岩の見た目はModel(OBJ)をそのまま使い、ここでは「どこに・どの向き・どの大きさで置くか」だけを決める。
//
// 海は無限に続くので、岩の位置を保存しておくことはできない。
// そこでワールドをcellSize四方のマスに区切り、マスの座標から乱数を作って岩を置く。
// 同じマスからは必ず同じ乱数が出るので、一度離れて戻ってきても同じ場所に同じ岩がある。
struct RockInstance
{
    DirectX::XMFLOAT3 pos;   // モデルの原点を置くワールド位置。底が海面に来るようにyを合わせてある
    float yaw;               // Y軸まわりの回転(ラジアン)
    float scale;             // モデルの拡大率
    int   model = 0;         // AddModelで登録した順の番号。どのモデルを置くか
};

class RockField
{
public:
    // 当たり判定の箱1つ分(モデル座標)
    struct Box
    {
        DirectX::XMFLOAT3 min;
        DirectX::XMFLOAT3 max;
    };

    // モデルを1種類登録する。マスに岩を置くとき、登録したモデルからweightの比で1つを選ぶ。
    // モデル全体の範囲(底の高さと大きさの基準)と、当たり判定の箱(モデル座標)を渡す。
    // モデルが岩の群れのときは、群れ全体を1つの箱にすると岩の間の海面でもぶつかってしまうので、
    // 岩1つずつの範囲を箱として渡す。穴あき岩も、穴の上・左・右を別の箱にして穴を空けておく。
    // sizeScaleは高さ(heightMin～heightMax)に掛ける倍率で、このモデルだけ大きく・小さく置きたいときに使う。
    // 戻り値はRockInstance::modelに入る番号。水面より上に何も無いモデルは登録せず-1を返す
    int AddModel(const DirectX::XMFLOAT3& bmin, const DirectX::XMFLOAT3& bmax,
                 const std::vector<Box>& hitBoxes, float weight, float sizeScale = 1.0f);

    int ModelCount() const { return (int)models.size(); }
    // 選ばれやすさ(ほかのモデルとの比)と大きさの倍率。デバッグUIから変えられるよう参照で返す
    float& ModelWeight(int model) { return models[model].weight; }
    float& ModelSizeScale(int model) { return models[model].sizeScale; }

    // 岩(群れ)の水平方向の半径(ワールド)。描画の間引きと当たり判定の候補探しに使う
    float HorizontalRadius(const RockInstance& r) const { return models[r.model].radius * r.scale; }

    // centerから水平距離radius以内の岩をoutへ集める(outは先にclearする)
    void Gather(const DirectX::XMFLOAT3& center, float radius, std::vector<RockInstance>& out) const;

    // 線分p0→p1が岩に当たったか。当たったら線分上の割合をoutTに入れる(最も手前の岩)。
    // radiusは動く側(自機)の大きさで、岩の箱をそのぶん膨らませる
    bool IntersectSegment(const DirectX::XMFLOAT3& p0, const DirectX::XMFLOAT3& p1,
                          float radius, float& outT) const;

    // 岩のワールド行列(Scale * RotY * Translate)。描画用
    DirectX::XMMATRIX WorldMatrix(const RockInstance& r) const;

    bool HasModel() const { return !models.empty(); }

    float seaLevel = -100.0f;      // 海面の高さ。GameSceneのseaLevelを入れる
    float waterlineY = 0.0f;       // モデル座標で水面にあたる高さ。ここを海面に合わせて置く

    // ---- 調整用 ----
    bool  enabled      = true;
    float cellSize     = 320.0f;   // マス1つのワールド長。1マスに岩(群れ)は最大1つ。群れの幅より大きくする
    float density      = 0.5f;     // マスに岩を置く確率(0～1)
    float heightMin    = 35.0f;    // 岩の高さ(ワールド)。モデルの一番高い所までの高さから拡大率を決める
    float heightMax    = 60.0f;
    float sinkDepth    = 0.0f;     // モデルの水面を海面からどれだけ沈めるか。海は深度を書かないので深く沈めると透けて見える
    float clearRadius  = 250.0f;   // ワールド原点(開始地点)の周りには置かない
    float drawDistance = 2000.0f;  // これより遠い岩は描かない(描画のfarはGameSceneのsceneFarPlane=2500。群れの半径ぶん余裕を残す)
    float hitShrink    = 0.75f;    // 当たり判定の箱をモデルの範囲より縮める割合。岩は上へ細くなるので箱より痩せている
    unsigned int seed  = 1234u;    // 配置の乱数の種。変えると岩の並びが丸ごと変わる

private:
    // マス(cx, cz)に岩があればoutに入れてtrue
    bool RockInCell(int cx, int cz, RockInstance& out) const;

    // 0～1の乱数から、weightの比でモデルを1つ選ぶ
    int PickModel(float r01) const;

    // 登録したモデル1種類ぶん
    struct Shape
    {
        DirectX::XMFLOAT3 boundsMin;
        DirectX::XMFLOAT3 boundsMax;
        std::vector<Box> boxes;
        float radius;   // モデル原点から一番遠い頂点までの水平距離(モデル座標)
        float weight;
        float sizeScale;   // 高さに掛ける倍率
    };
    std::vector<Shape> models;
};
