#pragma once
// ============================================================
// BehaviorTreeData : ビヘイビアツリーの「データ」(純粋なデータ + JSON 入出力)
//   Release でも使う。エディタ(BehaviorTreeEditorWindow)と実行(BehaviorTreeRunner)の共通の唯一の情報源。
//
//   ノード  : 種類 / 名前 / キャンバス上の位置 / 種類ごとの設定
//   リンク  : 親ノード → 子ノード。重み(weight)と、IfIntent / IfDifficulty / IfValue の分岐条件を持つ
//   データリンク : 値ノードの出力 → ノードの入力ピン (値の流れ。ツリーの親子とは別)
//   狙い    : AI が「今何をしたいか」を表す名前(Attack, Flee ...)。全ツリー共通で resources/ai/intents.json に保存
//   難易度  : ゲームの難易度の名前(Easy, Normal, Hard ...)。全ツリー共通で resources/ai/difficulties.json に保存。
//             今の難易度は DifficultyManager (EGGEngine/AI/DifficultyManager.h) がどこからでも取得・変更できる
//
//   ツリーのノード (上から順に実行される物)
//     Root             : 入口。子は1つ
//     WeightedSelector : 子から「重み」で1つ選んで実行(失敗したら、残りから重みで選び直す)
//     Sequence         : 子を上から順に実行。1つでも失敗したらそこで失敗
//     IfIntent         : 現在の狙いに一致する分岐だけを候補にして、その中から重みで選ぶ(一致なし → 条件が空の分岐)
//     SetIntent        : 狙いを設定する
//     IfDifficulty     : 今の難易度に一致する分岐だけを候補にして、その中から重みで選ぶ(一致なし → 条件が空の分岐)
//     IfValue          : 入力 value を、分岐ごとの条件 (< 5、between 3 10、true など) で調べ、合った分岐から重みで選ぶ
//                        (合う物が無ければ条件が空 (else) の分岐)
//     Condition        : 入力 condition が true なら成功、false なら失敗 (Sequence の途中に置くと「〜のときだけ」)
//     SetVariable      : AI の変数 (Blackboard) に入力 value を入れる。GetVariable で読める
//     SetField         : オブジェクトのコンポーネントの値を書き換える (速さを変えるなど)
//     Action           : 行動(名前だけ。実際の動きはゲーム側が名前で受け取る)。入力 param をつなぐと "名前:値" になる
//     SubTree          : 別のツリーを呼び出す
//     ※ 重みを使うノードは、子ごとに「重み」の入力ピンを持つ。値をつなぐと、その値が重みになる (体力で確率を変えるなど)
//
//   値のノード (出力ピンから、ほかのノードの入力ピンへつなぐ。毎回の判断のたびに計算し直す)
//     Constant     : 決まった値
//     GetObject    : オブジェクト (自分 / 名前 / タグ / 自分の子 / 親)
//     GetField     : オブジェクトのコンポーネントの値 (C++ のコンポーネント・AngelScript の変数・Transform)
//     GetVariable  : AI の変数 (SetVariable / スクリプトの AI::SetFloat などで入れた物。intent / difficulty / time も読める)
//     Math         : 計算 (四則演算・絶対値・距離・長さ・正規化・内積・Clamp・Lerp など)
//     Compare      : 比べる (< <= > >= == !=) → 真偽
//     Logic        : And / Or / Xor / Not
//     Random       : 乱数 (Range / Integer / Chance)
//   入力ピンにつながっていないときは、ノードに書いた値 (literals) を使う
// ============================================================
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "BehaviorTreeValue.h"

namespace EGGEngine::AI {

    constexpr const char* kAssetDir = "resources/ai";
    constexpr const char* kAssetExt = ".bt.json";

    enum class NodeType {
        Root, WeightedSelector, Sequence, IfIntent, SetIntent, Action, SubTree, IfDifficulty,
        Condition, IfValue, SetVariable, SetField,
        // 値のノード (GetGameObject の表示名は "GetObject"。Windows の GetObject マクロとぶつからないように)
        Constant, GetGameObject, GetField, GetVariable, Math, Compare, Logic, Random,
    };

    inline const char* ToString(NodeType t) {
        switch (t) {
        case NodeType::Root:             return "Root";
        case NodeType::WeightedSelector: return "WeightedSelector";
        case NodeType::Sequence:         return "Sequence";
        case NodeType::IfIntent:         return "IfIntent";
        case NodeType::SetIntent:        return "SetIntent";
        case NodeType::Action:           return "Action";
        case NodeType::SubTree:          return "SubTree";
        case NodeType::IfDifficulty:     return "IfDifficulty";
        case NodeType::Condition:        return "Condition";
        case NodeType::IfValue:          return "IfValue";
        case NodeType::SetVariable:      return "SetVariable";
        case NodeType::SetField:         return "SetField";
        case NodeType::Constant:         return "Constant";
        case NodeType::GetGameObject:        return "GetObject";
        case NodeType::GetField:         return "GetField";
        case NodeType::GetVariable:      return "GetVariable";
        case NodeType::Math:             return "Math";
        case NodeType::Compare:          return "Compare";
        case NodeType::Logic:            return "Logic";
        case NodeType::Random:           return "Random";
        }
        return "?";
    }

    inline bool NodeTypeFromString(const std::string& s, NodeType& out) {
        static const NodeType all[] = { NodeType::Root, NodeType::WeightedSelector, NodeType::Sequence,
                                        NodeType::IfIntent, NodeType::SetIntent, NodeType::Action, NodeType::SubTree,
                                        NodeType::IfDifficulty, NodeType::Condition, NodeType::IfValue, NodeType::SetVariable,
                                        NodeType::SetField, NodeType::Constant, NodeType::GetGameObject, NodeType::GetField,
                                        NodeType::GetVariable, NodeType::Math, NodeType::Compare, NodeType::Logic, NodeType::Random };
        for (NodeType t : all) {
            if (s == ToString(t)) { out = t; return true; }
        }
        return false;
    }

    // 値のノードか (ツリーの親子にはならず、出力ピンから値を出すだけ)
    inline bool IsValueNode(NodeType t) {
        return t == NodeType::Constant || t == NodeType::GetGameObject || t == NodeType::GetField || t == NodeType::GetVariable ||
            t == NodeType::Math || t == NodeType::Compare || t == NodeType::Logic || t == NodeType::Random;
    }

    // ツリーの入力ピン (親から) / 出力ピン (子へ) を持つか
    inline bool HasInput(NodeType t) { return t != NodeType::Root && !IsValueNode(t); }
    inline bool HasOutput(NodeType t) {
        return t == NodeType::Root || t == NodeType::WeightedSelector || t == NodeType::Sequence || t == NodeType::IfIntent ||
            t == NodeType::IfDifficulty || t == NodeType::IfValue;
    }

    // 子の選び方に「重み」を使うノードか(リンクに重みを表示・編集する対象)
    inline bool UsesWeights(NodeType t) {
        return t == NodeType::WeightedSelector || t == NodeType::IfIntent || t == NodeType::IfDifficulty || t == NodeType::IfValue;
    }

    // ============================================================
    // 値のノードの種類ごとの「演算」(Math / Compare / Logic / Random / GetObject の op)
    //   inputs : 入力ピンの名前 (表示名もこれ)
    // ============================================================
    struct OpInfo {
        const char* name;
        std::vector<const char*> inputs;
        const char* description;
    };

    inline const std::vector<OpInfo>& MathOps() {
        static const std::vector<OpInfo> ops = {
            { "Add",       { "a", "b" },        "a + b (ベクトル同士・ベクトルと数も足せる。文字列ならつなげる)" },
            { "Subtract",  { "a", "b" },        "a - b (位置 b から位置 a へのベクトル)" },
            { "Multiply",  { "a", "b" },        "a × b" },
            { "Divide",    { "a", "b" },        "a ÷ b (0 で割ると 0)" },
            { "Modulo",    { "a", "b" },        "a を b で割った余り" },
            { "Power",     { "a", "b" },        "a の b 乗" },
            { "Min",       { "a", "b" },        "小さい方" },
            { "Max",       { "a", "b" },        "大きい方" },
            { "Abs",       { "a" },             "絶対値 (ベクトルは成分ごと)" },
            { "Negate",    { "a" },             "符号を逆にする" },
            { "Sqrt",      { "a" },             "平方根" },
            { "Floor",     { "a" },             "切り捨て" },
            { "Ceil",      { "a" },             "切り上げ" },
            { "Round",     { "a" },             "四捨五入" },
            { "Sign",      { "a" },             "正なら 1、負なら -1、0 なら 0" },
            { "Length",    { "a" },             "ベクトルの長さ (数なら絶対値)" },
            { "Distance",  { "a", "b" },        "a と b の距離 (オブジェクトをつなぐと、その位置どうしの距離)" },
            { "Direction", { "from", "to" },    "from から to への向き (長さ 1)" },
            { "Normalize", { "a" },             "長さ 1 のベクトルにする" },
            { "Dot",       { "a", "b" },        "内積 (向きが同じなら 1、横なら 0、逆なら -1。正規化したベクトルどうしのとき)" },
            { "Cross",     { "a", "b" },        "外積" },
            { "Clamp",     { "value", "min", "max" }, "min〜max に収める" },
            { "Lerp",      { "a", "b", "t" },   "a と b の間 (t = 0 で a、1 で b)" },
            { "Remap",     { "value", "inMin", "inMax", "outMin", "outMax" }, "inMin〜inMax の値を outMin〜outMax に変える (例: 距離 2〜10 を 重み 5〜1 に)" },
            { "X",         { "a" },             "ベクトルの x" },
            { "Y",         { "a" },             "ベクトルの y" },
            { "Z",         { "a" },             "ベクトルの z" },
            { "Vector",    { "x", "y", "z" },   "3 つの数からベクトルを作る" },
            { "Flatten",   { "a" },             "y を 0 にする (地面の上での距離・向きに使う)" },
        };
        return ops;
    }

    inline const std::vector<OpInfo>& CompareOps() {
        static const std::vector<OpInfo> ops = {
            { "<",  { "a", "b" }, "a が b より小さい" },
            { "<=", { "a", "b" }, "a が b 以下" },
            { ">",  { "a", "b" }, "a が b より大きい" },
            { ">=", { "a", "b" }, "a が b 以上" },
            { "==", { "a", "b" }, "a と b が同じ (文字列・オブジェクトも比べられる)" },
            { "!=", { "a", "b" }, "a と b が違う" },
            { "Between", { "value", "min", "max" }, "min 以上 max 以下" },
        };
        return ops;
    }

    inline const std::vector<OpInfo>& LogicOps() {
        static const std::vector<OpInfo> ops = {
            { "And", { "a", "b" }, "両方 true" },
            { "Or",  { "a", "b" }, "どちらかが true" },
            { "Xor", { "a", "b" }, "片方だけ true" },
            { "Not", { "a" },      "true と false を逆にする" },
        };
        return ops;
    }

    inline const std::vector<OpInfo>& RandomOps() {
        static const std::vector<OpInfo> ops = {
            { "Range",   { "min", "max" }, "min〜max の小数 (1 回の判断の中では同じ値)" },
            { "Integer", { "min", "max" }, "min〜max の整数 (max も含む)" },
            { "Chance",  { "p" },          "確率 p (0〜1) で true" },
        };
        return ops;
    }

    // GetObject の op (どのオブジェクトか)。key に名前 / タグを書く
    inline const std::vector<OpInfo>& ObjectModes() {
        static const std::vector<OpInfo> ops = {
            { "Self",   {},          "ツリーを動かしているオブジェクト" },
            { "Name",   {},          "名前で探す (key)" },
            { "Tag",    {},          "タグで探す (key)。例: Player" },
            { "Child",  {},          "自分の子孫から名前で探す (key)" },
            { "Parent", {},          "自分の親" },
            { "Input",  { "object" }, "入力ピンのオブジェクト (GetField の Object 型の値など)" },
        };
        return ops;
    }

    // type の op の一覧 (op を持たない種類は空)
    inline const std::vector<OpInfo>* OpsOf(NodeType t) {
        switch (t) {
        case NodeType::Math:      return &MathOps();
        case NodeType::Compare:   return &CompareOps();
        case NodeType::Logic:     return &LogicOps();
        case NodeType::Random:    return &RandomOps();
        case NodeType::GetGameObject: return &ObjectModes();
        default: return nullptr;
        }
    }

    inline const OpInfo* FindOp(NodeType t, const std::string& op) {
        const auto* ops = OpsOf(t);
        if (!ops) return nullptr;
        for (const auto& o : *ops) if (op == o.name) return &o;
        return nullptr;
    }

    // IfValue の分岐の条件 (BTLink::cmp)
    inline const std::vector<OpInfo>& BranchConditions() {
        static const std::vector<OpInfo> ops = {
            { "",        {},             "else (ほかのどれにも合わないとき)" },
            { "true",    {},             "値が true (0 でない数・空でない文字列なども)" },
            { "false",   {},             "値が false" },
            { "<",       { "a" },        "値 < a" },
            { "<=",      { "a" },        "値 <= a" },
            { ">",       { "a" },        "値 > a" },
            { ">=",      { "a" },        "値 >= a" },
            { "==",      { "a" },        "値 == a (文字列も比べられる)" },
            { "!=",      { "a" },        "値 != a" },
            { "between", { "a", "b" },   "a <= 値 <= b" },
        };
        return ops;
    }

    // ---------------- ファイル ----------------
    inline std::string AssetPath(const std::string& name) {
        return std::string(kAssetDir) + "/" + name + kAssetExt;
    }

    // resources/ai/*.bt.json のツリー名一覧
    inline std::vector<std::string> ListAssetNames() {
        std::vector<std::string> names;
        const std::string ext = kAssetExt;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(kAssetDir, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string file = it->path().filename().string();
            if (file.size() > ext.size() && file.compare(file.size() - ext.size(), ext.size(), ext) == 0) {
                names.push_back(file.substr(0, file.size() - ext.size()));
            }
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    // ============================================================
    // Action の一覧(ゲーム側のコードが「この名前の Action を実行できる」と登録する)
    //   エディタの Action ノードで選択肢と説明として出る。登録していない名前も使える(自由入力)
    //   "Wait:1.5" のような ":値" 付きの名前は、":" より前で探す
    // ============================================================
    class ActionCatalog {
    public:
        struct Entry {
            std::string name;
            std::string description;
            std::string group;      // エディタでの見出し(「陶芸の敵: 行動」など)
        };

        static ActionCatalog& Get() { static ActionCatalog c; return c; }

        void Register(const std::string& name, const std::string& description, const std::string& group = std::string()) {
            for (auto& e : entries_) {
                if (e.name == name) { e.description = description; e.group = group; return; }
            }
            entries_.push_back({ name, description, group });
        }

        const std::vector<Entry>& Entries() const { return entries_; }

        const Entry* Find(const std::string& actionName) const {
            const std::string base = actionName.substr(0, actionName.find(':'));
            for (const auto& e : entries_) {
                if (e.name == base) return &e;
            }
            return nullptr;
        }

    private:
        std::vector<Entry> entries_;
    };

    // ============================================================
    // 狙い(Intent)の一覧。全ツリー共通。エディタの入力欄から追加し、ノードで選ぶ
    // ============================================================
    class IntentRegistry {
    public:
        static IntentRegistry& Get() { static IntentRegistry r; return r; }
        static constexpr const char* kPath = "resources/ai/intents.json";

        const std::vector<std::string>& Intents() const { return intents_; }

        bool Contains(const std::string& name) const {
            return std::find(intents_.begin(), intents_.end(), name) != intents_.end();
        }

        // 追加して保存する。空 / 重複なら false
        bool Add(std::string name);

        void Remove(const std::string& name);

        void Load();

        void Save() const;

    private:
        IntentRegistry() { Load(); }
        std::vector<std::string> intents_;
    };

    // ============================================================
    // 難易度の一覧。全ツリー共通。エディタの入力欄から追加し、IfDifficulty の分岐で選ぶ
    //   並び順 = 簡単な順にしておくと分かりやすい (DifficultyManager は、まだ決めていなければ最初の物を今の難易度にする)
    // ============================================================
    class DifficultyRegistry {
    public:
        static DifficultyRegistry& Get() { static DifficultyRegistry r; return r; }
        static constexpr const char* kPath = "resources/ai/difficulties.json";

        const std::vector<std::string>& Difficulties() const { return difficulties_; }

        bool Contains(const std::string& name) const {
            return std::find(difficulties_.begin(), difficulties_.end(), name) != difficulties_.end();
        }

        // 追加して保存する。空 / 重複なら false
        bool Add(std::string name);
        void Remove(const std::string& name);
        // 並びを 1 つ上 (-1) / 下 (+1) へ動かして保存する
        void Move(const std::string& name, int direction);
        void Load();
        void Save() const;

    private:
        DifficultyRegistry() { Load(); }
        std::vector<std::string> difficulties_;
    };

    // ============================================================
    // ノード / リンク / アセット
    // ============================================================
    struct BTNode {
        uint32_t id = 0;
        NodeType type = NodeType::Action;
        std::string name;           // 表示名。Action ではこれがアクション名
        float x = 0.0f;             // キャンバス上の位置
        float y = 0.0f;
        std::string intent;         // SetIntent: 設定する狙い
        std::string subTree;        // SubTree: 呼び出すツリー名

        // ---- 値を使うノード ----
        std::string op;             // Math / Compare / Logic / Random の演算、GetObject の探し方
        std::string key;            // GetObject: 名前 / タグ   GetVariable / SetVariable: 変数名
        std::string component;      // GetField / SetField: コンポーネント名 ("Transform" / "Health" など)
        int index = 0;              // GetField / SetField: 同じコンポーネントが複数あるときの番号 (0 から)
        std::string field;          // GetField / SetField: 値の名前
        BTValue value;              // Constant: 値
        BTValue test;               // GetObject / GetField / GetVariable: Dry Run で使う値 (ゲームの世界が無いので)
        std::map<std::string, BTValue> literals;   // 入力ピンにつながっていないときの値 (ピンの key → 値)
    };

    struct BTLink {
        uint32_t id = 0;
        uint32_t from = 0;          // 親(出力ピン側)
        uint32_t to = 0;            // 子(入力ピン側)
        float weight = 1.0f;        // WeightedSelector / IfIntent での選ばれやすさ
        std::string intent;         // IfIntent の分岐条件(空 = 「それ以外」)
        std::string difficulty;     // IfDifficulty の分岐条件(空 = 「それ以外」)
        std::string cmp;            // IfValue の分岐条件 (BranchConditions の name。空 = 「それ以外」)
        std::string cmpA;           // IfValue の分岐条件の値 (数か文字列)
        std::string cmpB;           // between の上限
    };

    // データリンク : 値ノード from の出力 → ノード to の入力ピン port
    struct BTDataLink {
        uint32_t id = 0;
        uint32_t from = 0;
        uint32_t to = 0;
        std::string port;
    };

    // 入力ピン 1 つ
    struct PortDef {
        std::string key;            // データリンクの port / literals の key
        std::string label;          // 表示名
    };

    class BTAsset {
    public:
        std::string name;
        std::vector<BTNode> nodes;
        std::vector<BTLink> links;
        std::vector<BTDataLink> dataLinks;

        // Root だけがある空のツリーにする
        void InitEmpty();

        uint32_t AddNode(NodeType type, const std::string& nodeName, float x, float y);

        BTNode* FindNode(uint32_t id) { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
        const BTNode* FindNode(uint32_t id) const { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
        BTLink* FindLink(uint32_t id) { for (auto& l : links) if (l.id == id) return &l; return nullptr; }
        const BTLink* FindLink(uint32_t id) const { for (auto& l : links) if (l.id == id) return &l; return nullptr; }
        BTDataLink* FindDataLink(uint32_t id) { for (auto& l : dataLinks) if (l.id == id) return &l; return nullptr; }
        const BTDataLink* FindDataLink(uint32_t id) const { for (auto& l : dataLinks) if (l.id == id) return &l; return nullptr; }
        // node の入力ピン port につながっているデータリンク (無ければ nullptr)
        const BTDataLink* DataLinkTo(uint32_t node, const std::string& port) const {
            for (const auto& l : dataLinks) if (l.to == node && l.port == port) return &l;
            return nullptr;
        }

        // node の入力ピンの一覧 (種類・op・子の数で変わる)
        std::vector<PortDef> InputPorts(const BTNode& node) const;

        uint32_t RootId() const;

        // Root 以外を削除(つながっているリンクも消える。子は切り離されて残る)
        void RemoveNode(uint32_t id);

        void RemoveLink(uint32_t id);

        // nodeId の子リンク。子ノードの y(上→下)の順。Sequence の実行順はこの順
        std::vector<const BTLink*> ChildLinks(uint32_t nodeId) const;

        const BTLink* ParentLink(uint32_t nodeId) const;

        // node が ancestor 自身、またはその子孫なら true
        bool IsDescendant(uint32_t node, uint32_t ancestor) const;

        // from の出力 → to の入力 をつなぐ。ルールに反する場合は何もせず false
        //   ・出力ピンを持たないノード(Action など) / 入力ピンを持たないノード(Root) は不可
        //   ・循環になる接続は不可
        //   ・子は親を1つしか持てない(既存の親リンクは付け替える)
        //   ・Root の子は1つだけ(既存の子は外れる)
        bool Connect(uint32_t from, uint32_t to);

        // 値ノード from の出力 → to の入力ピン port をつなぐ (そのピンの前の接続は外れる)。ルールに反する場合は false
        //   ・from は値のノード / port は to の入力ピン / 値の流れが輪にならない
        bool ConnectData(uint32_t from, uint32_t to, const std::string& port);
        void RemoveDataLink(uint32_t id);
        // 無くなったピン (op を変えた・子を外した) へのデータリンクを消す
        void PruneDataLinks();
        // 値ノード node の出力が、(回り回って) target の入力に使われているか
        bool FeedsInto(uint32_t node, uint32_t target) const;

        // ---------------- JSON ----------------
        // 保存するときと同じ JSON (エディタの「元に戻す」で、変わったかを比べるのにも使う)
        nlohmann::json ToJson() const;
        bool SaveToFile(const std::string& path) const;

        bool LoadFromFile(const std::string& path);

    private:
        uint32_t nextId_ = 1;
    };

} // namespace EGGEngine::AI