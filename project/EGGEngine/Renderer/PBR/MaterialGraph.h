#pragma once
// ============================================================
// MaterialGraph : マテリアルグラフ (ノードをつないで、PBR の質感を作るシェーダーを組み立てる)
//
//   ・ファイル : resources/materials/<名前>.matgraph.json (Material コンポーネントの graph で選ぶ)
//   ・ノードの出力をノードの入力へつないで、最後に「マテリアル出力」ノードの
//     下地の色・不透明度・金属・粗さ・発光・発光の強さ・法線・遮蔽 に入れる
//   ・Generate でピクセルシェーダー (HLSL) を作る。ライトの計算は EngineResources/Shaders/PBRLighting.hlsli (PBR.PS.hlsl と同じ)
//   ・数値 (値ノード・色ノード・つないでいない入力の値) は定数バッファ (b6) に入れるので、
//     値を変えるだけならコンパイルし直さない (つなぎ方・ノードを変えたときだけ、シェーダーが変わる)
//   ・画像ノードは 4 つまで (t1〜t4 に入れる)。「モデルの色」ノードはモデル自身の画像 (t0) × モデル・Material の色
//
//   入力の形 (dim) : 1 = float、2 = float2、3 = float3、4 = float4、0 = つないだ物に合わせる (足し算などの計算ノード)
//     違う形をつないだときは、HLSL と同じように合わせる (1 → 全部に同じ値、大きい → 前から切り取る、小さい → 0 / 1 で足す)
//     「つないだ物に合わせる」入力をつないでいないときは、1 つの値 (x) を全部に使う
//
//   エンジン (DirectX) に依存しない (データとシェーダーの文字を作るだけ)。GPU 側は MaterialGraphLibrary
//
//   ポストエフェクトグラフ (Domain::PostEffect) : 同じしくみで、画面に掛けるエフェクトのシェーダーを作る
//   ・ファイル : resources/posteffects/<名前>.postfx.json (PostEffect コンポーネントの graph で選ぶ)
//   ・「エフェクト出力」ノードの 色 と 範囲 で描く : 結果 = lerp(元の画面, 色, 範囲 × コンポーネントの intensity)
//     色をつながなければ元の画面、範囲をつながなければマスク (Object の PostEffect は付けたオブジェクトの所、Screen は画面全体 = 1)
//   ・画面の色 / 奥行き / マスク / ぼかし / 輪郭 / 放射ブラー / ディゾルブ / ランダム などのノードが使える
//   ・GPU 側は PostEffectLibrary (コンパイル) と ScreenEffects (描画)
// ============================================================
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <externals/nlohmann/json.hpp>

namespace EGGEngine::MaterialGraph {

    constexpr int kMaxInputs = 8;           // 1 つのノードの入力の最大 (マテリアル出力が 8)
    constexpr int kMaxTextures = 4;         // 画像ノードの最大 (t1〜t4)
    constexpr int kMaxSlots = 256;          // 定数バッファの float4 の数
    constexpr const char* kFileExtension = ".matgraph.json";
    constexpr const char* kFolder = "resources/materials";
    constexpr const char* kPostFileExtension = ".postfx.json";
    constexpr const char* kPostFolder = "resources/posteffects";
    constexpr int kMaxPostTextures = 4;     // ポストエフェクトの画像ノードの最大 (t3〜t6)

    // グラフの種類
    enum class Domain : uint8_t {
        Material = 0,       // マテリアル (モデルの質感)
        PostEffect = 1,     // ポストエフェクト (画面に掛ける)
    };
    const char* FileExtension(Domain domain);
    const char* Folder(Domain domain);

    enum class Kind : uint8_t {
        Output,
        // 入力
        Float, Color, Time, UV, ModelColor, Texture, Position, Normal, ViewDirection, Fresnel, Noise,
        // 計算
        Add, Subtract, Multiply, Divide, Lerp, OneMinus, Negate, Abs, Fract, Sin, Cos, Saturate,
        Power, Min, Max, Clamp, Step, Smoothstep, Remap, Dot, Length, Normalize,
        // ベクトル・UV
        Split, Combine, TilingOffset, Panner,
        // ---- ポストエフェクト ----
        PostOutput,
        ScreenColor, ScreenSize, Depth, Mask, MaskEdge, Parameter, Random,
        Grayscale, Sepia, Vignette, BoxBlur, GaussianBlur, RadialBlur, DepthOutline, ColorOutline, Dissolve,
        Pixelate, ChromaticAberration,
        Count
    };

    // 入力 / 出力のピン
    enum PinFlag : uint8_t {
        kPinColor = 1 << 0,         // 色 (エディタは色を選ぶ欄。値は sRGB で持ち、定数バッファにはリニアで入れる)
        kPinDefaultUV = 1 << 1,     // つないでいなければ、モデルの UV (Material の tiling / offset 込み) を使う
        kPinOnlyConnected = 1 << 2, // つないだときだけ使う (法線)
        kPinDefaultScreen = 1 << 3, // (ポストエフェクト) つないでいなければ、その場所の画面の色
        kPinDefaultMask = 1 << 4,   // (ポストエフェクト) つないでいなければ、マスク (Screen = 1)
    };
    struct PinDef {
        const char* name;
        int dim;                    // 0 = つないだ物に合わせる
        std::array<float, 4> def;   // つないでいないときの値 (初期値)
        uint8_t flags;
    };
    struct NodeDef {
        Kind kind;
        const char* id;             // ファイルに書く名前 (英語)
        const char* label;          // エディタに出す名前
        const char* category;       // 追加メニューの分類
        std::vector<PinDef> inputs;
        std::vector<PinDef> outputs;
        const char* help;           // 説明 (ツールチップ)
    };

    const NodeDef& GetDef(Kind kind);
    bool KindFromId(const std::string& id, Kind& out);
    // 追加メニューに出す種類 (出力ノード以外)
    const std::vector<Kind>& AddableKinds();
    // そのグラフの種類で使えるノードか
    bool InDomain(Kind kind, Domain domain);
    // 出力ノードの種類 (マテリアル出力 / エフェクト出力)
    Kind OutputKind(Domain domain);
    // 追加メニューの分類 (並び順)
    const std::vector<const char*>& Categories(Domain domain);

    // 画像ノードの読み方
    enum class TextureMode : int { Color = 0, Data = 1, NormalOpenGL = 2, NormalDirectX = 3 };
    const std::vector<std::string>& TextureModeNames();

    struct Node {
        uint32_t id = 0;
        Kind kind = Kind::Float;
        float x = 0.0f, y = 0.0f;                                   // キャンバスの位置
        std::array<std::array<float, 4>, kMaxInputs> inputs{};     // つないでいない入力の値
        std::array<float, 4> value{ 0.0f, 0.0f, 0.0f, 1.0f };       // 値ノード (x) / 色ノード (sRGB + a)
        std::string texture;                                        // 画像ノードのファイル (resources/...)
        int textureMode = 0;                                        // TextureMode
    };

    struct Link {
        uint32_t id = 0;
        uint32_t fromNode = 0;
        int fromPin = 0;
        uint32_t toNode = 0;
        int toPin = 0;
    };

    struct Graph {
        Domain domain = Domain::Material;
        std::vector<Node> nodes;
        std::vector<Link> links;
        uint32_t nextId = 1;

        Node* Find(uint32_t id);
        const Node* Find(uint32_t id) const;
        const Node* FindOutput() const;
        // 種類の初期値で足す。戻り値はノードの番号
        uint32_t AddNode(Kind kind, float x, float y);
        void RemoveNode(uint32_t id);       // つながっている線も消す (出力ノードは消さない)
        // from の出力 fromPin → to の入力 toPin。同じ入力に入っていた線は差し替える。ループになるなら false
        bool Connect(uint32_t fromNode, int fromPin, uint32_t toNode, int toPin);
        void RemoveLink(uint32_t id);
        const Link* LinkInto(uint32_t node, int pin) const;
        // from から辿って to に着くか (ループの確認)
        bool Reaches(uint32_t from, uint32_t to) const;

        // 新しいグラフ : マテリアル = モデルの色 → 下地の色 / 不透明度、ポストエフェクト = グレースケール → 色
        static Graph MakeDefault(Domain domain = Domain::Material);

        nlohmann::json ToJson() const;
        static bool FromJson(const nlohmann::json& j, Graph& out, std::string& error);
    };

    // 定数バッファの 1 つ (float4) に何を入れるか
    struct SlotBinding {
        uint32_t node = 0;
        int input = -1;             // -1 = ノードの値 (値ノード・色ノード)、0〜 = つないでいない入力
        bool color = false;         // sRGB → リニアにして入れる
    };

    struct Generated {
        bool ok = false;
        std::string error;
        std::string code;           // ピクセルシェーダー (HLSL)
        uint64_t hash = 0;          // code の値 (同じならコンパイルし直さなくてよい)
        std::vector<SlotBinding> slots;
        std::vector<uint32_t> textureNodes;     // [i] = t(i + 1) に入れる画像ノード (ポストエフェクトは t(i + 3))
        bool usesTime = false;
        bool usesDepth = false;                 // (ポストエフェクト) 奥行きを読む
        bool usesMask = false;                  // (ポストエフェクト) マスクを読む
    };

    // シェーダーを作る (つながっていないノードは使わない)
    Generated Generate(const Graph& graph);

    // GPU に送る定数 (シェーダーの MaterialGraphConstants と同じ並び)
    struct Constants {
        float time[4] = {};                     // x = 秒、y = sin(秒)
        float v[kMaxSlots][4] = {};
    };
    static_assert(sizeof(Constants) == 16 * (kMaxSlots + 1), "MaterialGraphConstants と大きさを合わせること");

    // generated.slots に従って、グラフの今の値を constants に入れる (time は入れない)
    void FillConstants(const Graph& graph, const Generated& generated, Constants& constants);
    // 同じ (値の並び v[kMaxSlots][4] に入れる。ポストエフェクトの定数用)
    void FillSlots(const Graph& graph, const Generated& generated, float (*v)[4]);

    float SrgbToLinear(float c);

} // namespace EGGEngine::MaterialGraph
