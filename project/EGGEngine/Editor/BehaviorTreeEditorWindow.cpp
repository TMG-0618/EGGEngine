#ifdef EGG_EDITOR

#include "BehaviorTreeEditorWindow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace EGGEngine {

    namespace {

        constexpr float kNodeW = 190.0f;     // ノードの大きさ(キャンバス座標)
        constexpr float kNodeH = 58.0f;
        constexpr float kHeaderH = 22.0f;
        constexpr float kPinR = 6.0f;

        ImU32 NodeColor(AI::NodeType t) {
            switch (t) {
            case AI::NodeType::Root:             return IM_COL32(140, 60, 60, 255);
            case AI::NodeType::WeightedSelector: return IM_COL32(50, 100, 170, 255);
            case AI::NodeType::Sequence:         return IM_COL32(55, 125, 80, 255);
            case AI::NodeType::IfIntent:         return IM_COL32(160, 110, 40, 255);
            case AI::NodeType::SetIntent:        return IM_COL32(120, 65, 150, 255);
            case AI::NodeType::Action:           return IM_COL32(80, 80, 92, 255);
            case AI::NodeType::SubTree:          return IM_COL32(45, 125, 125, 255);
            }
            return IM_COL32(80, 80, 80, 255);
        }

        ImVec2 Bezier(const ImVec2& a, const ImVec2& b, const ImVec2& c, const ImVec2& d, float t) {
            const float u = 1.0f - t;
            return ImVec2(u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
                u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y);
        }

        float DistToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float len2 = dx * dx + dy * dy;
            float t = len2 > 0.0f ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0f;
            t = (std::max)(0.0f, (std::min)(1.0f, t));
            const float cx = a.x + dx * t - p.x, cy = a.y + dy * t - p.y;
            return std::sqrt(cx * cx + cy * cy);
        }

        std::string SanitizeName(const char* raw) {
            std::string s;
            for (const char* c = raw; *c; ++c) {
                const unsigned char ch = static_cast<unsigned char>(*c);
                if (std::isalnum(ch) || ch == '_' || ch == '-') s.push_back(*c);
            }
            return s;
        }

        const AI::NodeType kAddableTypes[] = {
            AI::NodeType::WeightedSelector, AI::NodeType::Sequence, AI::NodeType::IfIntent,
            AI::NodeType::SetIntent, AI::NodeType::Action, AI::NodeType::SubTree,
        };

    } // namespace

    // ============================================================
    // 初期化 / アセット
    // ============================================================
    BehaviorTreeEditorWindow::BehaviorTreeEditorWindow() {
        asset_.InitEmpty();
    }

    void BehaviorTreeEditorWindow::RefreshAssetList() {
        assetFiles_ = AI::ListAssetNames();
    }

    bool BehaviorTreeEditorWindow::LoadAsset(const std::string& name) {
        AI::BTAsset loaded;
        if (!loaded.LoadFromFile(AI::AssetPath(name))) return false;
        asset_ = std::move(loaded);
        assetName_ = name;
        dirty_ = false;
        selectedNode_ = selectedLink_ = draggingNode_ = 0;
        linking_ = false;
        lastTrace_.clear();
        dryLines_.clear();
        pan_ = ImVec2(40.0f, 40.0f);
        zoom_ = 1.0f;
        return true;
    }

    void BehaviorTreeEditorWindow::NewAsset(const std::string& name) {
        if (name.empty()) return;
        asset_.InitEmpty();
        assetName_ = name;
        selectedNode_ = selectedLink_ = draggingNode_ = 0;
        linking_ = false;
        lastTrace_.clear();
        dryLines_.clear();
        pan_ = ImVec2(40.0f, 40.0f);
        zoom_ = 1.0f;
        SaveAsset();   // すぐ保存して一覧に出す
    }

    void BehaviorTreeEditorWindow::SaveAsset() {
        if (assetName_.empty()) return;
        asset_.name = assetName_;
        if (asset_.SaveToFile(AI::AssetPath(assetName_))) dirty_ = false;
        RefreshAssetList();
    }

    void BehaviorTreeEditorWindow::RequestAction(std::function<void()> action) {
        if (!dirty_) { action(); return; }
        pendingAction_ = std::move(action);
        openUnsavedPopup_ = true;
    }

    void BehaviorTreeEditorWindow::RunPending() {
        auto action = std::move(pendingAction_);
        pendingAction_ = nullptr;
        if (action) action();
    }

    // ============================================================
    // Draw
    // ============================================================
    void BehaviorTreeEditorWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }

        if (firstDraw_) {
            firstDraw_ = false;
            RefreshAssetList();
            if (!assetFiles_.empty()) LoadAsset(assetFiles_.front());
            else { assetName_ = "NewTree"; dirty_ = true; }
        }

        ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && io.KeyCtrl
            && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
            SaveAsset();
        }

        ImGui::BeginChild("##btSide", ImVec2(300.0f, 0.0f), true);
        DrawSidePanel();
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("##btCanvas", ImVec2(0.0f, 0.0f), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        DrawCanvas();
        ImGui::EndChild();

        DrawUnsavedPopup();
        ImGui::End();
    }

    // ============================================================
    // サイドパネル
    // ============================================================
    void BehaviorTreeEditorWindow::DrawSidePanel() {
        DrawAssetSection();
        ImGui::Spacing();
        DrawIntentSection();
        ImGui::Spacing();
        DrawInspectorSection();
        ImGui::Spacing();
        DrawDryRunSection();
    }

    void BehaviorTreeEditorWindow::DrawAssetSection() {
        if (!ImGui::CollapsingHeader("Tree", ImGuiTreeNodeFlags_DefaultOpen)) return;

        ImGui::Text("%s%s", assetName_.empty() ? "(no name)" : assetName_.c_str(), dirty_ ? " *" : "");

        if (ImGui::BeginCombo("Open", "Select...")) {
            for (const auto& name : assetFiles_) {
                if (ImGui::Selectable(name.c_str(), name == assetName_)) {
                    RequestAction([this, name]() { LoadAsset(name); });
                }
            }
            ImGui::EndCombo();
        }

        ImGui::SetNextItemWidth(150.0f);
        ImGui::InputText("##newName", newNameBuf_, sizeof(newNameBuf_));
        ImGui::SameLine();
        if (ImGui::Button("New")) {
            const std::string name = SanitizeName(newNameBuf_);
            if (!name.empty()) RequestAction([this, name]() { NewAsset(name); });
        }

        if (ImGui::Button("Save (Ctrl+S)")) SaveAsset();
        ImGui::SameLine();
        if (ImGui::Button("Refresh")) RefreshAssetList();
        ImGui::SameLine();
        if (ImGui::Button("Reset View")) { pan_ = ImVec2(40.0f, 40.0f); zoom_ = 1.0f; }
    }

    // 狙い(Intent): 入力欄から追加。全ツリー共通
    void BehaviorTreeEditorWindow::DrawIntentSection() {
        if (!ImGui::CollapsingHeader("Intents (狙い)", ImGuiTreeNodeFlags_DefaultOpen)) return;

        auto& reg = AI::IntentRegistry::Get();

        ImGui::SetNextItemWidth(170.0f);
        const bool enter = ImGui::InputText("##newIntent", newIntentBuf_, sizeof(newIntentBuf_),
            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        const bool add = ImGui::Button("Add");
        if ((enter || add) && newIntentBuf_[0] != '\0') {
            if (reg.Add(newIntentBuf_)) newIntentBuf_[0] = '\0';
        }

        std::string removeName;
        for (const auto& intent : reg.Intents()) {
            ImGui::PushID(intent.c_str());
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::TextUnformatted(intent.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 8.0f);
            if (ImGui::SmallButton("x")) removeName = intent;
            ImGui::PopID();
        }
        if (!removeName.empty()) reg.Remove(removeName);   // 使用中のノードは名前のまま残る(赤字で警告表示)
    }

    void BehaviorTreeEditorWindow::DrawInspectorSection() {
        if (!ImGui::CollapsingHeader("Selected", ImGuiTreeNodeFlags_DefaultOpen)) return;

        auto& reg = AI::IntentRegistry::Get();

        // ---------- 選択ノード ----------
        if (AI::BTNode* n = asset_.FindNode(selectedNode_)) {
            ImGui::Text("Type: %s   (id %u)", AI::ToString(n->type), n->id);

            char buf[128];
            std::snprintf(buf, sizeof(buf), "%s", n->name.c_str());
            if (ImGui::InputText("Name", buf, sizeof(buf))) { n->name = buf; dirty_ = true; }

            // Action: ゲーム側が登録した名前から選べる(説明付き)
            if (n->type == AI::NodeType::Action) {
                const auto& catalog = AI::ActionCatalog::Get();
                if (!catalog.Entries().empty()) {
                    if (ImGui::BeginCombo("Action##actionCatalog", n->name.empty() ? "(選ぶ)" : n->name.c_str())) {
                        std::string group = "\x01";
                        for (const auto& e : catalog.Entries()) {
                            if (e.group != group) {
                                group = e.group;
                                if (!group.empty()) ImGui::SeparatorText(group.c_str());
                            }
                            if (ImGui::Selectable(e.name.c_str(), e.name == n->name)) { n->name = e.name; dirty_ = true; }
                            if (ImGui::IsItemHovered() && !e.description.empty()) ImGui::SetTooltip("%s", e.description.c_str());
                        }
                        ImGui::EndCombo();
                    }
                    if (const auto* entry = catalog.Find(n->name)) {
                        ImGui::TextWrapped("%s", entry->description.c_str());
                    } else if (!n->name.empty()) {
                        ImGui::TextDisabled("(登録されていない Action 名。ゲーム側で受け取る処理が無いと何も起きない)");
                    }
                }
            }

            if (n->type == AI::NodeType::SetIntent) {
                const char* cur = n->intent.empty() ? "(none)" : n->intent.c_str();
                if (ImGui::BeginCombo("Intent", cur)) {
                    for (const auto& in : reg.Intents()) {
                        if (ImGui::Selectable(in.c_str(), in == n->intent)) { n->intent = in; dirty_ = true; }
                    }
                    ImGui::EndCombo();
                }
            }
            if (n->type == AI::NodeType::SubTree) {
                const char* cur = n->subTree.empty() ? "(none)" : n->subTree.c_str();
                // ※ラベルは先頭の折りたたみヘッダ "Tree" と同じ ID になってしまうので、## で別 ID にする
                if (ImGui::BeginCombo("Tree##subTreeCombo", cur)) {
                    for (const auto& name : assetFiles_) {
                        if (name == assetName_) continue;   // 自分自身は呼ばせない
                        if (ImGui::Selectable(name.c_str(), name == n->subTree)) { n->subTree = name; dirty_ = true; }
                    }
                    ImGui::EndCombo();
                }
            }

            // 子の一覧。重みを使うノードでは、ここで重みと分岐条件を直接編集できる
            const auto kids = asset_.ChildLinks(n->id);
            if (!kids.empty()) {
                ImGui::Separator();
                ImGui::TextUnformatted(AI::UsesWeights(n->type) ? "Children (weight / %)" : "Children (order)");
                int order = 1;
                for (const AI::BTLink* cl : kids) {
                    AI::BTLink* l = asset_.FindLink(cl->id);
                    const AI::BTNode* child = asset_.FindNode(l->to);
                    ImGui::PushID(static_cast<int>(l->id));

                    ImGui::Text("%d. %s", order++, child ? child->name.c_str() : "?");
                    if (n->type == AI::NodeType::IfIntent) {
                        ImGui::SetNextItemWidth(120.0f);
                        const char* cur = l->intent.empty() ? "(else)" : l->intent.c_str();
                        if (ImGui::BeginCombo("##cond", cur)) {
                            if (ImGui::Selectable("(else)", l->intent.empty())) { l->intent.clear(); dirty_ = true; }
                            for (const auto& in : reg.Intents()) {
                                if (ImGui::Selectable(in.c_str(), in == l->intent)) { l->intent = in; dirty_ = true; }
                            }
                            ImGui::EndCombo();
                        }
                        ImGui::SameLine();
                    }
                    if (AI::UsesWeights(n->type)) {
                        ImGui::SetNextItemWidth(80.0f);
                        if (ImGui::DragFloat("##w", &l->weight, 0.1f, 0.0f, 10000.0f, "%.2f")) {
                            l->weight = (std::max)(0.0f, l->weight);
                            dirty_ = true;
                        }
                        ImGui::SameLine();
                        ImGui::Text("%.0f%%", LinkPercent(*l));
                    }
                    ImGui::PopID();
                }
            }

            if (n->type != AI::NodeType::Root && ImGui::Button("Delete Node")) DeleteSelection();
            return;
        }

        // ---------- 選択リンク ----------
        if (AI::BTLink* l = asset_.FindLink(selectedLink_)) {
            const AI::BTNode* from = asset_.FindNode(l->from);
            const AI::BTNode* to = asset_.FindNode(l->to);
            ImGui::Text("Link: %s -> %s", from ? from->name.c_str() : "?", to ? to->name.c_str() : "?");
            if (from && AI::UsesWeights(from->type)) {
                if (ImGui::DragFloat("Weight", &l->weight, 0.1f, 0.0f, 10000.0f, "%.2f")) {
                    l->weight = (std::max)(0.0f, l->weight);
                    dirty_ = true;
                }
                ImGui::Text("= %.0f%%", LinkPercent(*l));
            }
            if (ImGui::Button("Delete Link")) DeleteSelection();
            return;
        }

        ImGui::TextDisabled("ノード / リンクを選択すると設定が出ます");
    }

    // ---------- Dry Run: ゲームを動かさずに、重みどおりに選ばれるかを確かめる ----------
    AI::BehaviorTreeRunner::AssetLoader BehaviorTreeEditorWindow::MakeLoader() {
        subCache_.clear();
        return [this](const std::string& name) -> const AI::BTAsset* {
            if (name == assetName_) return &asset_;   // 編集中の内容(未保存でも)を使う
            auto it = subCache_.find(name);
            if (it != subCache_.end()) return it->second.get();
            auto loaded = std::make_unique<AI::BTAsset>();
            if (!loaded->LoadFromFile(AI::AssetPath(name))) { subCache_[name] = nullptr; return nullptr; }
            const AI::BTAsset* raw = loaded.get();
            subCache_[name] = std::move(loaded);
            return raw;
            };
    }

    void BehaviorTreeEditorWindow::RunTickOnce() {
        AI::Blackboard bb;
        bb.intent = dryIntent_;
        std::mt19937 rng(std::random_device{}());
        std::vector<std::string> actions;

        lastTrace_.clear();
        AI::BehaviorTreeRunner::Context ctx;
        ctx.blackboard = &bb;
        ctx.rng = &rng;
        ctx.trace = &lastTrace_;
        ctx.loadAsset = MakeLoader();
        ctx.onAction = [&actions](const std::string& a) { actions.push_back(a); return AI::Status::Success; };

        const AI::Status s = AI::BehaviorTreeRunner::Run(asset_, ctx);

        dryLines_.clear();
        dryLines_.push_back(std::string("Result: ") + (s == AI::Status::Success ? "Success" : "Failure"));
        for (const auto& a : actions) dryLines_.push_back("Action: " + a);
        dryLines_.push_back("Intent after: " + (bb.intent.empty() ? std::string("(none)") : bb.intent));
    }

    void BehaviorTreeEditorWindow::RunSimulation(int runs) {
        lastTrace_.clear();
        std::random_device rd;
        const auto r = AI::BehaviorTreeRunner::Simulate(asset_, dryIntent_, runs, MakeLoader(), rd());

        dryLines_.clear();
        char line[160];
        std::snprintf(line, sizeof(line), "%d runs  (success %d / failure %d)", r.runs, r.success, r.failure);
        dryLines_.push_back(line);
        for (const auto& [action, count] : r.actionCounts) {
            std::snprintf(line, sizeof(line), "%-14s %6d  %5.1f%%", action.c_str(), count,
                r.runs > 0 ? 100.0 * count / r.runs : 0.0);
            dryLines_.push_back(line);
        }
    }

    void BehaviorTreeEditorWindow::DrawDryRunSection() {
        if (!ImGui::CollapsingHeader("Dry Run", ImGuiTreeNodeFlags_DefaultOpen)) return;

        auto& reg = AI::IntentRegistry::Get();
        const char* cur = dryIntent_.empty() ? "(none)" : dryIntent_.c_str();
        if (ImGui::BeginCombo("Start Intent", cur)) {
            if (ImGui::Selectable("(none)", dryIntent_.empty())) dryIntent_.clear();
            for (const auto& in : reg.Intents()) {
                if (ImGui::Selectable(in.c_str(), in == dryIntent_)) dryIntent_ = in;
            }
            ImGui::EndCombo();
        }

        if (ImGui::Button("Tick Once")) RunTickOnce();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f);
        ImGui::DragInt("##runs", &dryRuns_, 10.0f, 1, 1000000);
        dryRuns_ = (std::max)(1, dryRuns_);
        ImGui::SameLine();
        if (ImGui::Button("Run x N")) RunSimulation(dryRuns_);

        if (!lastTrace_.empty() && ImGui::SmallButton("Clear Highlight")) lastTrace_.clear();
        for (const auto& line : dryLines_) ImGui::TextUnformatted(line.c_str());
    }

    void BehaviorTreeEditorWindow::DrawUnsavedPopup() {
        if (openUnsavedPopup_) {
            ImGui::OpenPopup("Unsaved Changes##bt");
            openUnsavedPopup_ = false;
        }
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal("Unsaved Changes##bt", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("現在のツリーに未保存の変更があります。");
            ImGui::Separator();
            if (ImGui::Button("保存して続行")) { SaveAsset(); RunPending(); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("破棄して続行")) { RunPending(); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("キャンセル")) { pendingAction_ = nullptr; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }

    // ============================================================
    // キャンバス座標
    // ============================================================
    ImVec2 BehaviorTreeEditorWindow::ToScreen(const ImVec2& p) const {
        return ImVec2(canvasMin_.x + (p.x + pan_.x) * zoom_, canvasMin_.y + (p.y + pan_.y) * zoom_);
    }

    ImVec2 BehaviorTreeEditorWindow::ToCanvas(const ImVec2& s) const {
        return ImVec2((s.x - canvasMin_.x) / zoom_ - pan_.x, (s.y - canvasMin_.y) / zoom_ - pan_.y);
    }

    void BehaviorTreeEditorWindow::NodeRect(const AI::BTNode& n, ImVec2& mn, ImVec2& mx) const {
        mn = ToScreen(ImVec2(n.x, n.y));
        mx = ImVec2(mn.x + kNodeW * zoom_, mn.y + kNodeH * zoom_);
    }

    ImVec2 BehaviorTreeEditorWindow::InPin(const AI::BTNode& n) const {
        ImVec2 mn, mx;
        NodeRect(n, mn, mx);
        return ImVec2(mn.x, (mn.y + mx.y) * 0.5f);
    }

    ImVec2 BehaviorTreeEditorWindow::OutPin(const AI::BTNode& n) const {
        ImVec2 mn, mx;
        NodeRect(n, mn, mx);
        return ImVec2(mx.x, (mn.y + mx.y) * 0.5f);
    }

    bool BehaviorTreeEditorWindow::LinkPoints(const AI::BTLink& l, ImVec2 p[4]) const {
        const AI::BTNode* a = asset_.FindNode(l.from);
        const AI::BTNode* b = asset_.FindNode(l.to);
        if (!a || !b) return false;
        p[0] = OutPin(*a);
        p[3] = InPin(*b);
        const float d = (std::max)(50.0f * zoom_, std::fabs(p[3].x - p[0].x) * 0.5f);
        p[1] = ImVec2(p[0].x + d, p[0].y);
        p[2] = ImVec2(p[3].x - d, p[3].y);
        return true;
    }

    // ============================================================
    // ヒットテスト
    // ============================================================
    uint32_t BehaviorTreeEditorWindow::HitOutputPin(const ImVec2& mouse) const {
        const float r = (kPinR + 5.0f) * zoom_;
        for (auto it = asset_.nodes.rbegin(); it != asset_.nodes.rend(); ++it) {
            if (!AI::HasOutput(it->type)) continue;
            const ImVec2 p = OutPin(*it);
            const float dx = mouse.x - p.x, dy = mouse.y - p.y;
            if (dx * dx + dy * dy <= r * r) return it->id;
        }
        return 0;
    }

    uint32_t BehaviorTreeEditorWindow::HitNode(const ImVec2& mouse) const {
        for (auto it = asset_.nodes.rbegin(); it != asset_.nodes.rend(); ++it) {
            ImVec2 mn, mx;
            NodeRect(*it, mn, mx);
            if (mouse.x >= mn.x && mouse.x <= mx.x && mouse.y >= mn.y && mouse.y <= mx.y) return it->id;
        }
        return 0;
    }

    uint32_t BehaviorTreeEditorWindow::HitLink(const ImVec2& mouse) const {
        uint32_t best = 0;
        float bestDist = 7.0f;   // この距離(px)以内で一番近いリンク
        for (const auto& l : asset_.links) {
            ImVec2 p[4];
            if (!LinkPoints(l, p)) continue;
            ImVec2 prev = p[0];
            for (int i = 1; i <= 24; ++i) {
                const ImVec2 cur = Bezier(p[0], p[1], p[2], p[3], i / 24.0f);
                const float d = DistToSegment(mouse, prev, cur);
                if (d < bestDist) { bestDist = d; best = l.id; }
                prev = cur;
            }
        }
        return best;
    }

    // ============================================================
    // 表示用の文字列
    // ============================================================
    // 同じ親・(IfIntent では同じ条件)の兄弟の中での、この分岐が選ばれる確率(%)
    float BehaviorTreeEditorWindow::LinkPercent(const AI::BTLink& l) const {
        const AI::BTNode* from = asset_.FindNode(l.from);
        if (!from) return 0.0f;
        double total = 0.0;
        int count = 0;
        for (const auto& o : asset_.links) {
            if (o.from != l.from) continue;
            if (from->type == AI::NodeType::IfIntent && o.intent != l.intent) continue;
            total += (std::max)(0.0f, o.weight);
            ++count;
        }
        if (count == 0) return 0.0f;
        if (total <= 0.0) return 100.0f / count;
        return static_cast<float>(100.0 * (std::max)(0.0f, l.weight) / total);
    }

    std::string BehaviorTreeEditorWindow::LinkLabel(const AI::BTLink& l) const {
        const AI::BTNode* from = asset_.FindNode(l.from);
        if (!from) return "";
        char buf[96];
        switch (from->type) {
        case AI::NodeType::WeightedSelector:
            std::snprintf(buf, sizeof(buf), "w %g (%.0f%%)", l.weight, LinkPercent(l));
            return buf;
        case AI::NodeType::IfIntent:
            std::snprintf(buf, sizeof(buf), "[%s] w %g (%.0f%%)", l.intent.empty() ? "else" : l.intent.c_str(),
                l.weight, LinkPercent(l));
            return buf;
        default: {
            const auto kids = asset_.ChildLinks(l.from);
            for (size_t i = 0; i < kids.size(); ++i) {
                if (kids[i]->id == l.id) { std::snprintf(buf, sizeof(buf), "#%zu", i + 1); return buf; }
            }
            return "";
        }
        }
    }

    std::string BehaviorTreeEditorWindow::NodeSummary(const AI::BTNode& n) const {
        switch (n.type) {
        case AI::NodeType::Root:             return "entry";
        case AI::NodeType::WeightedSelector: return "pick by weight";
        case AI::NodeType::Sequence:         return "in order (top to bottom)";
        case AI::NodeType::IfIntent:         return "branch by intent";
        case AI::NodeType::SetIntent: {
            if (n.intent.empty()) return "intent: (none)";
            const bool missing = !AI::IntentRegistry::Get().Contains(n.intent);
            return "intent: " + n.intent + (missing ? " (missing!)" : "");
        }
        case AI::NodeType::Action:  return "action";
        case AI::NodeType::SubTree: return n.subTree.empty() ? "tree: (none)" : "tree: " + n.subTree;
        }
        return "";
    }

    void BehaviorTreeEditorWindow::DeleteSelection() {
        if (selectedLink_ != 0) {
            asset_.RemoveLink(selectedLink_);
            dirty_ = true;
        } else if (selectedNode_ != 0) {
            const AI::BTNode* n = asset_.FindNode(selectedNode_);
            if (n && n->type != AI::NodeType::Root) {
                asset_.RemoveNode(selectedNode_);
                dirty_ = true;
            }
        }
        selectedNode_ = selectedLink_ = draggingNode_ = 0;
    }

    // ============================================================
    // 描画
    // ============================================================
    void BehaviorTreeEditorWindow::DrawLink(ImDrawList* dl, const AI::BTLink& l) {
        ImVec2 p[4];
        if (!LinkPoints(l, p)) return;

        const bool selected = (l.id == selectedLink_);
        const ImU32 col = selected ? IM_COL32(255, 200, 60, 255) : IM_COL32(170, 175, 200, 210);
        dl->AddBezierCubic(p[0], p[1], p[2], p[3], col, (selected ? 3.0f : 2.0f) * zoom_);

        // ラベル(重み・確率・分岐条件)を中点に
        const std::string label = LinkLabel(l);
        if (label.empty()) return;
        const ImVec2 mid = Bezier(p[0], p[1], p[2], p[3], 0.5f);
        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize() * zoom_ * 0.9f;
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label.c_str());
        const ImVec2 a(mid.x - ts.x * 0.5f - 4.0f, mid.y - ts.y * 0.5f - 2.0f);
        const ImVec2 b(mid.x + ts.x * 0.5f + 4.0f, mid.y + ts.y * 0.5f + 2.0f);
        dl->AddRectFilled(a, b, IM_COL32(20, 20, 26, 235), 4.0f * zoom_);
        dl->AddRect(a, b, selected ? IM_COL32(255, 200, 60, 255) : IM_COL32(100, 100, 120, 255), 4.0f * zoom_);
        dl->AddText(font, fs, ImVec2(a.x + 4.0f, a.y + 2.0f), IM_COL32(235, 235, 245, 255), label.c_str());
    }

    void BehaviorTreeEditorWindow::DrawNode(ImDrawList* dl, const AI::BTNode& n) {
        ImVec2 mn, mx;
        NodeRect(n, mn, mx);
        const float rounding = 6.0f * zoom_;
        const bool selected = (n.id == selectedNode_);
        const bool traced = std::find(lastTrace_.begin(), lastTrace_.end(), n.id) != lastTrace_.end();

        dl->AddRectFilled(mn, mx, IM_COL32(38, 38, 46, 255), rounding);
        dl->AddRectFilled(mn, ImVec2(mx.x, mn.y + kHeaderH * zoom_), NodeColor(n.type), rounding, ImDrawFlags_RoundCornersTop);
        ImU32 border = IM_COL32(95, 95, 110, 255);
        if (traced) border = IM_COL32(80, 220, 120, 255);
        if (selected) border = IM_COL32(255, 200, 60, 255);
        dl->AddRect(mn, mx, border, rounding, 0, (selected || traced) ? 2.5f : 1.0f);

        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize() * zoom_;
        dl->PushClipRect(mn, mx, true);
        dl->AddText(font, fs, ImVec2(mn.x + 10.0f * zoom_, mn.y + 3.0f * zoom_), IM_COL32(255, 255, 255, 255), AI::ToString(n.type));
        dl->AddText(font, fs, ImVec2(mn.x + 10.0f * zoom_, mn.y + (kHeaderH + 3.0f) * zoom_), IM_COL32(235, 235, 240, 255), n.name.c_str());
        const std::string summary = NodeSummary(n);
        const bool warn = summary.find("missing") != std::string::npos;
        dl->AddText(font, fs * 0.85f, ImVec2(mn.x + 10.0f * zoom_, mn.y + (kHeaderH + 20.0f) * zoom_),
            warn ? IM_COL32(255, 110, 110, 255) : IM_COL32(150, 150, 165, 255), summary.c_str());
        dl->PopClipRect();

        // ピン: 入力(白) / 出力(青)
        if (AI::HasInput(n.type))  dl->AddCircleFilled(InPin(n), kPinR * zoom_, IM_COL32(215, 215, 225, 255));
        if (AI::HasOutput(n.type)) dl->AddCircleFilled(OutPin(n), kPinR * zoom_, IM_COL32(110, 190, 255, 255));
    }

    void BehaviorTreeEditorWindow::DrawCanvas() {
        canvasMin_ = ImGui::GetCursorScreenPos();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        if (avail.x < 32.0f || avail.y < 32.0f) return;
        canvasMax_ = ImVec2(canvasMin_.x + avail.x, canvasMin_.y + avail.y);

        ImGui::InvisibleButton("##btCanvasArea", avail,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        const bool hovered = ImGui::IsItemHovered();
        const bool engaged = hovered || ImGui::IsItemActive();
        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;

        // ---------------- ズーム(マウス位置を基準に) ----------------
        if (hovered && io.MouseWheel != 0.0f) {
            const ImVec2 before = ToCanvas(mouse);
            zoom_ = (std::max)(0.4f, (std::min)(2.0f, zoom_ * (io.MouseWheel > 0.0f ? 1.1f : 1.0f / 1.1f)));
            pan_.x = (mouse.x - canvasMin_.x) / zoom_ - before.x;
            pan_.y = (mouse.y - canvasMin_.y) / zoom_ - before.y;
        }

        // ---------------- パン(中ボタン / Alt + 左) ----------------
        const bool panGesture = ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)
            || (io.KeyAlt && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f));
        if (engaged && panGesture) {
            pan_.x += io.MouseDelta.x / zoom_;
            pan_.y += io.MouseDelta.y / zoom_;
        }

        // ---------------- 左クリック: ピン → 接続開始 / ノード → 選択とドラッグ / リンク → 選択 ----------------
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt) {
            if (const uint32_t pin = HitOutputPin(mouse)) {
                linking_ = true;
                linkFrom_ = pin;
                selectedNode_ = pin;
                selectedLink_ = 0;
            } else if (const uint32_t node = HitNode(mouse)) {
                selectedNode_ = node;
                selectedLink_ = 0;
                draggingNode_ = node;
                const AI::BTNode* n = asset_.FindNode(node);
                const ImVec2 c = ToCanvas(mouse);
                dragOffset_ = ImVec2(c.x - n->x, c.y - n->y);
            } else if (const uint32_t link = HitLink(mouse)) {
                selectedLink_ = link;
                selectedNode_ = 0;
            } else {
                selectedNode_ = selectedLink_ = 0;
            }
        }

        // ---------------- ノードのドラッグ移動 ----------------
        if (draggingNode_ != 0) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                if (AI::BTNode* n = asset_.FindNode(draggingNode_)) {
                    const ImVec2 c = ToCanvas(mouse);
                    float nx = c.x - dragOffset_.x;
                    float ny = c.y - dragOffset_.y;
                    if (io.KeyCtrl) {                                   // Ctrl: 20 単位のグリッドにスナップ
                        nx = std::round(nx / 20.0f) * 20.0f;
                        ny = std::round(ny / 20.0f) * 20.0f;
                    }
                    if (nx != n->x || ny != n->y) { n->x = nx; n->y = ny; dirty_ = true; }
                }
            } else {
                draggingNode_ = 0;
            }
        }

        // ---------------- 接続の確定(出力ピンから、離した位置のノードへ) ----------------
        if (linking_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const uint32_t target = HitNode(mouse);
            if (target != 0 && asset_.Connect(linkFrom_, target)) {
                dirty_ = true;
                if (const AI::BTLink* nl = asset_.ParentLink(target)) { selectedLink_ = nl->id; selectedNode_ = 0; }
            }
            linking_ = false;
            linkFrom_ = 0;
        }

        // ---------------- 右クリックメニュー ----------------
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
            contextPos_ = ToCanvas(mouse);
            contextNode_ = HitNode(mouse);
            contextLink_ = contextNode_ ? 0 : HitLink(mouse);
            if (contextNode_) { selectedNode_ = contextNode_; selectedLink_ = 0; } else if (contextLink_) { selectedLink_ = contextLink_; selectedNode_ = 0; }
            ImGui::OpenPopup("##btContext");
        }

        // ---------------- Delete キー ----------------
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput
            && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            DeleteSelection();
        }

        // ---------------- 描画 ----------------
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(canvasMin_, canvasMax_, true);
        dl->AddRectFilled(canvasMin_, canvasMax_, IM_COL32(24, 24, 29, 255));

        const float grid = 40.0f * zoom_;   // 背景のグリッド
        float ox = std::fmod(pan_.x * zoom_, grid); if (ox < 0.0f) ox += grid;
        float oy = std::fmod(pan_.y * zoom_, grid); if (oy < 0.0f) oy += grid;
        for (float x = ox; x < avail.x; x += grid)
            dl->AddLine(ImVec2(canvasMin_.x + x, canvasMin_.y), ImVec2(canvasMin_.x + x, canvasMax_.y), IM_COL32(255, 255, 255, 14));
        for (float y = oy; y < avail.y; y += grid)
            dl->AddLine(ImVec2(canvasMin_.x, canvasMin_.y + y), ImVec2(canvasMax_.x, canvasMin_.y + y), IM_COL32(255, 255, 255, 14));

        for (const auto& l : asset_.links) DrawLink(dl, l);
        for (const auto& n : asset_.nodes) DrawNode(dl, n);

        // 接続中は、出力ピンからマウスまで仮の線を引く
        if (linking_) {
            if (const AI::BTNode* from = asset_.FindNode(linkFrom_)) {
                const ImVec2 a = OutPin(*from);
                const float d = (std::max)(50.0f * zoom_, std::fabs(mouse.x - a.x) * 0.5f);
                dl->AddBezierCubic(a, ImVec2(a.x + d, a.y), ImVec2(mouse.x - d, mouse.y), mouse,
                    IM_COL32(255, 200, 60, 255), 2.5f * zoom_);
            }
        }

        // 操作ヒント
        dl->AddText(ImVec2(canvasMin_.x + 8.0f, canvasMax_.y - 20.0f), IM_COL32(150, 150, 165, 180),
            "Right-click: add node   Drag blue pin -> white pin: connect   Delete: remove   MMB / Alt+drag: pan   Wheel: zoom");
        dl->PopClipRect();

        // ---------------- ポップアップの中身 ----------------
        if (ImGui::BeginPopup("##btContext")) {
            if (contextNode_ != 0) {
                const AI::BTNode* n = asset_.FindNode(contextNode_);
                if (n && n->type != AI::NodeType::Root && ImGui::MenuItem("Delete Node")) DeleteSelection();
                if (ImGui::MenuItem("Disconnect From Parent")) {
                    if (const AI::BTLink* p = asset_.ParentLink(contextNode_)) { asset_.RemoveLink(p->id); dirty_ = true; }
                }
            } else if (contextLink_ != 0) {
                if (ImGui::MenuItem("Delete Link")) DeleteSelection();
            } else {
                ImGui::TextDisabled("Add Node");
                ImGui::Separator();
                for (AI::NodeType t : kAddableTypes) {
                    if (ImGui::MenuItem(AI::ToString(t))) {
                        const uint32_t id = asset_.AddNode(t, AI::ToString(t),
                            contextPos_.x - kNodeW * 0.5f, contextPos_.y - kNodeH * 0.5f);
                        selectedNode_ = id;
                        selectedLink_ = 0;
                        dirty_ = true;
                    }
                }
            }
            ImGui::EndPopup();
        }
    }

} // namespace EGGEngine

#endif