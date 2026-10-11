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
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
            [id](const BTNode& x) { return x.id == id; }), nodes.end());
    }

    void BTAsset::RemoveLink(uint32_t id) {
        links.erase(std::remove_if(links.begin(), links.end(),
            [id](const BTLink& l) { return l.id == id; }), links.end());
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
        return true;
    }

    bool BTAsset::SaveToFile(const std::string& path) const {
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

    bool BTAsset::LoadFromFile(const std::string& path) {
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

} // namespace EGGEngine::AI
