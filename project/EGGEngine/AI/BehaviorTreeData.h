#pragma once
// ============================================================
// BehaviorTreeData : ビヘイビアツリーの「データ」(純粋なデータ + JSON 入出力)
//   Release でも使う。エディタ(BehaviorTreeEditorWindow)と実行(BehaviorTreeRunner)の共通の唯一の情報源。
//
//   ノード  : 種類 / 名前 / キャンバス上の位置 / 種類ごとの設定
//   リンク  : 親ノード → 子ノード。重み(weight)と、IfIntent の分岐条件(intent)を持つ
//   狙い    : AI が「今何をしたいか」を表す名前(Attack, Flee ...)。全ツリー共通で resources/ai/intents.json に保存
//
//   ノード種類(今は「何の意味もない」基盤。意味は Action の名前をイベントとして外へ出すところまで)
//     Root             : 入口。子は1つ
//     WeightedSelector : 子から「重み」で1つ選んで実行(失敗したら、残りから重みで選び直す)
//     Sequence         : 子を上から順に実行。1つでも失敗したらそこで失敗
//     IfIntent         : 現在の狙いに一致する分岐だけを候補にして、その中から重みで選ぶ(一致なし → 条件が空の分岐)
//     SetIntent        : 狙いを設定する
//     Action           : 行動(名前だけ。実際の動きはゲーム側が名前で受け取る)
//     SubTree          : 別のツリーを呼び出す
// ============================================================
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>

namespace EGGEngine::AI {

    constexpr const char* kAssetDir = "resources/ai";
    constexpr const char* kAssetExt = ".bt.json";

    enum class NodeType { Root, WeightedSelector, Sequence, IfIntent, SetIntent, Action, SubTree };

    inline const char* ToString(NodeType t) {
        switch (t) {
        case NodeType::Root:             return "Root";
        case NodeType::WeightedSelector: return "WeightedSelector";
        case NodeType::Sequence:         return "Sequence";
        case NodeType::IfIntent:         return "IfIntent";
        case NodeType::SetIntent:        return "SetIntent";
        case NodeType::Action:           return "Action";
        case NodeType::SubTree:          return "SubTree";
        }
        return "?";
    }

    inline bool NodeTypeFromString(const std::string& s, NodeType& out) {
        static const NodeType all[] = { NodeType::Root, NodeType::WeightedSelector, NodeType::Sequence,
                                        NodeType::IfIntent, NodeType::SetIntent, NodeType::Action, NodeType::SubTree };
        for (NodeType t : all) {
            if (s == ToString(t)) { out = t; return true; }
        }
        return false;
    }

    inline bool HasInput(NodeType t) { return t != NodeType::Root; }
    inline bool HasOutput(NodeType t) {
        return t == NodeType::Root || t == NodeType::WeightedSelector || t == NodeType::Sequence || t == NodeType::IfIntent;
    }

    // 子の選び方に「重み」を使うノードか(リンクに重みを表示・編集する対象)
    inline bool UsesWeights(NodeType t) { return t == NodeType::WeightedSelector || t == NodeType::IfIntent; }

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
    };

    struct BTLink {
        uint32_t id = 0;
        uint32_t from = 0;          // 親(出力ピン側)
        uint32_t to = 0;            // 子(入力ピン側)
        float weight = 1.0f;        // WeightedSelector / IfIntent での選ばれやすさ
        std::string intent;         // IfIntent の分岐条件(空 = 「それ以外」)
    };

    class BTAsset {
    public:
        std::string name;
        std::vector<BTNode> nodes;
        std::vector<BTLink> links;

        // Root だけがある空のツリーにする
        void InitEmpty();

        uint32_t AddNode(NodeType type, const std::string& nodeName, float x, float y);

        BTNode* FindNode(uint32_t id) { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
        const BTNode* FindNode(uint32_t id) const { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
        BTLink* FindLink(uint32_t id) { for (auto& l : links) if (l.id == id) return &l; return nullptr; }
        const BTLink* FindLink(uint32_t id) const { for (auto& l : links) if (l.id == id) return &l; return nullptr; }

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

        // ---------------- JSON ----------------
        bool SaveToFile(const std::string& path) const;

        bool LoadFromFile(const std::string& path);

    private:
        uint32_t nextId_ = 1;
    };

} // namespace EGGEngine::AI