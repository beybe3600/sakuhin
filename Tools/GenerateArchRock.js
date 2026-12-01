// 穴あき岩(海食洞)のOBJを作るスクリプト。
//   node Tools/GenerateArchRock.js            → Assets/Rock/RockArch.obj を書き出す
//
// 書き出す形式は Rock (1).obj と同じ。
// ・y=0 が水面、底は y=-0.6(水面より少し沈める)
// ・面は v/vt だけ(岩のシェーダーは陰影を付けないので法線は要らない)
// ・u は 0.5 で テクスチャ1枚ぶん。ゲーム側で u を2倍し、RockTexture.png(岩の部分だけを切り出した画像)を貼る
// ・部品ごとに "o 名前" で分ける。ゲーム側は部品1つにつき当たり判定の箱を1つ作る(RockField)
//
// Rock (1).obj のように輪を積み重ねる作り方では、横に貫く穴が作れない。
// そこで岩を「距離関数(SDF)」で1つの塊として作り、穴をくり抜いてから、Surface Netsで面に起こす。
//   1. 楕円体をなめらかにつないで岩の塊を作る(左の低い塊・右の高い峰・穴の上の梁)
//   2. ノイズで表面をごつごつさせ、横筋(地層)を入れる
//   3. 角を丸めた箱で、z方向に穴をくり抜く
//   4. 格子で距離を測り、Surface Netsで三角形にする
//   5. 三角形を「穴の上(梁)」「左」「右」「小岩」に振り分けて部品にする
//      → 梁の箱は穴の天井より上だけ、左右の箱は穴の壁より外だけになり、穴に箱がかからない
// 最後に、縮めた箱(hitShrink)で見て穴を通り抜けられるかを確かめて表示する。

const fs = require("fs");
const path = require("path");

// ===== 形の調整値(モデル単位。ゲームでは一番高い所が35～60になるよう拡大される) =====
const P = {
    seed: 11,
    cell: 0.2,             // 格子の間隔。小さいほど細かいが重い
    baseY: -0.6,           // 底の高さ(水面の少し下で切る)
    holeHalfWidth: 5.2,    // 穴の半分の幅(x)
    holeTop: 7.6,          // 穴の天井の一番高い所
    holeCorner: 1.3,       // 穴の天井の角の丸み。大きいほどアーチらしくなるが、通り抜けられる高さが減る
    holeNoise: 0.45,       // 穴の壁の凹凸。当たり判定の箱に響くので控えめに
    roughness: 0.9,        // 岩肌の凹凸の大きさ
    ridges: 0.9,           // 尖った稜線・えぐれの強さ
    strata: 0.3,           // 横筋(地層)の深さ
    texWorld: 8.0,         // テクスチャ1枚がモデル単位でどれだけの長さか
    hitShrink: 0.75,       // RockField::hitShrink と同じ値。確認に使う
    worldHeightMin: 35.0,  // RockField::heightMin。確認に使う
    planeWidth: 6.74,      // 自機の幅(ワールド)。確認に使う
};

// ===== 乱数とノイズ =====
function hash3(x, y, z) {
    let h = (Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(z, 1440662683) + Math.imul(P.seed, 144665)) | 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    h ^= h >>> 16;
    return (h >>> 0) / 4294967296;
}
const smooth = (t) => t * t * (3 - 2 * t);
const lerp = (a, b, t) => a + (b - a) * t;
function valueNoise(x, y, z) {
    const ix = Math.floor(x), iy = Math.floor(y), iz = Math.floor(z);
    const fx = smooth(x - ix), fy = smooth(y - iy), fz = smooth(z - iz);
    const c = (dx, dy, dz) => hash3(ix + dx, iy + dy, iz + dz);
    return lerp(
        lerp(lerp(c(0, 0, 0), c(1, 0, 0), fx), lerp(c(0, 1, 0), c(1, 1, 0), fx), fy),
        lerp(lerp(c(0, 0, 1), c(1, 0, 1), fx), lerp(c(0, 1, 1), c(1, 1, 1), fx), fy), fz) * 2 - 1;
}
function fbm(x, y, z, oct) {
    let n = 0, amp = 0.5, f = 1;
    for (let i = 0; i < oct; i++) { n += valueNoise(x * f, y * f, z * f) * amp; amp *= 0.5; f *= 2.03; }
    return n;
}

// ===== 距離関数 =====
// 楕円体のおおよその距離(内側が負)
function sdEllipsoid(x, y, z, cx, cy, cz, rx, ry, rz) {
    const px = (x - cx) / rx, py = (y - cy) / ry, pz = (z - cz) / rz;
    const k0 = Math.hypot(px, py, pz);
    const k1 = Math.hypot(px / rx, py / ry, pz / rz);
    return k1 > 1e-6 ? k0 * (k0 - 1) / k1 : -Math.min(rx, ry, rz);
}
// なめらかな和。kが大きいほどつなぎ目が太る
function smin(a, b, k) {
    const h = Math.max(k - Math.abs(a - b), 0) / k;
    return Math.min(a, b) - h * h * k * 0.25;
}
// xy平面の角を丸めた長方形(z方向へ無限に続く)。穴をくり抜くのに使う
function sdRoundRectXY(x, y, cx, cy, hx, hy, r) {
    const qx = Math.abs(x - cx) - hx + r, qy = Math.abs(y - cy) - hy + r;
    return Math.hypot(Math.max(qx, 0), Math.max(qy, 0)) + Math.min(Math.max(qx, qy), 0) - r;
}

const W = P.holeHalfWidth;

// 岩の塊(穴をくり抜く前)。左が低く長い塊、右が高い峰、穴の上に梁、全体を土台の楕円体でつなぐ
function rockMass(x, y, z) {
    // 高さで少しだけ横へずらし、塊が真上に積み上がった不自然さを消す
    const sx = x + 0.6 * valueNoise(y * 0.15, 3.1, z * 0.15);
    let d = sdEllipsoid(sx, y, z, -1.0, 0.5, 0.0, 16.0, 6.0, 4.6);        // 土台
    d = smin(d, sdEllipsoid(sx, y, z, -10.0, 3.0, 0.3, 6.5, 5.4, 4.3), 2.5); // 左の塊
    d = smin(d, sdEllipsoid(sx, y, z, 8.0, 5.0, -0.2, 5.4, 8.3, 4.0), 2.5);  // 右の峰
    d = smin(d, sdEllipsoid(sx, y, z, 8.8, 10.5, 0.2, 2.4, 4.2, 2.2), 1.8);  // 峰の先端。細く尖らせる
    d = smin(d, sdEllipsoid(sx, y, z, 11.0, 2.0, 0.4, 4.0, 4.0, 3.6), 2.0);  // 峰の裾
    d = smin(d, sdEllipsoid(sx, y, z, -0.5, 8.6, 0.0, 9.5, 2.6, 4.0), 3.0);  // 穴の上の梁
    return d;
}

function sdfRock(x, y, z) {
    // 1-2. 塊 + 岩肌の凹凸 + 横筋
    let d = rockMass(x, y, z);
    d += P.roughness * fbm(x * 0.22, y * 0.22, z * 0.22, 5);
    // 尖った稜線。|ノイズ|は0の所で折れ目になるので、岩がえぐれた筋や角張った面になる
    d -= P.ridges * (0.5 - Math.abs(fbm(x * 0.32 + 7.1, y * 0.32, z * 0.32 - 3.3, 3)));
    // 横筋(地層)。高さをノイズでゆがめ、まっすぐな縞にしない
    const warpedY = y + 1.2 * valueNoise(x * 0.12, 5.7, z * 0.12);
    d += P.strata * valueNoise(x * 0.08, warpedY * 1.3, z * 0.08);
    // 3. 穴をくり抜く。壁にも少しだけ凹凸を付ける
    const holeHy = (P.holeTop + 3.0) * 0.5;   // 水面下3まで抜く
    const hole = sdRoundRectXY(x, y, 0, P.holeTop - holeHy, W, holeHy, P.holeCorner)
               + P.holeNoise * valueNoise(x * 0.5, y * 0.5, z * 0.5);
    d = Math.max(d, -hole);
    // 底を水面の少し下で切る
    d = Math.max(d, P.baseY - y);
    return d;
}

// 根元の小岩。穴の延長上(|x|<W の前後)には置かない
const smallRocks = [
    { name: "rock_small_a", cx: -19.0, cz: 3.5, r: 2.2, h: 2.6 },
    { name: "rock_small_b", cx: 16.5, cz: -4.0, r: 1.7, h: 1.8 },
    { name: "rock_small_c", cx: -11.0, cz: 7.0, r: 1.3, h: 1.2 },
];
function sdfSmall(x, y, z, s) {
    let d = sdEllipsoid(x, y, z, s.cx, 0, s.cz, s.r, s.h, s.r * 0.8);
    d += 0.35 * fbm(x * 0.5, y * 0.5, z * 0.5, 3);
    d -= 0.45 * (0.5 - Math.abs(fbm(x * 0.6 + 2.3, y * 0.6, z * 0.6, 3)));   // 角張らせる
    return Math.max(d, P.baseY - y);
}

// ===== Surface Nets =====
// 格子の各セルで符号が変わる所に頂点を1つ置き、符号が変わる辺ごとに四角形を張る
function surfaceNets(sdf, min, max, cell) {
    const nx = Math.ceil((max[0] - min[0]) / cell) + 1;
    const ny = Math.ceil((max[1] - min[1]) / cell) + 1;
    const nz = Math.ceil((max[2] - min[2]) / cell) + 1;
    const idx = (i, j, k) => (k * ny + j) * nx + i;
    const field = new Float32Array(nx * ny * nz);
    for (let k = 0; k < nz; k++) for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++)
        field[idx(i, j, k)] = sdf(min[0] + i * cell, min[1] + j * cell, min[2] + k * cell);

    const cellVert = new Int32Array(nx * ny * nz).fill(-1);
    const pos = [];
    const corners = [];
    for (let c = 0; c < 8; c++) corners.push([c & 1, (c >> 1) & 1, (c >> 2) & 1]);
    const edges = [[0, 1], [2, 3], [4, 5], [6, 7], [0, 2], [1, 3], [4, 6], [5, 7], [0, 4], [1, 5], [2, 6], [3, 7]];

    for (let k = 0; k < nz - 1; k++) for (let j = 0; j < ny - 1; j++) for (let i = 0; i < nx - 1; i++) {
        const v = corners.map(([a, b, c]) => field[idx(i + a, j + b, k + c)]);
        let neg = 0;
        for (const s of v) if (s < 0) neg++;
        if (neg === 0 || neg === 8) continue;
        let sx = 0, sy = 0, sz = 0, n = 0;
        for (const [a, b] of edges) {
            if ((v[a] < 0) === (v[b] < 0)) continue;
            const t = v[a] / (v[a] - v[b]);
            const ca = corners[a], cb = corners[b];
            sx += lerp(ca[0], cb[0], t); sy += lerp(ca[1], cb[1], t); sz += lerp(ca[2], cb[2], t); n++;
        }
        cellVert[idx(i, j, k)] = pos.length;
        pos.push([min[0] + (i + sx / n) * cell, min[1] + (j + sy / n) * cell, min[2] + (k + sz / n) * cell]);
    }

    const tris = [];
    const quad = (a, b, c, d, flip) => {
        if (a < 0 || b < 0 || c < 0 || d < 0) return;
        if (flip) tris.push([a, c, b], [a, d, c]); else tris.push([a, b, c], [a, c, d]);
    };
    for (let k = 1; k < nz - 1; k++) for (let j = 1; j < ny - 1; j++) for (let i = 1; i < nx - 1; i++) {
        const s0 = field[idx(i, j, k)] < 0;
        // +x方向の辺
        if (i + 1 < nx && s0 !== (field[idx(i + 1, j, k)] < 0))
            quad(cellVert[idx(i, j - 1, k - 1)], cellVert[idx(i, j, k - 1)], cellVert[idx(i, j, k)], cellVert[idx(i, j - 1, k)], s0);
        // +y方向の辺
        if (j + 1 < ny && s0 !== (field[idx(i, j + 1, k)] < 0))
            quad(cellVert[idx(i - 1, j, k - 1)], cellVert[idx(i - 1, j, k)], cellVert[idx(i, j, k)], cellVert[idx(i, j, k - 1)], s0);
        // +z方向の辺
        if (k + 1 < nz && s0 !== (field[idx(i, j, k + 1)] < 0))
            quad(cellVert[idx(i - 1, j - 1, k)], cellVert[idx(i, j - 1, k)], cellVert[idx(i, j, k)], cellVert[idx(i - 1, j, k)], s0);
    }
    return { pos, tris };
}

// ===== 部品分けとUV =====
const objects = new Map();   // 名前 → { tris: [[頂点番号(0始まり), ...]] }
const outVerts = [], outUVs = [];
// テクスチャは面の向きで投影する軸を変える(三平面投影)。
// 同じ頂点でも軸が違えばUVが違うので、(頂点, 軸)ごとに頂点を作り分ける
const vertKey = new Map();
function emitVert(p, axis) {
    const key = p.join(",") + "|" + axis;
    let i = vertKey.get(key);
    if (i !== undefined) return i;
    const s = 0.5 / P.texWorld;   // u は 0.5 でテクスチャ1枚
    let u, v;
    if (axis === 0)      { u = p[2] * s; v = p[1] / P.texWorld; }   // x向きの面は z-y
    else if (axis === 1) { u = p[0] * s; v = p[2] / P.texWorld; }   // y向きの面は x-z
    else                 { u = p[0] * s; v = p[1] / P.texWorld; }   // z向きの面は x-y
    i = outVerts.length;
    outVerts.push(p); outUVs.push([u, v]);
    vertKey.set(key, i);
    return i;
}
function addMesh(mesh, classify) {
    for (const t of mesh.tris) {
        const a = mesh.pos[t[0]], b = mesh.pos[t[1]], c = mesh.pos[t[2]];
        const e1 = [b[0] - a[0], b[1] - a[1], b[2] - a[2]], e2 = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
        const nrm = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
        const an = nrm.map(Math.abs);
        const axis = an[0] >= an[1] && an[0] >= an[2] ? 0 : (an[1] >= an[2] ? 1 : 2);
        const cen = [(a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3];
        const name = classify(cen);
        if (!objects.has(name)) objects.set(name, []);
        objects.get(name).push([emitVert(a, axis), emitVert(b, axis), emitVert(c, axis)]);
    }
}

// 穴の天井の角が丸まり始める高さ。ここより上で穴の幅の中にある面は梁、それ以外は左右に振り分ける
const springY = P.holeTop - P.holeCorner;
const pad = 1.2;
const rockMin = [-20.5, P.baseY - 0.4, -7.5], rockMax = [17.5, 14.5, 7.5];
addMesh(surfaceNets(sdfRock, rockMin, rockMax, P.cell), (c) => {
    if (Math.abs(c[0]) < W + pad && c[1] > springY) return "arch_top";
    return c[0] < 0 ? "arch_left" : "arch_right";
});
for (const s of smallRocks) {
    const m = surfaceNets((x, y, z) => sdfSmall(x, y, z, s),
        [s.cx - s.r * 1.6, P.baseY - 0.4, s.cz - s.r * 1.6], [s.cx + s.r * 1.6, s.h * 1.6, s.cz + s.r * 1.6], P.cell);
    addMesh(m, () => s.name);
}

// ===== 書き出し =====
const lines = ["# Sea arch rock (Y up). Generated by Tools/GenerateArchRock.js"];
for (const v of outVerts) lines.push(`v ${v[0].toFixed(4)} ${v[1].toFixed(4)} ${v[2].toFixed(4)}`);
for (const t of outUVs) lines.push(`vt ${t[0].toFixed(5)} ${t[1].toFixed(5)}`);
let faceCount = 0;
for (const [name, tris] of objects) {
    lines.push(`o ${name}`);
    for (const f of tris) { lines.push(`f ${f.map((i) => `${i + 1}/${i + 1}`).join(" ")}`); faceCount++; }
}
const outPath = path.join(__dirname, "..", "Assets", "Rock", "RockArch.obj");
fs.writeFileSync(outPath, lines.join("\n") + "\n");

// ===== 確認:部品ごとの範囲と、縮めた当たり判定の箱で穴を通り抜けられるか =====
let top = -Infinity;
const boxes = [];
for (const [name, tris] of objects) {
    const mn = [Infinity, Infinity, Infinity], mx = [-Infinity, -Infinity, -Infinity];
    for (const f of tris) for (const i of f) for (let k = 0; k < 3; k++) {
        mn[k] = Math.min(mn[k], outVerts[i][k]); mx[k] = Math.max(mx[k], outVerts[i][k]);
    }
    top = Math.max(top, mx[1]);
    // RockFieldと同じく、xとzだけ箱の中心へ向けて縮める
    const cx = (mx[0] + mn[0]) * 0.5, sx = (mx[0] - mn[0]) * 0.5 * P.hitShrink;
    boxes.push({ name, mn, mx, x0: cx - sx, x1: cx + sx, y0: mn[1], y1: mx[1] });
}

console.log(`書き出し: ${outPath}`);
console.log(`頂点 ${outVerts.length} / 面 ${faceCount} / 一番高い所 y=${top.toFixed(2)}`);
for (const b of boxes) {
    console.log(`  ${b.name.padEnd(13)} x[${b.mn[0].toFixed(2)}, ${b.mx[0].toFixed(2)}] y[${b.mn[1].toFixed(2)}, ${b.mx[1].toFixed(2)}] z[${b.mn[2].toFixed(2)}, ${b.mx[2].toFixed(2)}]` +
                `  判定 x[${b.x0.toFixed(2)}, ${b.x1.toFixed(2)}] y[${b.y0.toFixed(2)}, ${b.y1.toFixed(2)}]`);
}

// 穴を z 方向に貫く通り道(当たり判定の上で何も無い長方形)を求める
let gx0 = -Infinity, gx1 = Infinity, gy1 = Infinity, blocked = false;
for (const b of boxes) {
    if (b.y0 > 0.5) {                                   // 宙に浮いた箱 → 天井
        if (b.x1 > -W && b.x0 < W) gy1 = Math.min(gy1, b.y0);
        continue;
    }
    if (b.x0 < 0 && b.x1 > 0) { blocked = true; continue; }   // 水面から立つ箱が穴の真ん中をふさいでいる
    if (b.x1 <= 0) gx0 = Math.max(gx0, b.x1); else gx1 = Math.min(gx1, b.x0);
}
const scale = P.worldHeightMin / top;
const gw = gx1 - gx0, gh = gy1;
console.log(`当たり判定の通り道(モデル): 幅 ${gw.toFixed(2)} (x ${gx0.toFixed(2)}～${gx1.toFixed(2)}) / 高さ ${gh.toFixed(2)}`);
console.log(`一番小さい岩(高さ${P.worldHeightMin})での通り道: 幅 ${(gw * scale).toFixed(1)} / 高さ ${(gh * scale).toFixed(1)} ワールド`);
if (blocked || gw * scale < P.planeWidth * 3 || gh * scale < P.planeWidth * 2) {
    console.log("警告: 穴がふさがっているか、通り道が狭すぎる");
    process.exitCode = 1;
}
