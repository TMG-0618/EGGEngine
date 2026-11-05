#include "EGGEngine/AI/BehaviorTreeData.h"

namespace EGGEngine::AI {

    bool IntentRegistry::Add(std::string name) {
        const size_t b = name.find_first_not_of(" \t");
        const size_t e = name.find_last_not_of(" \t");
        if (b == std::string::npos) return false;
        name = name.substr(b, e - b + 1);
        if (Contains(name)) return false;
        intents_.push_back(name);
        Save();
        return true;
    }

    void IntentRegistry::Remove(const std::string& name) {
        intents_.erase(std::remove(intents_.begin(), intents_.end(), name), intents_.end());
        Save();
    }

    void IntentRegistry::Load() {
        intents_.clear();
        std::ifstream f(kPath);
        if (!f.is_open()) return;
        nlohmann::json root = nlohmann::json::parse(f, nullptr, false);
        if (root.is_discarded() || !root.contains("intents") || !root["intents"].is_array()) return;
        for (const auto& j : root["intents"]) {
            if (j.is_string() && !Contains(j.get<std::string>())) intents_.push_back(j.get<std::string>());
        }
    }

    void IntentRegistry::Save() const {
        nlohmann::json root;
        root["intents"] = intents_;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(kPath).parent_path(), ec);
        std::ofstream f(kPath);
        if (f.is_open()) f << root.dump(4);
    }

    // ---------------- 難易度 ----------------
    bool DifficultyRegistry::Add(std::string name) {
        const size_t b = name.find_first_not_of(" \t");
        const size_t e = name.find_last_not_of(" \t");
        if (b == std::string::npos) return false;
        name = name.substr(b, e - b + 1);
        if (Contains(name)) return false;
        difficulties_.push_back(name);
        Save();
        return true;
    }

    void DifficultyRegistry::Remove(const std::string& name) {
        difficulties_.erase(std::remove(difficulties_.begin(), difficulties_.end(), name), difficulties_.end());
        Save();
    }

    void DifficultyRegistry::Move(const std::string& name, int direction) {
        auto it = std::find(difficulties_.begin(), difficulties_.end(), name);
        if (it == difficulties_.end()) return;
        const auto index = it - difficulties_.begin();
        const auto target = index + (direction < 0 ? -1 : 1);
        if (target < 0 || target >= static_cast<std::ptrdiff_t>(difficulties_.size())) return;
        std::swap(difficulties_[static_cast<size_t>(index)], difficulties_[static_cast<size_t>(target)]);
        Save();
    }

    void DifficultyRegistry::Load() {
        difficulties_.clear();
        std::ifstream f(kPath);
        if (!f.is_open()) return;
        nlohmann::json root = nlohmann::json::parse(f, nullptr, false);
        if (root.is_discarded() || !root.contains("difficulties") || !root["difficulties"].is_array()) return;
        for (const auto& j : root["difficulties"]) {
            if (j.is_string() && !Contains(j.get<std::string>())) difficulties_.push_back(j.get<std::string>());
        }
    }

    void DifficultyRegistry::Save() const {
        nlohmann::json root;
        root["difficulties"] = difficulties_;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(kPath).parent_path(), ec);
        std::ofstream f(kPath);
        if (f.is_open()) f << root.dump(4);
    }

    void BTAsset::InitEmpty() {
        nodes.clear();
        links.clear();
        nextId_ = 1;
        AddNode(NodeType::Root, "Root", 0.0f, 0.0f);
    }

    uint32_t BTAsset::AddNode(NodeType type, const std::string& nodeName, float x, float y) {
        BTNode n;
        n.id = nextId_++;
        n.type = type;
        n.name = nodeName;
        n.x = x;
        n.y = y;
        if (const auto* ops = OpsOf(type)) n.op = ops->front().name;   // 最初の演算 (Add / < / And / Range / Self)
        if (type == NodeType::Constant) n.value = BTValue::Number(0.0f);
        if (type == NodeType::GetField || type == NodeType::SetField) { n.component = kTransformComponent; n.field = "position"; }
        nodes.push_back(std::move(n));
        return nodes.back().id;
    }

    uint32_t BTAsset::RootId() const {
        for (const auto& n : nodes) if (n.type == NodeType::Root) return n.id;
        return 0;
    }

    void BTAsset::RemoveNode(uint32_t id) {
        const BTNode* n = FindNode(id);
        if (!n || n->type == NodeType::Root) return;
        links.erase(std::remove_if(links.begin(), links.end(),
            [id](const BTLink& l) { return l.from == id || l.to == id; }), links.end());
        dataLinks.erase(std::remove_if(dataLinks.begin(), dataLinks.end(),
            [id](const BTDataLink& l) { return l.from == id || l.to == id; }), dataLinks.end());
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
            [id](const BTNode& x) { return x.id == id; }), nodes.end());
        PruneDataLinks();
    }

    void BTAsset::RemoveLink(uint32_t id) {
        links.erase(std::remove_if(links.begin(), links.end(),
            [id](const BTLink& l) { return l.id == id; }), links.end());
        PruneDataLinks();
    }

    std::vector<PortDef> BTAsset::InputPorts(const BTNode& n) const {
        std::vector<PortDef> ports;
        switch (n.type) {
        case NodeType::Condition:   ports.push_back({ "condition", "condition" }); break;
        case NodeType::IfValue:     ports.push_back({ "value", "value" }); break;
        case NodeType::SetVariable: ports.push_back({ "value", "value" }); break;
        case NodeType::SetField:    ports.push_back({ "object", "object" }); ports.push_back({ "value", "value" }); break;
        case NodeType::Action:      ports.push_back({ "param", "param" }); break;
        case NodeType::GetField:    ports.push_back({ "object", "object" }); break;
        case NodeType::GetGameObject:
        case NodeType::Math:
        case NodeType::Compare:
        case NodeType::Logic:
        case NodeType::Random:
            if (const OpInfo* op = FindOp(n.type, n.op)) {
                for (const char* in : op->inputs) ports.push_back({ in, in });
            }
            break;
        default: break;
        }
        // 重みを使うノード : 子ごとの重み
        if (UsesWeights(n.type)) {
            for (const BTLink* l : ChildLinks(n.id)) {
                const BTNode* child = FindNode(l->to);
                ports.push_back({ "w:" + std::to_string(l->id), "weight: " + (child ? child->name : std::string("?")) });
            }
        }
        return ports;
    }

    bool BTAsset::FeedsInto(uint32_t node, uint32_t target) const {
        // target から入力をさかのぼって node に着くか
        std::vector<uint32_t> stack{ target };
        std::vector<uint32_t> seen;
        while (!stack.empty()) {
            const uint32_t cur = stack.back();
            stack.pop_back();
            if (cur == node) return true;
            if (std::find(seen.begin(), seen.end(), cur) != seen.end()) continue;
            seen.push_back(cur);
            for (const auto& l : dataLinks) if (l.to == cur) stack.push_back(l.from);
        }
        return false;
    }

    bool BTAsset::ConnectData(uint32_t from, uint32_t to, const std::string& port) {
        const BTNode* f = FindNode(from);
        const BTNode* t = FindNode(to);
        if (!f || !t || from == to || !IsValueNode(f->type)) return false;
        bool portExists = false;
        for (const auto& p : InputPorts(*t)) if (p.key == port) { portExists = true; break; }
        if (!portExists) return false;
        if (FeedsInto(to, from)) return false;      // to の出力が from に使われている → 輪になる

        dataLinks.erase(std::remove_if(dataLinks.begin(), dataLinks.end(),
            [&](const BTDataLink& l) { return l.to == to && l.port == port; }), dataLinks.end());
        BTDataLink l;
        l.id = nextId_++;
        l.from = from;
        l.to = to;
        l.port = port;
        dataLinks.push_back(std::move(l));
        return true;
    }

    void BTAsset::RemoveDataLink(uint32_t id) {
        dataLinks.erase(std::remove_if(dataLinks.begin(), dataLinks.end(),
            [id](const BTDataLink& l) { return l.id == id; }), dataLinks.end());
    }

    void BTAsset::PruneDataLinks() {
        dataLinks.erase(std::remove_if(dataLinks.begin(), dataLinks.end(), [this](const BTDataLink& l) {
            const BTNode* f = FindNode(l.from);
            const BTNode* t = FindNode(l.to);
            if (!f || !t || !IsValueNode(f->type)) return true;
            for (const auto& p : InputPorts(*t)) if (p.key == l.port) return false;
            return true;
            }), dataLinks.end());
    }

    std::vector<const BTLink*> BTAsset::ChildLinks(uint32_t nodeId) const {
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

    const BTLink* BTAsset::ParentLink(uint32_t nodeId) const {
        for (const auto& l : links) if (l.to == nodeId) return &l;
        return nullptr;
    }

    bool BTAsset::IsDescendant(uint32_t node, uint32_t ancestor) const {
        uint32_t cur = node;
        for (int guard = 0; guard < 1024; ++guard) {
            if (cur == ancestor) return true;
            const BTLink* p = ParentLink(cur);
            if (!p) return false;
            cur = p->from;
        }
        return false;
    }

    bool BTAsset::Connect(uint32_t from, uint32_t to) {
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
        PruneDataLinks();   // 付け替えで外れた子の重みのピン
        return true;
    }

    nlohmann::json BTAsset::ToJson() const {
        using json = nlohmann::json;
        json root;
        root["version"] = 2;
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
            if (!n.op.empty())        j["op"] = n.op;
            if (!n.key.empty())       j["key"] = n.key;
            if (!n.component.empty()) j["component"] = n.component;
            if (n.index != 0)         j["index"] = n.index;
            if (!n.field.empty())     j["field"] = n.field;
            if (!n.value.IsNone())    j["value"] = n.value.ToJson();
            if (!n.test.IsNone())     j["test"] = n.test.ToJson();
            if (!n.literals.empty()) {
                json lit = json::object();
                for (const auto& [k, v] : n.literals) if (!v.IsNone()) lit[k] = v.ToJson();
                if (!lit.empty()) j["literals"] = std::move(lit);
            }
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
            if (!l.difficulty.empty()) j["difficulty"] = l.difficulty;
            if (!l.cmp.empty()) {
                j["cmp"] = l.cmp;
                j["cmpA"] = l.cmpA;
                if (!l.cmpB.empty()) j["cmpB"] = l.cmpB;
            }
            root["links"].push_back(std::move(j));
        }
        root["dataLinks"] = json::array();
        for (const auto& l : dataLinks) {
            root["dataLinks"].push_back({ { "id", l.id }, { "from", l.from }, { "to", l.to }, { "port", l.port } });
        }
        return root;
    }

    bool BTAsset::SaveToFile(const std::string& path) const {
        const nlohmann::json root = ToJson();
        std::filesystem::path p(path);
        std::error_code ec;
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p);
        if (!f.is_open()) return false;
        f << root.dump(4);
        return true;
    }

    bool BTAsset::LoadFromFile(const std::string& path) {
        std::ifstream f(path);
        if (!f.is_open()) return false;
        nlohmann::json root = nlohmann::json::parse(f, nullptr, false);
        if (root.is_discarded() || !root.contains("nodes") || !root["nodes"].is_array()) return false;

        nodes.clear();
        links.clear();
        dataLinks.clear();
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
            n.op = j.value("op", std::string());
            n.key = j.value("key", std::string());
            n.component = j.value("component", std::string());
            n.index = j.value("index", 0);
            n.field = j.value("field", std::string());
            if (j.contains("value")) n.value = BTValue::FromJson(j["value"]);
            if (j.contains("test")) n.test = BTValue::FromJson(j["test"]);
            if (j.contains("literals") && j["literals"].is_object()) {
                for (auto it = j["literals"].begin(); it != j["literals"].end(); ++it) n.literals[it.key()] = BTValue::FromJson(it.value());
            }
            if (n.op.empty()) { if (const auto* ops = OpsOf(t)) n.op = ops->front().name; }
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
                l.difficulty = j.value("difficulty", std::string());
                l.cmp = j.value("cmp", std::string());
                l.cmpA = j.value("cmpA", std::string());
                l.cmpB = j.value("cmpB", std::string());
                nextId_ = (std::max)(nextId_, l.id + 1);
                links.push_back(std::move(l));
            }
        }

        if (root.contains("dataLinks") && root["dataLinks"].is_array()) {
            for (const auto& j : root["dataLinks"]) {
                BTDataLink l;
                l.id = j.value("id", 0u);
                l.from = j.value("from", 0u);
                l.to = j.value("to", 0u);
                l.port = j.value("port", std::string());
                if (l.id == 0 || FindLink(l.id) || FindDataLink(l.id) || !FindNode(l.from) || !FindNode(l.to)) continue;
                nextId_ = (std::max)(nextId_, l.id + 1);
                dataLinks.push_back(std::move(l));
            }
            PruneDataLinks();
        }

        if (RootId() == 0) AddNode(NodeType::Root, "Root", 0.0f, 0.0f);   // Root が無いファイルでも編集できるように
        return true;
    }

} // namespace EGGEngine::AI
