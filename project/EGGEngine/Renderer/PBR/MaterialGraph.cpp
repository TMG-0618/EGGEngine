#include "EGGEngine/Renderer/PBR/MaterialGraph.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <sstream>

namespace EGGEngine::MaterialGraph {

    namespace {

        PinDef P(const char* name, int dim, std::array<float, 4> def = { 0.0f, 0.0f, 0.0f, 0.0f }, uint8_t flags = 0) {
            return PinDef{ name, dim, def, flags };
        }
        PinDef Out(const char* name, int dim) { return PinDef{ name, dim, { 0.0f, 0.0f, 0.0f, 0.0f }, 0 }; }

        const std::array<float, 4> k0{ 0.0f, 0.0f, 0.0f, 0.0f };
        const std::array<float, 4> k1{ 1.0f, 1.0f, 1.0f, 1.0f };

        const std::vector<NodeDef>& Defs() {
            static const std::vector<NodeDef> defs = {
                { Kind::Output, "Output", "マテリアル出力", "",
                    { P("下地の色", 3, { 0.8f, 0.8f, 0.8f, 1.0f }, kPinColor), P("不透明度", 1, k1), P("金属", 1, k0), P("粗さ", 1, { 0.5f, 0.5f, 0.5f, 0.5f }),
                      P("発光", 3, { 0.0f, 0.0f, 0.0f, 1.0f }, kPinColor), P("発光の強さ", 1, k1), P("法線", 3, { 0.0f, 0.0f, 1.0f, 0.0f }, kPinOnlyConnected),
                      P("遮蔽", 1, k1) },
                    {}, "ここに入れた値で描く。法線は凹凸 (接空間。ノーマルマップの色)。つないだときだけ使う。遮蔽 = くぼみの暗さ (1 = 暗くしない)" },

                // ---- 入力 ----
                { Kind::Float, "Float", "値", "入力", {}, { Out("値", 1) }, "1 つの数" },
                { Kind::Color, "Color", "色", "入力", {}, { Out("色", 3), Out("A", 1) }, "色 (エディタの色と同じ sRGB で選ぶ)" },
                { Kind::Time, "Time", "時間", "入力", {}, { Out("秒", 1), Out("sin(秒)", 1) }, "経過時間 (秒)。点滅・スクロールなどに" },
                { Kind::UV, "UV", "UV", "入力", {}, { Out("UV", 2) }, "モデルの UV (Material の tiling / offset 込み)" },
                { Kind::ModelColor, "ModelColor", "モデルの色", "入力", { P("UV", 2, k0, kPinDefaultUV) }, { Out("色", 3), Out("A", 1) },
                    "モデル自身の画像 × モデルの色 × Material の baseColor" },
                { Kind::Texture, "Texture", "画像", "入力", { P("UV", 2, k0, kPinDefaultUV) }, { Out("色", 3), Out("R", 1), Out("G", 1), Out("B", 1), Out("A", 1) },
                    "画像を読む (4 枚まで)。色 = 色の画像、データ = 粗さ・金属などの白黒の画像、ノーマル = 凹凸の画像 (-1〜1 に直す)" },
                { Kind::Position, "Position", "位置 (ワールド)", "入力", {}, { Out("位置", 3) }, "描いている所のワールド座標" },
                { Kind::Normal, "Normal", "法線 (ワールド)", "入力", {}, { Out("法線", 3) }, "面の向き (ワールド)" },
                { Kind::ViewDirection, "ViewDirection", "カメラへの向き", "入力", {}, { Out("向き", 3) }, "描いている所からカメラへの向き" },
                { Kind::Fresnel, "Fresnel", "フレネル (ふち)", "入力", { P("鋭さ", 1, { 5.0f, 5.0f, 5.0f, 5.0f }) }, { Out("値", 1) },
                    "正面 = 0、ふち (横から見た所) = 1。ふちだけ光らせるのに。鋭さが大きいほど、ふちだけになる" },
                { Kind::Noise, "Noise", "ノイズ", "入力", { P("UV", 2, k0, kPinDefaultUV), P("細かさ", 1, { 10.0f, 10.0f, 10.0f, 10.0f }) }, { Out("値", 1) },
                    "なめらかなまだら模様 (0〜1)" },

                // ---- 計算 ----
                { Kind::Add, "Add", "足す (+)", "計算", { P("A", 0, k0), P("B", 0, k0) }, { Out("結果", 0) }, "A + B" },
                { Kind::Subtract, "Subtract", "引く (-)", "計算", { P("A", 0, k0), P("B", 0, k0) }, { Out("結果", 0) }, "A - B" },
                { Kind::Multiply, "Multiply", "掛ける (×)", "計算", { P("A", 0, k1), P("B", 0, k1) }, { Out("結果", 0) }, "A × B (色を明るさで変える、など)" },
                { Kind::Divide, "Divide", "割る (÷)", "計算", { P("A", 0, k1), P("B", 0, k1) }, { Out("結果", 0) }, "A ÷ B" },
                { Kind::Lerp, "Lerp", "混ぜる (Lerp)", "計算", { P("A", 0, k0), P("B", 0, k1), P("T", 0, { 0.5f, 0.5f, 0.5f, 0.5f }) }, { Out("結果", 0) },
                    "T = 0 で A、1 で B、間は混ぜる" },
                { Kind::OneMinus, "OneMinus", "1 - x", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "反転 (0 ⇔ 1)" },
                { Kind::Negate, "Negate", "-x", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "符号を反対にする" },
                { Kind::Abs, "Abs", "絶対値", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "|x|" },
                { Kind::Fract, "Fract", "小数部分", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "x - floor(x) (0〜1 をくり返す)" },
                { Kind::Sin, "Sin", "sin", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "sin(x)" },
                { Kind::Cos, "Cos", "cos", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "cos(x)" },
                { Kind::Saturate, "Saturate", "0〜1 に収める", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "saturate(x)" },
                { Kind::Power, "Power", "べき乗", "計算", { P("A", 0, k1), P("B", 0, { 2.0f, 2.0f, 2.0f, 2.0f }) }, { Out("結果", 0) }, "A の B 乗 (A がマイナスなら 0 として計算)" },
                { Kind::Min, "Min", "小さい方", "計算", { P("A", 0, k0), P("B", 0, k1) }, { Out("結果", 0) }, "min(A, B)" },
                { Kind::Max, "Max", "大きい方", "計算", { P("A", 0, k0), P("B", 0, k1) }, { Out("結果", 0) }, "max(A, B)" },
                { Kind::Clamp, "Clamp", "範囲に収める", "計算", { P("x", 0, k0), P("最小", 0, k0), P("最大", 0, k1) }, { Out("結果", 0) }, "clamp(x, 最小, 最大)" },
                { Kind::Step, "Step", "しきい値", "計算", { P("しきい値", 0, { 0.5f, 0.5f, 0.5f, 0.5f }), P("x", 0, k0) }, { Out("結果", 0) },
                    "x がしきい値以上なら 1、未満なら 0" },
                { Kind::Smoothstep, "Smoothstep", "なめらかなしきい値", "計算", { P("下", 0, k0), P("上", 0, k1), P("x", 0, { 0.5f, 0.5f, 0.5f, 0.5f }) }, { Out("結果", 0) },
                    "x が 下 → 上 の間で、0 → 1 へなめらかに変わる" },
                { Kind::Remap, "Remap", "範囲を変える", "計算",
                    { P("x", 0, { 0.5f, 0.5f, 0.5f, 0.5f }), P("元の最小", 0, k0), P("元の最大", 0, k1), P("新しい最小", 0, k0), P("新しい最大", 0, k1) }, { Out("結果", 0) },
                    "元の最小〜最大 を 新しい最小〜最大 に直す" },
                { Kind::Dot, "Dot", "内積", "計算", { P("A", 0, k0), P("B", 0, k0) }, { Out("結果", 1) }, "dot(A, B)" },
                { Kind::Length, "Length", "長さ", "計算", { P("x", 0, k0) }, { Out("結果", 1) }, "length(x)" },
                { Kind::Normalize, "Normalize", "正規化", "計算", { P("x", 0, k1) }, { Out("結果", 0) }, "長さを 1 にする" },

                // ---- ベクトル・UV ----
                { Kind::Split, "Split", "分ける (XYZW)", "ベクトル・UV", { P("入力", 0, k0) }, { Out("X / R", 1), Out("Y / G", 1), Out("Z / B", 1), Out("W / A", 1) },
                    "成分ごとに分ける" },
                { Kind::Combine, "Combine", "まとめる (XYZW)", "ベクトル・UV", { P("X", 1, k0), P("Y", 1, k0), P("Z", 1, k0), P("W", 1, k1) },
                    { Out("XY", 2), Out("XYZ", 3), Out("XYZW", 4) }, "成分をまとめてベクトル・色にする" },
                { Kind::TilingOffset, "TilingOffset", "UV のくり返し・ずらし", "ベクトル・UV",
                    { P("UV", 2, k0, kPinDefaultUV), P("くり返し", 2, { 1.0f, 1.0f, 1.0f, 1.0f }), P("ずらし", 2, k0) }, { Out("UV", 2) }, "UV × くり返し + ずらし" },
                { Kind::Panner, "Panner", "UV スクロール", "ベクトル・UV", { P("UV", 2, k0, kPinDefaultUV), P("速さ", 2, { 0.1f, 0.0f, 0.0f, 0.0f }) }, { Out("UV", 2) },
                    "UV + 速さ × 時間 (流れる模様に)" },

                // ============ ポストエフェクト ============
                { Kind::PostOutput, "PostOutput", "エフェクト出力", "",
                    { P("色", 3, k1, kPinDefaultScreen), P("範囲", 1, k1, kPinDefaultMask) }, {},
                    "結果 = 元の画面 と 色 を、範囲 × コンポーネントの強さ (intensity) で混ぜる。"
                    "色をつながなければ元の画面のまま。範囲をつながなければマスク (Object の PostEffect = 付けたオブジェクトが映っている所、Screen = 画面全体)" },

                // ---- 画面 ----
                { Kind::ScreenColor, "ScreenColor", "画面の色", "画面", { P("UV", 2, k0, kPinDefaultUV) }, { Out("色", 3), Out("明るさ", 1) },
                    "今の画面 (前の PostEffect まで掛かった物) の、その場所の色。UV をずらすと、ずれた所の色を読む" },
                { Kind::ScreenSize, "ScreenSize", "画面の大きさ", "画面", {}, { Out("ピクセル数", 2), Out("1 ピクセル (UV)", 2), Out("横 / 縦", 1) },
                    "画面の大きさ (ピクセル)、1 ピクセルの UV での大きさ、縦横比" },
                { Kind::Depth, "Depth", "奥行き", "画面", { P("UV", 2, k0, kPinDefaultUV) }, { Out("距離", 1), Out("0〜1", 1) },
                    "カメラからの距離 (ワールドの単位)。0〜1 = 距離 ÷ カメラの farZ。何も描いていない所 (空) は farZ (= 1)" },
                { Kind::Mask, "Mask", "マスク", "画面", { P("UV", 2, k0, kPinDefaultUV) }, { Out("値", 1) },
                    "Object の PostEffect : 付けたオブジェクト (と子) が映っている所 = 1、ほか = 0 (手前の物に隠れた所は 0)。Screen の PostEffect は全部 1" },
                { Kind::MaskEdge, "MaskEdge", "マスクのふち", "画面", { P("UV", 2, k0, kPinDefaultUV), P("太さ (px)", 1, { 3.0f, 3.0f, 3.0f, 3.0f }) },
                    { Out("外側", 1), Out("内側", 1) },
                    "オブジェクトの輪郭。外側 = オブジェクトの外に沿った帯 (アウトライン)、内側 = オブジェクトの中のふち。"
                    "エフェクト出力の 範囲 につなぐと、オブジェクトの外にも描ける" },
                { Kind::Parameter, "Parameter", "パラメータ", "画面", {}, { Out("A", 1), Out("B", 1), Out("C", 1), Out("D", 1), Out("強さ", 1) },
                    "PostEffect コンポーネントの paramA〜paramD と intensity。スクリプトから値を変えると、エフェクトを動かせる" },
                { Kind::Random, "Random", "ランダム", "画面", { P("UV", 2, k0, kPinDefaultUV), P("種", 1, k0), P("毎フレーム変える", 1, k1) },
                    { Out("値", 1), Out("色", 3) },
                    "ピクセルごとにばらばらな値 (0〜1)。毎フレーム変える = 1 なら砂嵐のように動く、0 なら止まった模様。種を変えると別の模様" },

                // ---- エフェクト ----
                { Kind::Grayscale, "Grayscale", "グレースケール", "エフェクト", { P("色", 3, k1, kPinDefaultScreen), P("強さ", 1, k1) }, { Out("色", 3) },
                    "白黒にする (明るさ = 0.2126 R + 0.7152 G + 0.0722 B)。強さ 0〜1 で元の色と混ぜる" },
                { Kind::Sepia, "Sepia", "セピア", "エフェクト", { P("色", 3, k1, kPinDefaultScreen), P("強さ", 1, k1) }, { Out("色", 3) },
                    "古い写真のような茶色にする。強さ 0〜1 で元の色と混ぜる" },
                { Kind::Vignette, "Vignette", "ビネット", "エフェクト",
                    { P("色", 3, k1, kPinDefaultScreen), P("UV", 2, k0, kPinDefaultUV), P("強さ", 1, { 0.8f, 0.8f, 0.8f, 0.8f }),
                      P("広さ", 1, { 0.55f, 0.55f, 0.55f, 0.55f }), P("なめらかさ", 1, { 0.45f, 0.45f, 0.45f, 0.45f }), P("暗くする色", 3, { 0.0f, 0.0f, 0.0f, 1.0f }, kPinColor) },
                    { Out("色", 3), Out("暗さ", 1) },
                    "画面の四隅を暗くする。広さ = 暗くならない真ん中の大きさ、なめらかさ = 暗くなり方の幅。暗さ = 0 (真ん中)〜強さ (隅)" },
                { Kind::BoxBlur, "BoxBlur", "平滑化 (ぼかし)", "エフェクト",
                    { P("UV", 2, k0, kPinDefaultUV), P("半径 (px)", 1, { 2.0f, 2.0f, 2.0f, 2.0f }), P("間隔 (px)", 1, k1) }, { Out("色", 3) },
                    "まわりのピクセルの平均 (箱型のぼかし)。半径 1 = 3×3、2 = 5×5 … (最大 8)。間隔を広げると、少ない数で広くぼかせる" },
                { Kind::GaussianBlur, "GaussianBlur", "ガウシアンぼかし", "エフェクト",
                    { P("UV", 2, k0, kPinDefaultUV), P("ぼかし (σ px)", 1, { 2.0f, 2.0f, 2.0f, 2.0f }) }, { Out("色", 3) },
                    "近いピクセルほど重く平均する、なめらかなぼかし (ガウス関数)。σ が大きいほど強くぼける" },
                { Kind::RadialBlur, "RadialBlur", "放射ブラー", "エフェクト",
                    { P("UV", 2, k0, kPinDefaultUV), P("中心", 2, { 0.5f, 0.5f, 0.0f, 0.0f }), P("強さ", 1, { 0.1f, 0.1f, 0.1f, 0.1f }),
                      P("サンプル数", 1, { 16.0f, 16.0f, 16.0f, 16.0f }) }, { Out("色", 3) },
                    "中心から外へ流れるぼかし (スピード感・衝撃)。強さ = 中心へ向かって読む長さの割合。サンプル数 (最大 32) が多いほどなめらか" },
                { Kind::DepthOutline, "DepthOutline", "輪郭 (奥行き)", "エフェクト",
                    { P("UV", 2, k0, kPinDefaultUV), P("太さ (px)", 1, k1), P("しきい値", 1, { 0.1f, 0.1f, 0.1f, 0.1f }) }, { Out("値", 1) },
                    "奥行きが急に変わる所 = 物と物の境目を 1 にする (トゥーンの線)。しきい値 = 奥行きの差の割合 (小さいほど線が増える)" },
                { Kind::ColorOutline, "ColorOutline", "輪郭 (色の差)", "エフェクト",
                    { P("UV", 2, k0, kPinDefaultUV), P("太さ (px)", 1, k1), P("しきい値", 1, { 0.2f, 0.2f, 0.2f, 0.2f }) }, { Out("値", 1) },
                    "明るさが急に変わる所を 1 にする (ソーベルフィルタ)。模様の線も拾う" },
                { Kind::Dissolve, "Dissolve", "ディゾルブ", "エフェクト",
                    { P("UV", 2, k0, kPinDefaultUV), P("進み具合", 1, { 0.5f, 0.5f, 0.5f, 0.5f }), P("ふちの幅", 1, { 0.05f, 0.05f, 0.05f, 0.05f }),
                      P("細かさ", 1, { 8.0f, 8.0f, 8.0f, 8.0f }), P("模様", 1, k0, kPinOnlyConnected) },
                    { Out("消えた所", 1), Out("ふち", 1) },
                    "模様 (つながなければノイズ) の値が 進み具合 より小さい所から消えていく (0 = 何も消えない、1 = 全部消える)。"
                    "消えた所 = 1、ふち = 消える境目の帯 (光らせるのに)" },
                { Kind::Pixelate, "Pixelate", "モザイク", "エフェクト", { P("UV", 2, k0, kPinDefaultUV), P("大きさ (px)", 1, { 8.0f, 8.0f, 8.0f, 8.0f }) }, { Out("UV", 2) },
                    "UV をブロックごとにそろえる。画面の色 の UV につなぐとモザイクになる" },
                { Kind::ChromaticAberration, "ChromaticAberration", "色ずれ", "エフェクト", { P("UV", 2, k0, kPinDefaultUV), P("強さ (px)", 1, { 3.0f, 3.0f, 3.0f, 3.0f }) },
                    { Out("色", 3) }, "赤を外側・青を内側にずらす (レンズの色収差)。画面の端ほど大きくずれる" },
            };
            return defs;
        }

        const char* TypeName(int dim) {
            switch (dim) {
            case 2: return "float2";
            case 3: return "float3";
            case 4: return "float4";
            default: return "float";
            }
        }

        // expr (from 次元) を to 次元にする (HLSL と同じ考え)
        std::string Cast(const std::string& expr, int from, int to) {
            if (from == to) return expr;
            if (from == 1) {
                static const char* kBroadcast[] = { "", ".x", ".xx", ".xxx", ".xxxx" };
                return "(" + expr + ")" + kBroadcast[to];
            }
            if (from > to) {
                static const char* kTruncate[] = { "", ".x", ".xy", ".xyz" };
                return "(" + expr + ")" + kTruncate[to];
            }
            if (from == 2 && to == 3) return "float3(" + expr + ", 0.0f)";
            if (from == 2 && to == 4) return "float4(" + expr + ", 0.0f, 1.0f)";
            return "float4(" + expr + ", 1.0f)";   // 3 → 4
        }

        uint64_t Fnv1a(const std::string& text) {
            uint64_t h = 1469598103934665603ull;
            for (unsigned char c : text) { h ^= c; h *= 1099511628211ull; }
            return h;
        }

        const char* const kTextureNames[kMaxTextures] = { "gNormalMap", "gMetallicRoughnessMap", "gOcclusionMap", "gEmissionMap" };
        const char* const kPostTextureNames[kMaxPostTextures] = { "gImage0", "gImage1", "gImage2", "gImage3" };
        static_assert(kMaxPostTextures <= kMaxTextures, "Generated::textureNodes は kMaxTextures まで");

    } // namespace

    float SrgbToLinear(float c) {
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

    const NodeDef& GetDef(Kind kind) {
        const auto& defs = Defs();
        for (const NodeDef& d : defs) if (d.kind == kind) return d;
        return defs.front();
    }

    bool KindFromId(const std::string& id, Kind& out) {
        for (const NodeDef& d : Defs()) {
            if (id == d.id) { out = d.kind; return true; }
        }
        return false;
    }

    const std::vector<Kind>& AddableKinds() {
        static const std::vector<Kind> kinds = [] {
            std::vector<Kind> list;
            for (const NodeDef& d : Defs()) if (d.kind != Kind::Output && d.kind != Kind::PostOutput) list.push_back(d.kind);
            return list;
        }();
        return kinds;
    }

    const char* FileExtension(Domain domain) { return domain == Domain::PostEffect ? kPostFileExtension : kFileExtension; }
    const char* Folder(Domain domain) { return domain == Domain::PostEffect ? kPostFolder : kFolder; }

    Kind OutputKind(Domain domain) { return domain == Domain::PostEffect ? Kind::PostOutput : Kind::Output; }

    bool InDomain(Kind kind, Domain domain) {
        // マテリアルだけ : モデル・面に関わる物
        switch (kind) {
        case Kind::Output: case Kind::ModelColor: case Kind::Position: case Kind::Normal: case Kind::ViewDirection: case Kind::Fresnel:
            return domain == Domain::Material;
        default:
            break;
        }
        // ポストエフェクトだけ
        if (static_cast<int>(kind) >= static_cast<int>(Kind::PostOutput)) return domain == Domain::PostEffect;
        return true;    // 値・色・時間・UV・画像・ノイズ・計算・ベクトル は両方
    }

    const std::vector<const char*>& Categories(Domain domain) {
        static const std::vector<const char*> material = { "入力", "計算", "ベクトル・UV" };
        static const std::vector<const char*> post = { "画面", "エフェクト", "入力", "計算", "ベクトル・UV" };
        return domain == Domain::PostEffect ? post : material;
    }

    const std::vector<std::string>& TextureModeNames() {
        static const std::vector<std::string> names = { "色", "データ (白黒・リニア)", "ノーマル (OpenGL)", "ノーマル (DirectX)" };
        return names;
    }

    // ============================================================
    // Graph
    // ============================================================
    Node* Graph::Find(uint32_t id) {
        for (Node& n : nodes) if (n.id == id) return &n;
        return nullptr;
    }

    const Node* Graph::Find(uint32_t id) const {
        for (const Node& n : nodes) if (n.id == id) return &n;
        return nullptr;
    }

    const Node* Graph::FindOutput() const {
        const Kind kind = OutputKind(domain);
        for (const Node& n : nodes) if (n.kind == kind) return &n;
        return nullptr;
    }

    uint32_t Graph::AddNode(Kind kind, float x, float y) {
        Node n;
        n.id = nextId++;
        n.kind = kind;
        n.x = x;
        n.y = y;
        const NodeDef& def = GetDef(kind);
        for (size_t i = 0; i < def.inputs.size() && i < static_cast<size_t>(kMaxInputs); ++i) n.inputs[i] = def.inputs[i].def;
        if (kind == Kind::Color) n.value = { 1.0f, 1.0f, 1.0f, 1.0f };
        if (kind == Kind::Float) n.value = { 1.0f, 0.0f, 0.0f, 0.0f };
        nodes.push_back(n);
        return n.id;
    }

    void Graph::RemoveNode(uint32_t id) {
        const Node* n = Find(id);
        if (!n || n->kind == Kind::Output || n->kind == Kind::PostOutput) return;
        links.erase(std::remove_if(links.begin(), links.end(),
            [id](const Link& l) { return l.fromNode == id || l.toNode == id; }), links.end());
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [id](const Node& x) { return x.id == id; }), nodes.end());
    }

    bool Graph::Reaches(uint32_t from, uint32_t to) const {
        // from の出力を辿る (from → … → to)
        std::vector<uint32_t> stack{ from };
        std::set<uint32_t> seen;
        while (!stack.empty()) {
            const uint32_t id = stack.back();
            stack.pop_back();
            if (id == to) return true;
            if (!seen.insert(id).second) continue;
            for (const Link& l : links) if (l.fromNode == id) stack.push_back(l.toNode);
        }
        return false;
    }

    bool Graph::Connect(uint32_t fromNode, int fromPin, uint32_t toNode, int toPin) {
        const Node* from = Find(fromNode);
        const Node* to = Find(toNode);
        if (!from || !to || fromNode == toNode) return false;
        const NodeDef& fromDef = GetDef(from->kind);
        const NodeDef& toDef = GetDef(to->kind);
        if (fromPin < 0 || fromPin >= static_cast<int>(fromDef.outputs.size())) return false;
        if (toPin < 0 || toPin >= static_cast<int>(toDef.inputs.size())) return false;
        if (Reaches(toNode, fromNode)) return false;     // ループになる
        links.erase(std::remove_if(links.begin(), links.end(),
            [&](const Link& l) { return l.toNode == toNode && l.toPin == toPin; }), links.end());
        Link l;
        l.id = nextId++;
        l.fromNode = fromNode;
        l.fromPin = fromPin;
        l.toNode = toNode;
        l.toPin = toPin;
        links.push_back(l);
        return true;
    }

    void Graph::RemoveLink(uint32_t id) {
        links.erase(std::remove_if(links.begin(), links.end(), [id](const Link& l) { return l.id == id; }), links.end());
    }

    const Link* Graph::LinkInto(uint32_t node, int pin) const {
        for (const Link& l : links) if (l.toNode == node && l.toPin == pin) return &l;
        return nullptr;
    }

    Graph Graph::MakeDefault(Domain domain) {
        Graph g;
        g.domain = domain;
        if (domain == Domain::PostEffect) {
            const uint32_t output = g.AddNode(Kind::PostOutput, 360.0f, 40.0f);
            const uint32_t gray = g.AddNode(Kind::Grayscale, 40.0f, 60.0f);
            g.Connect(gray, 0, output, 0);
            return g;
        }
        const uint32_t output = g.AddNode(Kind::Output, 360.0f, 40.0f);
        const uint32_t color = g.AddNode(Kind::ModelColor, 40.0f, 60.0f);
        g.Connect(color, 0, output, 0);
        g.Connect(color, 1, output, 1);
        return g;
    }

    nlohmann::json Graph::ToJson() const {
        nlohmann::json j;
        j["version"] = 1;
        if (domain == Domain::PostEffect) j["domain"] = "PostEffect";
        j["nextId"] = nextId;
        nlohmann::json ns = nlohmann::json::array();
        for (const Node& n : nodes) {
            const NodeDef& def = GetDef(n.kind);
            nlohmann::json o;
            o["id"] = n.id;
            o["type"] = def.id;
            o["x"] = n.x;
            o["y"] = n.y;
            if (!def.inputs.empty()) {
                nlohmann::json inputs = nlohmann::json::array();
                for (size_t i = 0; i < def.inputs.size(); ++i) {
                    const auto& v = n.inputs[i];
                    inputs.push_back({ v[0], v[1], v[2], v[3] });
                }
                o["inputs"] = inputs;
            }
            if (n.kind == Kind::Float || n.kind == Kind::Color) o["value"] = { n.value[0], n.value[1], n.value[2], n.value[3] };
            if (n.kind == Kind::Texture) {
                o["texture"] = n.texture;
                o["textureMode"] = n.textureMode;
            }
            ns.push_back(o);
        }
        j["nodes"] = ns;
        nlohmann::json ls = nlohmann::json::array();
        for (const Link& l : links) {
            ls.push_back({ { "id", l.id }, { "from", l.fromNode }, { "fromPin", l.fromPin }, { "to", l.toNode }, { "toPin", l.toPin } });
        }
        j["links"] = ls;
        return j;
    }

    bool Graph::FromJson(const nlohmann::json& j, Graph& out, std::string& error) {
        out = Graph{};
        if (!j.is_object()) { error = "グラフの形ではありません"; return false; }
        out.domain = j.value("domain", std::string()) == "PostEffect" ? Domain::PostEffect : Domain::Material;
        auto readFloat4 = [](const nlohmann::json& v, std::array<float, 4>& dst) {
            if (!v.is_array()) return;
            for (size_t k = 0; k < 4 && k < v.size(); ++k) if (v[k].is_number()) dst[k] = v[k].get<float>();
        };
        uint32_t maxId = 0;
        if (j.contains("nodes") && j["nodes"].is_array()) {
            for (const auto& o : j["nodes"]) {
                if (!o.is_object() || !o.contains("type") || !o["type"].is_string()) continue;
                Kind kind;
                if (!KindFromId(o["type"].get<std::string>(), kind)) continue;     // 知らない種類は読まない
                if (!InDomain(kind, out.domain)) continue;                          // このグラフの種類で使えない物も読まない
                Node n;
                n.kind = kind;
                n.id = o.value("id", 0u);
                n.x = o.value("x", 0.0f);
                n.y = o.value("y", 0.0f);
                const NodeDef& def = GetDef(kind);
                for (size_t i = 0; i < def.inputs.size() && i < static_cast<size_t>(kMaxInputs); ++i) n.inputs[i] = def.inputs[i].def;
                if (o.contains("inputs") && o["inputs"].is_array()) {
                    const auto& inputs = o["inputs"];
                    for (size_t i = 0; i < inputs.size() && i < def.inputs.size(); ++i) readFloat4(inputs[i], n.inputs[i]);
                }
                if (o.contains("value")) readFloat4(o["value"], n.value);
                if (o.contains("texture") && o["texture"].is_string()) n.texture = o["texture"].get<std::string>();
                n.textureMode = (std::clamp)(o.value("textureMode", 0), 0, 3);
                if (n.id == 0 || out.Find(n.id)) continue;
                maxId = (std::max)(maxId, n.id);
                out.nodes.push_back(n);
            }
        }
        if (j.contains("links") && j["links"].is_array()) {
            for (const auto& o : j["links"]) {
                if (!o.is_object()) continue;
                Link l;
                l.id = o.value("id", 0u);
                l.fromNode = o.value("from", 0u);
                l.fromPin = o.value("fromPin", 0);
                l.toNode = o.value("to", 0u);
                l.toPin = o.value("toPin", 0);
                const Node* from = out.Find(l.fromNode);
                const Node* to = out.Find(l.toNode);
                if (!from || !to) continue;
                if (l.fromPin < 0 || l.fromPin >= static_cast<int>(GetDef(from->kind).outputs.size())) continue;
                if (l.toPin < 0 || l.toPin >= static_cast<int>(GetDef(to->kind).inputs.size())) continue;
                if (out.LinkInto(l.toNode, l.toPin)) continue;
                maxId = (std::max)(maxId, l.id);
                out.links.push_back(l);
            }
        }
        out.nextId = (std::max)(j.value("nextId", 1u), maxId + 1);
        if (!out.FindOutput()) out.AddNode(OutputKind(out.domain), 360.0f, 40.0f);
        return true;
    }

    // ============================================================
    // Generate : グラフ → HLSL
    // ============================================================
    Generated Generate(const Graph& graph) {
        Generated result;
        const bool post = graph.domain == Domain::PostEffect;
        const Node* output = graph.FindOutput();
        if (!output) { result.error = post ? "エフェクト出力ノードがありません" : "マテリアル出力ノードがありません"; return result; }

        // ---- 使うノード (マテリアル出力から辿れる物) を、入力が先になる順に並べる ----
        std::vector<const Node*> order;
        std::map<uint32_t, int> state;      // 1 = 調べている途中、2 = 済み
        bool cycle = false;
        std::function<void(const Node*)> visit = [&](const Node* n) {
            int& s = state[n->id];
            if (s == 2) return;
            if (s == 1) { cycle = true; return; }
            s = 1;
            const NodeDef& def = GetDef(n->kind);
            for (size_t i = 0; i < def.inputs.size(); ++i) {
                if (const Link* l = graph.LinkInto(n->id, static_cast<int>(i))) {
                    if (const Node* from = graph.Find(l->fromNode)) visit(from);
                }
            }
            state[n->id] = 2;
            order.push_back(n);
        };
        visit(output);
        if (cycle) { result.error = "ノードのつながりがループになっています"; return result; }
        for (const Node* n : order) {
            if (!InDomain(n->kind, graph.domain)) {
                result.error = std::string("このグラフでは使えないノードです : ") + GetDef(n->kind).label;
                return result;
            }
        }

        // ---- 出力の形 (次元) ----
        std::map<uint32_t, std::vector<int>> outDims;
        auto sourceDim = [&](const Link& l) {
            auto it = outDims.find(l.fromNode);
            if (it == outDims.end() || l.fromPin >= static_cast<int>(it->second.size())) return 1;
            return it->second[l.fromPin];
        };
        std::map<uint32_t, int> dynamicDim;
        for (const Node* n : order) {
            const NodeDef& def = GetDef(n->kind);
            int d = 1;
            for (size_t i = 0; i < def.inputs.size(); ++i) {
                if (def.inputs[i].dim != 0) continue;
                if (const Link* l = graph.LinkInto(n->id, static_cast<int>(i))) d = (std::max)(d, sourceDim(*l));
            }
            dynamicDim[n->id] = d;
            std::vector<int> dims;
            for (const PinDef& o : def.outputs) dims.push_back(o.dim == 0 ? d : o.dim);
            outDims[n->id] = dims;
        }

        // ---- 画像ノードの番号 ----
        std::map<uint32_t, int> textureIndex;
        const int maxTextures = post ? kMaxPostTextures : kMaxTextures;
        for (const Node* n : order) {
            if (n->kind != Kind::Texture) continue;
            if (static_cast<int>(result.textureNodes.size()) >= maxTextures) {
                result.error = "画像ノードは " + std::to_string(maxTextures) + " つまでです";
                return result;
            }
            textureIndex[n->id] = static_cast<int>(result.textureNodes.size());
            result.textureNodes.push_back(n->id);
        }

        // ---- 定数バッファの番号 ----
        auto addSlot = [&](uint32_t node, int input, bool color) -> int {
            result.slots.push_back(SlotBinding{ node, input, color });
            return static_cast<int>(result.slots.size()) - 1;
        };

        std::ostringstream body;
        auto var = [](uint32_t node, int pin) { return "n" + std::to_string(node) + "_" + std::to_string(pin); };
        const std::string cb = post ? "gPost" : "gGraph";
        const std::string timeRef = post ? "gPost.frame.time" : "gGraph.time";
        auto slotRef = [&cb](int slot) { return cb + ".v[" + std::to_string(slot) + "]"; };

        // ノード n の入力 i を、want 次元の式にする
        auto input = [&](const Node* n, int i, int want) -> std::string {
            const NodeDef& def = GetDef(n->kind);
            const PinDef& pin = def.inputs[i];
            if (const Link* l = graph.LinkInto(n->id, i)) return Cast(var(l->fromNode, l->fromPin), sourceDim(*l), want);
            if (pin.flags & kPinDefaultUV) return Cast("uv", 2, want);
            if (pin.flags & kPinDefaultScreen) return Cast("PostScreen(uv)", 3, want);
            if (pin.flags & kPinDefaultMask) { result.usesMask = true; return Cast("PostMask(uv)", 1, want); }
            const int slot = addSlot(n->id, i, (pin.flags & kPinColor) != 0);
            if (pin.dim == 0) return Cast(slotRef(slot) + ".x", 1, want);       // つないでいない「合わせる」入力は 1 つの値
            static const char* kSwizzle[] = { "", ".x", ".xy", ".xyz", "" };
            return Cast(slotRef(slot) + kSwizzle[pin.dim], pin.dim, want);
        };
        auto declare = [&](const Node* n, int pin, int dim, const std::string& expr) {
            body << "    " << TypeName(dim) << " " << var(n->id, pin) << " = " << expr << ";\n";
        };

        for (const Node* n : order) {
            const int d = dynamicDim[n->id];
            // 「合わせる」入力は、先に左から順に式にしておく (定数バッファの番号が、いつも同じ順になるように)
            std::vector<std::string> dyn;
            {
                const NodeDef& def = GetDef(n->kind);
                for (size_t i = 0; i < def.inputs.size(); ++i) dyn.push_back(def.inputs[i].dim == 0 ? input(n, static_cast<int>(i), d) : std::string());
            }
            auto in = [&](int i) { return dyn[static_cast<size_t>(i)]; };
            body << "    // " << GetDef(n->kind).id << " (" << n->id << ")\n";
            switch (n->kind) {
            case Kind::Output: {
                body << "    PBRSurface surface;\n";
                body << "    surface.baseColor = " << input(n, 0, 3) << ";\n";
                body << "    surface.alpha = " << input(n, 1, 1) << ";\n";
                body << "    surface.metallic = " << input(n, 2, 1) << ";\n";
                body << "    surface.roughness = " << input(n, 3, 1) << ";\n";
                {
                    const std::string emission = input(n, 4, 3);
                    const std::string strength = input(n, 5, 1);
                    body << "    surface.emission = " << emission << " * " << strength << ";\n";
                }
                if (graph.LinkInto(n->id, 6)) {
                    body << "    surface.normalTS = " << input(n, 6, 3) << ";\n";
                    body << "    surface.hasNormal = 1;\n";
                } else {
                    body << "    surface.normalTS = float3(0.0f, 0.0f, 1.0f);\n";
                    body << "    surface.hasNormal = 0;\n";
                }
                body << "    surface.occlusion = " << input(n, 7, 1) << ";\n";
                body << "    return surface;\n";
                break;
            }
            case Kind::Float: {
                const int slot = addSlot(n->id, -1, false);
                declare(n, 0, 1, slotRef(slot) + ".x");
                break;
            }
            case Kind::Color: {
                const int slot = addSlot(n->id, -1, true);
                declare(n, 0, 3, slotRef(slot) + ".xyz");
                declare(n, 1, 1, slotRef(slot) + ".w");
                break;
            }
            case Kind::Time:
                result.usesTime = true;
                declare(n, 0, 1, timeRef + ".x");
                declare(n, 1, 1, timeRef + ".y");
                break;
            case Kind::UV:
                declare(n, 0, 2, "uv");
                break;
            case Kind::ModelColor: {
                const std::string s = "s" + std::to_string(n->id);
                body << "    float4 " << s << " = gBaseMap.Sample(gSampler, " << input(n, 0, 2) << ") * gMaterial.baseColor;\n";
                declare(n, 0, 3, s + ".rgb");
                declare(n, 1, 1, s + ".a");
                break;
            }
            case Kind::Texture: {
                const std::string s = "s" + std::to_string(n->id);
                const char* texture = post ? kPostTextureNames[textureIndex[n->id]] : kTextureNames[textureIndex[n->id]];
                body << "    float4 " << s << " = " << texture << (post ? ".SampleLevel(gLinearWrap, " : ".Sample(gSampler, ") << input(n, 0, 2) << (post ? ", 0.0f);\n" : ");\n");
                const TextureMode mode = static_cast<TextureMode>(n->textureMode);
                if (mode == TextureMode::NormalOpenGL || mode == TextureMode::NormalDirectX) {
                    // -1〜1 に直す。PBR.PS.hlsl と同じく、OpenGL 形式 (緑が上) は緑を反転して、この接空間に合わせる
                    body << "    " << s << ".xyz = " << s << ".xyz * 2.0f - 1.0f;\n";
                    if (mode == TextureMode::NormalOpenGL) body << "    " << s << ".y = -" << s << ".y;\n";
                }
                declare(n, 0, 3, s + ".rgb");
                declare(n, 1, 1, s + ".r");
                declare(n, 2, 1, s + ".g");
                declare(n, 3, 1, s + ".b");
                declare(n, 4, 1, s + ".a");
                break;
            }
            case Kind::Position: declare(n, 0, 3, "input.worldPosition"); break;
            case Kind::Normal: declare(n, 0, 3, "normalize(input.normal)"); break;
            case Kind::ViewDirection: declare(n, 0, 3, "normalize(gCamera.worldPosition - input.worldPosition)"); break;
            case Kind::Fresnel:
                declare(n, 0, 1, "pow(1.0f - saturate(dot(normalize(input.normal), normalize(gCamera.worldPosition - input.worldPosition))), max("
                    + input(n, 0, 1) + ", 0.0001f))");
                break;
            case Kind::Noise: {
                const std::string uvIn = input(n, 0, 2);
                const std::string scale = input(n, 1, 1);
                declare(n, 0, 1, std::string(post ? "PostNoise(" : "MaterialGraphNoise(") + uvIn + " * " + scale + ")");
                break;
            }
            case Kind::Add: declare(n, 0, d, in(0) + " + " + in(1)); break;
            case Kind::Subtract: declare(n, 0, d, in(0) + " - " + in(1)); break;
            case Kind::Multiply: declare(n, 0, d, in(0) + " * " + in(1)); break;
            case Kind::Divide: declare(n, 0, d, in(0) + " / " + in(1)); break;
            case Kind::Lerp: declare(n, 0, d, "lerp(" + in(0) + ", " + in(1) + ", " + in(2) + ")"); break;
            case Kind::OneMinus: declare(n, 0, d, "1.0f - " + in(0)); break;
            case Kind::Negate: declare(n, 0, d, "-" + in(0)); break;
            case Kind::Abs: declare(n, 0, d, "abs(" + in(0) + ")"); break;
            case Kind::Fract: declare(n, 0, d, "frac(" + in(0) + ")"); break;
            case Kind::Sin: declare(n, 0, d, "sin(" + in(0) + ")"); break;
            case Kind::Cos: declare(n, 0, d, "cos(" + in(0) + ")"); break;
            case Kind::Saturate: declare(n, 0, d, "saturate(" + in(0) + ")"); break;
            case Kind::Power: declare(n, 0, d, "pow(max(" + in(0) + ", 0.0f), " + in(1) + ")"); break;
            case Kind::Min: declare(n, 0, d, "min(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Max: declare(n, 0, d, "max(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Clamp: declare(n, 0, d, "clamp(" + in(0) + ", " + in(1) + ", " + in(2) + ")"); break;
            case Kind::Step: declare(n, 0, d, "step(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Smoothstep: declare(n, 0, d, "smoothstep(" + in(0) + ", " + in(1) + ", " + in(2) + ")"); break;
            case Kind::Remap: {
                const std::string x = in(0), a = in(1), b = in(2), c = in(3), e = in(4);
                declare(n, 0, d, c + " + (" + x + " - " + a + ") * (" + e + " - " + c + ") / (" + b + " - " + a + ")");
                break;
            }
            case Kind::Dot: declare(n, 0, 1, "dot(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Length: declare(n, 0, 1, "length(" + in(0) + ")"); break;
            case Kind::Normalize: declare(n, 0, d, d == 1 ? "sign(" + in(0) + ")" : "normalize(" + in(0) + ")"); break;
            case Kind::Split: {
                const std::string s = "v" + std::to_string(n->id);
                body << "    float4 " << s << " = " << input(n, 0, 4) << ";\n";
                declare(n, 0, 1, s + ".x");
                declare(n, 1, 1, s + ".y");
                declare(n, 2, 1, s + ".z");
                declare(n, 3, 1, s + ".w");
                break;
            }
            case Kind::Combine: {
                const std::string x = input(n, 0, 1), y = input(n, 1, 1), z = input(n, 2, 1), w = input(n, 3, 1);
                declare(n, 0, 2, "float2(" + x + ", " + y + ")");
                declare(n, 1, 3, "float3(" + x + ", " + y + ", " + z + ")");
                declare(n, 2, 4, "float4(" + x + ", " + y + ", " + z + ", " + w + ")");
                break;
            }
            case Kind::TilingOffset: {
                const std::string uvIn = input(n, 0, 2);
                const std::string tiling = input(n, 1, 2);
                const std::string offset = input(n, 2, 2);
                declare(n, 0, 2, uvIn + " * " + tiling + " + " + offset);
                break;
            }
            case Kind::Panner: {
                result.usesTime = true;
                const std::string uvIn = input(n, 0, 2);
                const std::string speed = input(n, 1, 2);
                declare(n, 0, 2, uvIn + " + " + speed + " * " + timeRef + ".x");
                break;
            }

            // ============ ポストエフェクト ============
            case Kind::PostOutput: {
                const std::string color = input(n, 0, 3);
                const std::string amount = input(n, 1, 1);
                body << "    float3 fxColor = " << color << ";\n";
                body << "    float fxAmount = saturate((" << amount << ") * gPost.frame.info.x);\n";
                body << "    return float4(lerp(source.rgb, fxColor, fxAmount), source.a);\n";
                break;
            }
            case Kind::ScreenColor: {
                const std::string s = "c" + std::to_string(n->id);
                body << "    float3 " << s << " = PostScreen(" << input(n, 0, 2) << ");\n";
                declare(n, 0, 3, s);
                declare(n, 1, 1, "PostLuminance(" + s + ")");
                break;
            }
            case Kind::ScreenSize:
                declare(n, 0, 2, "gPost.frame.size.zw");
                declare(n, 1, 2, "gPost.frame.size.xy");
                declare(n, 2, 1, "gPost.frame.info.z");
                break;
            case Kind::Depth: {
                result.usesDepth = true;
                const std::string s = "d" + std::to_string(n->id);
                body << "    float " << s << " = PostViewDistance(" << input(n, 0, 2) << ");\n";
                declare(n, 0, 1, s);
                declare(n, 1, 1, s + " / max(gPost.frame.time.w, 0.0001f)");
                break;
            }
            case Kind::Mask:
                result.usesMask = true;
                declare(n, 0, 1, "PostMask(" + input(n, 0, 2) + ")");
                break;
            case Kind::MaskEdge: {
                result.usesMask = true;
                const std::string s = "e" + std::to_string(n->id);
                body << "    float2 " << s << " = PostMaskEdge(" << input(n, 0, 2) << ", " << input(n, 1, 1) << ");\n";
                declare(n, 0, 1, s + ".x");
                declare(n, 1, 1, s + ".y");
                break;
            }
            case Kind::Parameter:
                declare(n, 0, 1, "gPost.frame.params.x");
                declare(n, 1, 1, "gPost.frame.params.y");
                declare(n, 2, 1, "gPost.frame.params.z");
                declare(n, 3, 1, "gPost.frame.params.w");
                declare(n, 4, 1, "gPost.frame.info.x");
                break;
            case Kind::Random: {
                result.usesTime = true;
                const std::string uvIn = input(n, 0, 2), seed = input(n, 1, 1), animate = input(n, 2, 1);
                declare(n, 0, 1, "PostRandom(" + uvIn + ", " + seed + ", " + animate + ")");
                declare(n, 1, 3, "float3(PostRandom(" + uvIn + ", " + seed + " + 11.0f, " + animate + "), PostRandom(" + uvIn + ", " + seed + " + 23.0f, "
                    + animate + "), PostRandom(" + uvIn + ", " + seed + " + 37.0f, " + animate + "))");
                break;
            }
            case Kind::Grayscale: {
                const std::string c = input(n, 0, 3), k = input(n, 1, 1);
                declare(n, 0, 3, "PostGrayscale(" + c + ", " + k + ")");
                break;
            }
            case Kind::Sepia: {
                const std::string c = input(n, 0, 3), k = input(n, 1, 1);
                declare(n, 0, 3, "PostSepia(" + c + ", " + k + ")");
                break;
            }
            case Kind::Vignette: {
                const std::string c = input(n, 0, 3), uvIn = input(n, 1, 2), k = input(n, 2, 1), r = input(n, 3, 1), sm = input(n, 4, 1), col = input(n, 5, 3);
                const std::string s = "v" + std::to_string(n->id);
                body << "    float " << s << " = PostVignette(" << uvIn << ", " << k << ", " << r << ", " << sm << ");\n";
                declare(n, 0, 3, "lerp(" + c + ", " + col + ", " + s + ")");
                declare(n, 1, 1, s);
                break;
            }
            case Kind::BoxBlur: {
                const std::string uvIn = input(n, 0, 2), r = input(n, 1, 1), st = input(n, 2, 1);
                declare(n, 0, 3, "PostBoxBlur(" + uvIn + ", " + r + ", " + st + ")");
                break;
            }
            case Kind::GaussianBlur: {
                const std::string uvIn = input(n, 0, 2), sigma = input(n, 1, 1);
                declare(n, 0, 3, "PostGaussianBlur(" + uvIn + ", " + sigma + ")");
                break;
            }
            case Kind::RadialBlur: {
                const std::string uvIn = input(n, 0, 2), c = input(n, 1, 2), k = input(n, 2, 1), count = input(n, 3, 1);
                declare(n, 0, 3, "PostRadialBlur(" + uvIn + ", " + c + ", " + k + ", " + count + ")");
                break;
            }
            case Kind::DepthOutline: {
                result.usesDepth = true;
                const std::string uvIn = input(n, 0, 2), w = input(n, 1, 1), t = input(n, 2, 1);
                declare(n, 0, 1, "PostDepthEdge(" + uvIn + ", " + w + ", " + t + ")");
                break;
            }
            case Kind::ColorOutline: {
                const std::string uvIn = input(n, 0, 2), w = input(n, 1, 1), t = input(n, 2, 1);
                declare(n, 0, 1, "PostColorEdge(" + uvIn + ", " + w + ", " + t + ")");
                break;
            }
            case Kind::Dissolve: {
                const std::string uvIn = input(n, 0, 2), progress = input(n, 1, 1), edge = input(n, 2, 1), scale = input(n, 3, 1);
                const std::string pattern = graph.LinkInto(n->id, 4) ? input(n, 4, 1) : "PostFbm(" + uvIn + " * " + scale + ")";
                const std::string s = "x" + std::to_string(n->id);
                body << "    float2 " << s << " = PostDissolve(" << pattern << ", " << progress << ", " << edge << ");\n";
                declare(n, 0, 1, s + ".x");
                declare(n, 1, 1, s + ".y");
                break;
            }
            case Kind::Pixelate: {
                const std::string uvIn = input(n, 0, 2), size = input(n, 1, 1);
                declare(n, 0, 2, "PostPixelate(" + uvIn + ", " + size + ")");
                break;
            }
            case Kind::ChromaticAberration: {
                const std::string uvIn = input(n, 0, 2), k = input(n, 1, 1);
                declare(n, 0, 3, "PostChromatic(" + uvIn + ", " + k + ")");
                break;
            }
            default:
                break;
            }
        }

        if (static_cast<int>(result.slots.size()) > kMaxSlots) {
            result.error = "値が多すぎます (" + std::to_string(result.slots.size()) + " / " + std::to_string(kMaxSlots) + ")";
            return result;
        }

        std::ostringstream code;
        if (post) {
            code << "// ポストエフェクトグラフから作ったピクセルシェーダー (MaterialGraph::Generate)\n";
            code << "#include \"PostEffectGraph.hlsli\"\n\n";
            code << "float4 main(PostEffectVSOutput input) : SV_TARGET\n{\n";
            code << "    float2 uv = input.uv;\n";
            code << "    float4 source = gSource.SampleLevel(gPointClamp, uv, 0.0f);\n";
            code << body.str();
            code << "}\n";
            result.code = code.str();
            result.hash = Fnv1a(result.code);
            result.ok = true;
            return result;
        }
        code << "// マテリアルグラフから作ったピクセルシェーダー (MaterialGraph::Generate)\n";
        code << "#include \"PBRLighting.hlsli\"\n\n";
        code << "struct MaterialGraphConstants\n{\n    float32_t4 time;\n    float32_t4 v[" << kMaxSlots << "];\n};\n";
        code << "ConstantBuffer<MaterialGraphConstants> gGraph : register(b6);\n\n";
        code << "float MaterialGraphHash(float2 p)\n{\n"
                "    p = frac(p * float2(123.34f, 456.21f));\n"
                "    p += dot(p, p + 45.32f);\n"
                "    return frac(p.x * p.y);\n}\n\n";
        code << "float MaterialGraphNoise(float2 p)\n{\n"
                "    float2 i = floor(p);\n"
                "    float2 f = frac(p);\n"
                "    float a = MaterialGraphHash(i);\n"
                "    float b = MaterialGraphHash(i + float2(1.0f, 0.0f));\n"
                "    float c = MaterialGraphHash(i + float2(0.0f, 1.0f));\n"
                "    float d = MaterialGraphHash(i + float2(1.0f, 1.0f));\n"
                "    float2 u = f * f * (3.0f - 2.0f * f);\n"
                "    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);\n}\n\n";
        code << "PBRSurface EvaluateMaterialGraph(VertexShaderOutput input, float32_t2 uv)\n{\n";
        code << body.str();
        code << "}\n\n";
        code << "PixelShaderOutput main(VertexShaderOutput input)\n{\n";
        code << "    float32_t2 uv = PBRMaterialUV(input);\n";
        code << "    return ShadePBR(input, EvaluateMaterialGraph(input, uv), uv);\n";
        code << "}\n";
        result.code = code.str();
        result.hash = Fnv1a(result.code);
        result.ok = true;
        return result;
    }

    void FillConstants(const Graph& graph, const Generated& generated, Constants& constants) {
        FillSlots(graph, generated, constants.v);
    }

    void FillSlots(const Graph& graph, const Generated& generated, float (*v)[4]) {
        const size_t count = (std::min)(generated.slots.size(), static_cast<size_t>(kMaxSlots));
        for (size_t s = 0; s < count; ++s) {
            const SlotBinding& b = generated.slots[s];
            const Node* n = graph.Find(b.node);
            float* dst = v[s];
            if (!n) { dst[0] = dst[1] = dst[2] = dst[3] = 0.0f; continue; }
            const std::array<float, 4>& src = b.input < 0 ? n->value : n->inputs[(std::min)(b.input, kMaxInputs - 1)];
            for (int k = 0; k < 4; ++k) dst[k] = src[k];
            if (b.color) for (int k = 0; k < 3; ++k) dst[k] = SrgbToLinear((std::max)(0.0f, dst[k]));
        }
    }

} // namespace EGGEngine::MaterialGraph
