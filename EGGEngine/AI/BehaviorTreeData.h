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
        bool Add(std::string name) {
            const size_t b = name.find_first_not_of(" \t");
            const size_t e = name.find_last_not_of(" \t");
            if (b == std::string::npos) return false;
            name = name.substr(b, e - b + 1);
            if (Contains(name)) return false;
            intents_.push_back(name);
            Save();
            return true;
        }

        void Remove(const std::string& name) {
            intents_.erase(std::remove(intents_.begin(), intents_.end(), name), intents_.end());
            Save();
        }

        void Load() {
            intents_.clear();
            std::ifstream f(kPath);
            if (!f.is_open()) return;
            nlohmann::json root = nlohmann::json::parse(f, nullptr, false);
            if (root.is_discarded() || !root.contains("intents") || !root["intents"].is_array()) return;
            for (const auto& j : root["intents"]) {
                if (j.is_string() && !Contains(j.get<std::string>())) intents_.push_back(j.get<std::string>());
            }
        }

        void Save() const {
            nlohmann::json root;
            root["intents"] = intents_;
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(kPath).parent_path(), ec);
            std::ofstream f(kPath);
            if (f.is_open()) f << root.dump(4);
        }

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
        void InitEmpty() {
            nodes.clear();
            links.clear();
            nextId_ = 1;
            AddNode(NodeType::Root, "Root", 0.0f, 0.0f);
        }

        uint32_t AddNode(NodeType type, const std::string& nodeName, float x, float y) {
            BTNode n;
            n.id = nextId_++;
            n.type = type;
            n.name = nodeName;
            n.x = x;
            n.y = y;
            nodes.push_back(std::move(n));
            return nodes.back().id;
        }

        BTNode* FindNode(uint32_t id) { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
        const BTNode* FindNode(uint32_t id) const { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
        BTLink* FindLink(uint32_t id) { for (auto& l : links) if (l.id == id) return &l; return nullptr; }
        const BTLink* FindLink(uint32_t id) const { for (auto& l : links) if (l.id == id) return &l; return nullptr; }

        uint32_t RootId() const {
            for (const auto& n : nodes) if (n.type == NodeType::Root) return n.id;
            return 0;
        }

        // Root 以外を削除(つながっているリンクも消える。子は切り離されて残る)
        void RemoveNode(uint32_t id) {
            const BTNode* n = FindNode(id);
            if (!n || n->type == NodeType::Root) return;
            links.erase(std::remove_if(links.begin(), links.end(),
                [id](const BTLink& l) { return l.from == id || l.to == id; }), links.end());
            nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                [id](const BTNode& x) { return x.id == id; }), nodes.end());
        }

        void RemoveLink(uint32_t id) {
            links.erase(std::remove_if(links.begin(), links.end(),
                [id](const BTLink& l) { return l.id == id; }), links.end());
        }

        // nodeId の子リンク。子ノードの y(上→下)の順。Sequence の実行順はこの順
        std::vector<const BTLink*> ChildLinks(uint32_t nodeId) const {
            std::vector<const BTLink*> out;
            for (const auto& l : links) if (l.from == nodeId) out.push_back(&l);
            std::stable_sort(out.begin(), out.end(), [this](const BTLink* a, const BTLink* b) {
                const BTNode* na = FindNode(a->to);
                const BTNode* nb = FindNode(b->to);
                const float ya = na ? na->y : 0.0f;
                const float yb = nb ? nb->y : 0.0f;
                if (ya != yb) return ya < yb;
                return a->id < b->id;
                });
            return out;
        }

        const BTLink* ParentLink(uint32_t nodeId) const {
            for (const auto& l : links) if (l.to == nodeId) return &l;
            return nullptr;
        }

        // node が ancestor 自身、またはその子孫なら true
        bool IsDescendant(uint32_t node, uint32_t ancestor) const {
            uint32_t cur = node;
            for (int guard = 0; guard < 1024; ++guard) {
                if (cur == ancestor) return true;
                const BTLink* p = ParentLink(cur);
                if (!p) return false;
                cur = p->from;
            }
            return false;
        }

        // from の出力 → to の入力 をつなぐ。ルールに反する場合は何もせず false
        //   ・出力ピンを持たないノード(Action など) / 入力ピンを持たないノード(Root) は不可
        //   ・循環になる接続は不可
        //   ・子は親を1つしか持てない(既存の親リンクは付け替える)
        //   ・Root の子は1つだけ(既存の子は外れる)
        bool Connect(uint32_t from, uint32_t to) {
            const BTNode* f = FindNode(from);
            const BTNode* t = FindNode(to);
            if (!f || !t || from == to) return false;
            if (!HasOutput(f->type) || !HasInput(t->type)) return false;
            if (IsDescendant(from, to)) return false;
            for (const auto& l : links) if (l.from == from && l.to == to) return false;

            links.erase(std::remove_if(links.begin(), links.end(),
                [to](const BTLink& l) { return l.to == to; }), links.end());
            if (f->type == NodeType::Root) {
                links.erase(std::remove_if(links.begin(), links.end(),
                    [from](const BTLink& l) { return l.from == from; }), links.end());
            }

            BTLink l;
            l.id = nextId_++;
            l.from = from;
            l.to = to;
            links.push_back(std::move(l));
            return true;
        }

        // ---------------- JSON ----------------
        bool SaveToFile(const std::string& path) const {
            using json = nlohmann::json;
            json root;
            root["version"] = 1;
            root["name"] = name;
            root["nodes"] = json::array();
            for (const auto& n : nodes) {
                json j;
                j["id"] = n.id;
                j["type"] = ToString(n.type);
                j["name"] = n.name;
                j["x"] = n.x;
                j["y"] = n.y;
                if (!n.intent.empty())  j["intent"] = n.intent;
                if (!n.subTree.empty()) j["subTree"] = n.subTree;
                root["nodes"].push_back(std::move(j));
            }
            root["links"] = json::array();
            for (const auto& l : links) {
                json j;
                j["id"] = l.id;
                j["from"] = l.from;
                j["to"] = l.to;
                j["weight"] = l.weight;
                j["intent"] = l.intent;
                root["links"].push_back(std::move(j));
            }

            std::filesystem::path p(path);
            std::error_code ec;
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
            std::ofstream f(p);
            if (!f.is_open()) return false;
            f << root.dump(4);
            return true;
        }

        bool LoadFromFile(const std::string& path) {
            std::ifstream f(path);
            if (!f.is_open()) return false;
            nlohmann::json root = nlohmann::json::parse(f, nullptr, false);
            if (root.is_discarded() || !root.contains("nodes") || !root["nodes"].is_array()) return false;

            nodes.clear();
            links.clear();
            nextId_ = 1;
            name = root.value("name", std::string());

            for (const auto& j : root["nodes"]) {
                BTNode n;
                NodeType t;
                if (!NodeTypeFromString(j.value("type", std::string()), t)) continue;
                n.id = j.value("id", 0u);
                if (n.id == 0 || FindNode(n.id)) continue;
                n.type = t;
                n.name = j.value("name", std::string());
                n.x = j.value("x", 0.0f);
                n.y = j.value("y", 0.0f);
                n.intent = j.value("intent", std::string());
                n.subTree = j.value("subTree", std::string());
                nextId_ = (std::max)(nextId_, n.id + 1);
                nodes.push_back(std::move(n));
            }

            if (root.contains("links") && root["links"].is_array()) {
                for (const auto& j : root["links"]) {
                    BTLink l;
                    l.id = j.value("id", 0u);
                    l.from = j.value("from", 0u);
                    l.to = j.value("to", 0u);
                    if (l.id == 0 || FindLink(l.id) || !FindNode(l.from) || !FindNode(l.to)) continue;
                    l.weight = j.value("weight", 1.0f);
                    l.intent = j.value("intent", std::string());
                    nextId_ = (std::max)(nextId_, l.id + 1);
                    links.push_back(std::move(l));
                }
            }

            if (RootId() == 0) AddNode(NodeType::Root, "Root", 0.0f, 0.0f);   // Root が無いファイルでも編集できるように
            return true;
        }

    private:
        uint32_t nextId_ = 1;
    };

} // namespace EGGEngine::AI