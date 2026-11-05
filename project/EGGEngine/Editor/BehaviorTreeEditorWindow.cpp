#ifdef EGG_EDITOR

#include "BehaviorTreeEditorWindow.h"
#include "EGGEngine/AI/DifficultyManager.h"
#include "EGGEngine/AI/BehaviorTreeWorld.h"
#include "EGGEngine/Component/AIComponents.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>

namespace EGGEngine {

    namespace {

        constexpr float kNodeW = 190.0f;     // ツリーのノードの大きさ(キャンバス座標)
        constexpr float kNodeH = 58.0f;
        constexpr float kValueW = 180.0f;    // 値のノードの幅
        constexpr float kHeaderH = 22.0f;
        constexpr float kPinR = 6.0f;
        constexpr float kPortH = 20.0f;      // 入力ピン 1 行の高さ
        constexpr float kPortR = 4.5f;
        constexpr float kResultH = 18.0f;    // 値のノードの「= 値」の行

        const ImU32 kDataColor = IM_COL32(235, 195, 80, 255);

        ImU32 NodeColor(AI::NodeType t) {
            switch (t) {
            case AI::NodeType::Root:             return IM_COL32(140, 60, 60, 255);
            case AI::NodeType::WeightedSelector: return IM_COL32(50, 100, 170, 255);
            case AI::NodeType::Sequence:         return IM_COL32(55, 125, 80, 255);
            case AI::NodeType::IfIntent:         return IM_COL32(160, 110, 40, 255);
            case AI::NodeType::SetIntent:        return IM_COL32(120, 65, 150, 255);
            case AI::NodeType::Action:           return IM_COL32(80, 80, 92, 255);
            case AI::NodeType::SubTree:          return IM_COL32(45, 125, 125, 255);
            case AI::NodeType::IfDifficulty:     return IM_COL32(170, 70, 110, 255);
            case AI::NodeType::Condition:        return IM_COL32(125, 135, 45, 255);
            case AI::NodeType::IfValue:          return IM_COL32(185, 90, 50, 255);
            case AI::NodeType::SetVariable:      return IM_COL32(95, 70, 160, 255);
            case AI::NodeType::SetField:         return IM_COL32(80, 90, 160, 255);
            case AI::NodeType::Constant:         return IM_COL32(85, 95, 110, 255);
            case AI::NodeType::GetGameObject:        return IM_COL32(35, 110, 135, 255);
            case AI::NodeType::GetField:         return IM_COL32(35, 120, 120, 255);
            case AI::NodeType::GetVariable:      return IM_COL32(60, 100, 140, 255);
            case AI::NodeType::Math:             return IM_COL32(65, 115, 60, 255);
            case AI::NodeType::Compare:          return IM_COL32(150, 95, 40, 255);
            case AI::NodeType::Logic:            return IM_COL32(110, 80, 150, 255);
            case AI::NodeType::Random:           return IM_COL32(140, 60, 115, 255);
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

        float BezierDistance(const ImVec2 p[4], const ImVec2& mouse) {
            float best = 1e9f;
            ImVec2 prev = p[0];
            for (int i = 1; i <= 24; ++i) {
                const ImVec2 cur = Bezier(p[0], p[1], p[2], p[3], i / 24.0f);
                best = (std::min)(best, DistToSegment(mouse, prev, cur));
                prev = cur;
            }
            return best;
        }

        std::string SanitizeName(const char* raw) {
            std::string s;
            for (const char* c = raw; *c; ++c) {
                const unsigned char ch = static_cast<unsigned char>(*c);
                if (std::isalnum(ch) || ch == '_' || ch == '-') s.push_back(*c);
            }
            return s;
        }

        // 文字列を編集する入力欄 (std::string 用)
        bool InputString(const char* label, std::string& value, float width = 0.0f) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%s", value.c_str());
            if (width > 0.0f) ImGui::SetNextItemWidth(width);
            if (ImGui::InputText(label, buf, sizeof(buf))) { value = buf; return true; }
            return false;
        }

        // 長い文字列を表示用に短くする (バイト数で切るので、日本語の途中で切らないよう UTF-8 の先頭まで戻す)
        std::string Shorten(const std::string& s, size_t max) {
            if (s.size() <= max) return s;
            size_t cut = max - 2;
            while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
            return s.substr(0, cut) + "..";
        }

        const AI::NodeType kTreeTypes[] = {
            AI::NodeType::WeightedSelector, AI::NodeType::Sequence, AI::NodeType::IfIntent, AI::NodeType::IfDifficulty,
            AI::NodeType::IfValue, AI::NodeType::Condition, AI::NodeType::SetIntent, AI::NodeType::SetVariable,
            AI::NodeType::SetField, AI::NodeType::Action, AI::NodeType::SubTree,
        };

        const char* TreeTypeHelp(AI::NodeType t) {
            switch (t) {
            case AI::NodeType::WeightedSelector: return "子から重みで 1 つ選ぶ";
            case AI::NodeType::Sequence:         return "子を上から順に (1 つ失敗したら止まる)";
            case AI::NodeType::IfIntent:         return "狙いで分ける";
            case AI::NodeType::IfDifficulty:     return "難易度で分ける";
            case AI::NodeType::IfValue:          return "値で分ける (距離 < 5 なら近接、など)";
            case AI::NodeType::Condition:        return "値が true なら成功 (Sequence の途中に置くと「〜のときだけ」)";
            case AI::NodeType::SetIntent:        return "狙いを変える";
            case AI::NodeType::SetVariable:      return "AI の変数に値を入れる";
            case AI::NodeType::SetField:         return "オブジェクトの値を書き換える";
            case AI::NodeType::Action:           return "行動 (イベント AI.<名前> を出す)";
            case AI::NodeType::SubTree:          return "別のツリーを呼ぶ";
            default: return "";
            }
        }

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
        selectedNode_ = selectedLink_ = selectedDataLink_ = draggingNode_ = 0;
        linking_ = dataLinking_ = false;
        selection_.clear();
        range_.Cancel();
        history_.Reset();
        lastTrace_.clear();
        dryLines_.clear();
        dryValues_.clear();
        dryErrors_.clear();
        pan_ = ImVec2(40.0f, 40.0f);
        zoom_ = 1.0f;
        return true;
    }

    void BehaviorTreeEditorWindow::NewAsset(const std::string& name) {
        if (name.empty()) return;
        asset_.InitEmpty();
        assetName_ = name;
        selectedNode_ = selectedLink_ = selectedDataLink_ = draggingNode_ = 0;
        linking_ = dataLinking_ = false;
        selection_.clear();
        range_.Cancel();
        history_.Reset();
        lastTrace_.clear();
        dryLines_.clear();
        dryValues_.clear();
        dryErrors_.clear();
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
        HandleShortcuts();

        ImGui::BeginChild("##btSide", ImVec2(320.0f, 0.0f), true);
        DrawSidePanel();
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("##btCanvas", ImVec2(0.0f, 0.0f), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        DrawCanvas();
        ImGui::EndChild();

        DrawUnsavedPopup();
        // 元に戻すの記録 (操作が終わって落ち着いたときに、前と比べる)
        const bool busy = linking_ || dataLinking_ || draggingNode_ != 0 || range_.IsDragging() || EditHistoryInput::PointerBusy();
        history_.Track(asset_, [](const AI::BTAsset& a) { return a.ToJson().dump(); }, busy);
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
        DrawDifficultySection();
        ImGui::Spacing();
        DrawInspectorSection();
        ImGui::Spacing();
        DrawDryRunSection();
        ImGui::Spacing();
        DrawLiveSection();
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

    // 難易度 : 入力欄から追加。全ツリー共通。並び順は簡単な順に (▲▼ で入れ替え)
    void BehaviorTreeEditorWindow::DrawDifficultySection() {
        if (!ImGui::CollapsingHeader("Difficulties (難易度)")) return;

        auto& reg = AI::DifficultyRegistry::Get();

        ImGui::SetNextItemWidth(170.0f);
        const bool enter = ImGui::InputText("##newDifficulty", newDifficultyBuf_, sizeof(newDifficultyBuf_),
            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        const bool add = ImGui::Button("Add##difficulty");
        if ((enter || add) && newDifficultyBuf_[0] != '\0') {
            if (reg.Add(newDifficultyBuf_)) newDifficultyBuf_[0] = '\0';
        }

        std::string removeName, upName, downName;
        const std::string& current = DifficultyManager::Get().GetCurrent();
        for (const auto& difficulty : reg.Difficulties()) {
            ImGui::PushID(difficulty.c_str());
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::TextUnformatted(difficulty.c_str());
            if (difficulty == current) {
                ImGui::SameLine();
                ImGui::TextDisabled("(今)");
            }
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 52.0f);
            if (ImGui::SmallButton("^")) upName = difficulty;
            ImGui::SameLine();
            if (ImGui::SmallButton("v")) downName = difficulty;
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) removeName = difficulty;
            ImGui::PopID();
        }
        if (!upName.empty()) reg.Move(upName, -1);
        if (!downName.empty()) reg.Move(downName, 1);
        if (!removeName.empty()) reg.Remove(removeName);   // 使用中の分岐は名前のまま残る
        ImGui::TextDisabled("簡単な順に並べる。何も選んでいないときは、一番上が今の難易度");
    }

    // 値を編集する (種類 + 中身)。変えたら true
    bool BehaviorTreeEditorWindow::EditValue(const char* id, AI::BTValue& v, bool allowNone) {
        using K = AI::BTValue::Kind;
        bool changed = false;
        ImGui::PushID(id);
        static const K kinds[] = { K::None, K::Number, K::Bool, K::Vector, K::String };
        ImGui::SetNextItemWidth(72.0f);
        if (ImGui::BeginCombo("##kind", v.kind == K::None ? "(none)" : AI::BTValue::KindName(v.kind))) {
            for (K k : kinds) {
                if (k == K::None && !allowNone) continue;
                if (ImGui::Selectable(k == K::None ? "(none)" : AI::BTValue::KindName(k), v.kind == k)) {
                    // 今の値をなるべく引き継ぐ
                    AI::BTValue next;
                    switch (k) {
                    case K::Number: next = AI::BTValue::Number(v.AsNumber()); break;
                    case K::Bool:   next = AI::BTValue::Bool(v.AsBool()); break;
                    case K::Vector: next = AI::BTValue::Vector(v.kind == K::Vector ? v.vector : AI::BTVec{}); break;
                    case K::String: next = AI::BTValue::String(v.kind == K::None ? std::string() : v.ToString()); break;
                    default: break;
                    }
                    v = next;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        const float w = (std::max)(60.0f, ImGui::GetContentRegionAvail().x);
        ImGui::SetNextItemWidth(w);
        switch (v.kind) {
        case K::Number: changed |= ImGui::DragFloat("##n", &v.number, 0.05f); break;
        case K::Bool:   changed |= ImGui::Checkbox("##b", &v.boolean); break;
        case K::Vector: changed |= ImGui::DragFloat3("##v", &v.vector.x, 0.05f); break;
        case K::String: changed |= InputString("##s", v.text); break;
        case K::Object: ImGui::TextDisabled("object #%u", v.object); break;
        default:        ImGui::TextDisabled(allowNone ? "(つながっていない)" : ""); break;
        }
        ImGui::PopID();
        return changed;
    }

    // AI の変数として使われている名前 (SetVariable / GetVariable のキーと、決まっている物)
    std::vector<std::string> BehaviorTreeEditorWindow::KnownVariables() const {
        std::set<std::string> keys{ "intent", "time", "difficulty" };
        for (const auto& n : asset_.nodes) {
            if ((n.type == AI::NodeType::SetVariable || n.type == AI::NodeType::GetVariable) && !n.key.empty()) keys.insert(n.key);
        }
        return std::vector<std::string>(keys.begin(), keys.end());
    }

    // 種類ごとの設定
    void BehaviorTreeEditorWindow::DrawNodeSettings(AI::BTNode& n) {
        auto& reg = AI::IntentRegistry::Get();

        // ---- op (演算 / 探し方) ----
        if (const auto* ops = AI::OpsOf(n.type)) {
            const AI::OpInfo* current = AI::FindOp(n.type, n.op);
            if (ImGui::BeginCombo(n.type == AI::NodeType::GetGameObject ? "Find" : "Op", n.op.c_str())) {
                for (const auto& o : *ops) {
                    if (ImGui::Selectable(o.name, n.op == o.name)) {
                        // 名前が前の op のままなら、新しい op の名前にする
                        if (n.name == n.op || n.name == AI::ToString(n.type)) n.name = o.name;
                        n.op = o.name;
                        asset_.PruneDataLinks();
                        dirty_ = true;
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", o.description);
                }
                ImGui::EndCombo();
            }
            if (current) ImGui::TextWrapped("%s", current->description);
        }

        switch (n.type) {
        case AI::NodeType::Action: {
            const auto& catalog = AI::ActionCatalog::Get();
            if (!catalog.Entries().empty()) {
                if (ImGui::BeginCombo("Action##actionCatalog", n.name.empty() ? "(選ぶ)" : n.name.c_str())) {
                    std::string group = "\x01";
                    for (const auto& e : catalog.Entries()) {
                        if (e.group != group) {
                            group = e.group;
                            if (!group.empty()) ImGui::SeparatorText(group.c_str());
                        }
                        if (ImGui::Selectable(e.name.c_str(), e.name == n.name)) { n.name = e.name; dirty_ = true; }
                        if (ImGui::IsItemHovered() && !e.description.empty()) ImGui::SetTooltip("%s", e.description.c_str());
                    }
                    ImGui::EndCombo();
                }
                if (const auto* entry = catalog.Find(n.name)) {
                    ImGui::TextWrapped("%s", entry->description.c_str());
                } else if (!n.name.empty()) {
                    ImGui::TextDisabled("(登録されていない Action 名。ゲーム側で受け取る処理が無いと何も起きない)");
                }
            }
            ImGui::TextDisabled("param に値を入れると、イベントは AI.%s:<値> になる", n.name.c_str());
            break;
        }
        case AI::NodeType::SetIntent: {
            const char* cur = n.intent.empty() ? "(none)" : n.intent.c_str();
            if (ImGui::BeginCombo("Intent", cur)) {
                for (const auto& in : reg.Intents()) {
                    if (ImGui::Selectable(in.c_str(), in == n.intent)) { n.intent = in; dirty_ = true; }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case AI::NodeType::SubTree: {
            const char* cur = n.subTree.empty() ? "(none)" : n.subTree.c_str();
            // ※ラベルは先頭の折りたたみヘッダ "Tree" と同じ ID になってしまうので、## で別 ID にする
            if (ImGui::BeginCombo("Tree##subTreeCombo", cur)) {
                for (const auto& name : assetFiles_) {
                    if (name == assetName_) continue;   // 自分自身は呼ばせない
                    if (ImGui::Selectable(name.c_str(), name == n.subTree)) { n.subTree = name; dirty_ = true; }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case AI::NodeType::Constant:
            ImGui::TextUnformatted("Value");
            if (EditValue("constant", n.value, false)) dirty_ = true;
            break;
        case AI::NodeType::GetGameObject:
            if (n.op == "Name" || n.op == "Tag" || n.op == "Child") {
                if (InputString(n.op == "Tag" ? "Tag" : "Name", n.key)) dirty_ = true;
            }
            if (n.op != "Input") {
                ImGui::TextDisabled("Dry Run では、代わりにこの値を使う (位置など)");
                if (EditValue("test", n.test, true)) dirty_ = true;
            }
            break;
        case AI::NodeType::GetVariable:
        case AI::NodeType::SetVariable: {
            if (InputString("Variable", n.key, 150.0f)) dirty_ = true;
            ImGui::SameLine();
            if (ImGui::BeginCombo("##knownVars", "", ImGuiComboFlags_NoPreview)) {
                for (const auto& k : KnownVariables()) {
                    if (ImGui::Selectable(k.c_str(), k == n.key)) { n.key = k; dirty_ = true; }
                }
                ImGui::EndCombo();
            }
            if (n.type == AI::NodeType::GetVariable) {
                ImGui::TextWrapped("intent / time / difficulty は決まった値。ほかは SetVariable やスクリプトの AI::SetFloat で入れた物");
                ImGui::TextDisabled("まだ入っていないとき (と Dry Run) はこの値");
                if (EditValue("test", n.test, true)) dirty_ = true;
            } else {
                ImGui::TextDisabled("\"intent\" に入れると狙いが変わる");
            }
            break;
        }
        case AI::NodeType::GetField:
        case AI::NodeType::SetField: {
            const std::vector<std::string> types = BTSchema::ComponentTypes();
            if (ImGui::BeginCombo("Component", n.component.c_str())) {
                for (const auto& t : types) {
                    if (ImGui::Selectable(t.c_str(), t == n.component)) {
                        n.component = t;
                        const auto fields = BTSchema::Fields(t);
                        if (!fields.empty()) n.field = fields.front().name;
                        dirty_ = true;
                    }
                }
                ImGui::EndCombo();
            }
            if (InputString("##componentText", n.component, 150.0f)) dirty_ = true;
            ImGui::SameLine();
            ImGui::TextDisabled("(直接書いてもよい)");
            if (n.component != AI::kTransformComponent) {
                ImGui::SetNextItemWidth(80.0f);
                if (ImGui::DragInt("Index", &n.index, 0.1f, 0, 16)) { n.index = (std::max)(0, n.index); dirty_ = true; }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("同じコンポーネントが 2 つ以上あるときの番号 (0 から)");
            }
            const auto fields = BTSchema::Fields(n.component);
            if (ImGui::BeginCombo("Field", n.field.c_str())) {
                for (const auto& f : fields) {
                    std::string label = f.name + "  (" + f.type + (f.writable ? "" : ", 読むだけ") + ")";
                    if (!f.description.empty()) label += "  " + f.description;
                    const bool disabled = n.type == AI::NodeType::SetField && !f.writable;
                    if (disabled) ImGui::BeginDisabled();
                    if (ImGui::Selectable(label.c_str(), f.name == n.field)) { n.field = f.name; dirty_ = true; }
                    if (disabled) ImGui::EndDisabled();
                }
                ImGui::EndCombo();
            }
            if (InputString("##fieldText", n.field, 150.0f)) dirty_ = true;
            ImGui::SameLine();
            ImGui::TextDisabled("(直接書いてもよい)");
            if (fields.empty() && n.component != AI::kTransformComponent) {
                ImGui::TextWrapped("値の一覧が取れません (スクリプトのコンパイル前など)。名前を直接書けば Play 中は読めます");
            }
            ImGui::TextDisabled("object をつながないときは、自分のオブジェクト");
            if (n.type == AI::NodeType::GetField) {
                ImGui::TextDisabled("Dry Run では、代わりにこの値を使う");
                if (EditValue("test", n.test, true)) dirty_ = true;
            }
            break;
        }
        case AI::NodeType::Condition:
            ImGui::TextDisabled("condition が true なら成功、false なら失敗");
            break;
        case AI::NodeType::IfValue:
            ImGui::TextDisabled("下の Children で、分岐ごとの条件を決める (条件なし = else)");
            break;
        default:
            break;
        }
    }

    // 入力ピンの一覧 : つながっていれば元のノード、つながっていなければ値を書く
    void BehaviorTreeEditorWindow::DrawInputsSection(AI::BTNode& n) {
        const auto ports = asset_.InputPorts(n);
        bool any = false;
        for (const auto& p : ports) {
            if (p.key.rfind("w:", 0) == 0) continue;   // 重みは Children の欄で
            if (!any) { ImGui::Separator(); ImGui::TextUnformatted("Inputs"); any = true; }
            ImGui::PushID(p.key.c_str());
            ImGui::TextColored(ImVec4(0.92f, 0.76f, 0.31f, 1.0f), "%s", p.label.c_str());
            ImGui::SameLine(80.0f);
            if (const AI::BTDataLink* d = asset_.DataLinkTo(n.id, p.key)) {
                const AI::BTNode* from = asset_.FindNode(d->from);
                const std::string fromText = from ? from->name + " (" + AI::ToString(from->type) + ")" : std::string("?");
                ImGui::Text("<- %s", fromText.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) { asset_.RemoveDataLink(d->id); dirty_ = true; }
            } else {
                AI::BTValue lit;
                auto it = n.literals.find(p.key);
                if (it != n.literals.end()) lit = it->second;
                if (EditValue("lit", lit, true)) {
                    if (lit.IsNone()) n.literals.erase(p.key);
                    else n.literals[p.key] = lit;
                    dirty_ = true;
                }
            }
            ImGui::PopID();
        }
        if (n.type == AI::NodeType::Action && any) ImGui::TextDisabled("param : (none) なら付けない");
    }

    void BehaviorTreeEditorWindow::DrawInspectorSection() {
        if (!ImGui::CollapsingHeader("Selected", ImGuiTreeNodeFlags_DefaultOpen)) return;

        // ---------- いくつか選んでいる ----------
        if (selection_.size() > 1) {
            ImGui::Text("%d nodes selected", static_cast<int>(selection_.size()));
            ImGui::TextDisabled("ドラッグでまとめて動かす / Delete で消す / Ctrl+C でコピー");
            return;
        }
        // ---------- 選択ノード ----------
        if (AI::BTNode* n = asset_.FindNode(selectedNode_)) {
            ImGui::Text("Type: %s   (id %u)", AI::ToString(n->type), n->id);

            char buf[128];
            std::snprintf(buf, sizeof(buf), "%s", n->name.c_str());
            if (ImGui::InputText("Name", buf, sizeof(buf))) { n->name = buf; dirty_ = true; }

            DrawNodeSettings(*n);
            DrawInputsSection(*n);

            // 計算した値 / エラー
            if (AI::IsValueNode(n->type)) {
                const std::string value = ValueText(n->id);
                if (!value.empty()) ImGui::Text("= %s", value.c_str());
            }
            if (const auto* errors = ShownErrors()) {
                auto it = errors->find(n->id);
                if (it != errors->end()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", it->second.c_str());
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
                            for (const auto& in : AI::IntentRegistry::Get().Intents()) {
                                if (ImGui::Selectable(in.c_str(), in == l->intent)) { l->intent = in; dirty_ = true; }
                            }
                            ImGui::EndCombo();
                        }
                        ImGui::SameLine();
                    }
                    if (n->type == AI::NodeType::IfDifficulty) {
                        ImGui::SetNextItemWidth(120.0f);
                        const char* cur = l->difficulty.empty() ? "(else)" : l->difficulty.c_str();
                        if (ImGui::BeginCombo("##difficulty", cur)) {
                            if (ImGui::Selectable("(else)", l->difficulty.empty())) { l->difficulty.clear(); dirty_ = true; }
                            for (const auto& d : AI::DifficultyRegistry::Get().Difficulties()) {
                                if (ImGui::Selectable(d.c_str(), d == l->difficulty)) { l->difficulty = d; dirty_ = true; }
                            }
                            ImGui::EndCombo();
                        }
                        ImGui::SameLine();
                    }
                    if (n->type == AI::NodeType::IfValue) {
                        ImGui::SetNextItemWidth(70.0f);
                        const char* cur = l->cmp.empty() ? "(else)" : l->cmp.c_str();
                        const AI::OpInfo* chosen = nullptr;
                        if (ImGui::BeginCombo("##cmp", cur)) {
                            for (const auto& c : AI::BranchConditions()) {
                                if (ImGui::Selectable(c.name[0] ? c.name : "(else)", l->cmp == c.name)) { l->cmp = c.name; dirty_ = true; }
                                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", c.description);
                            }
                            ImGui::EndCombo();
                        }
                        for (const auto& c : AI::BranchConditions()) if (l->cmp == c.name) chosen = &c;
                        if (chosen && !chosen->inputs.empty()) { ImGui::SameLine(); if (InputString("##cmpA", l->cmpA, 60.0f)) dirty_ = true; }
                        if (chosen && chosen->inputs.size() > 1) { ImGui::SameLine(); if (InputString("##cmpB", l->cmpB, 60.0f)) dirty_ = true; }
                        ImGui::SameLine();
                    }
                    if (AI::UsesWeights(n->type)) {
                        if (const AI::BTDataLink* d = asset_.DataLinkTo(n->id, "w:" + std::to_string(l->id))) {
                            const AI::BTNode* from = asset_.FindNode(d->from);
                            ImGui::TextColored(ImVec4(0.92f, 0.76f, 0.31f, 1.0f), "w <- %s", from ? from->name.c_str() : "?");
                            ImGui::SameLine();
                            if (ImGui::SmallButton("x##w")) { asset_.RemoveDataLink(d->id); dirty_ = true; }
                        } else {
                            ImGui::SetNextItemWidth(70.0f);
                            if (ImGui::DragFloat("##w", &l->weight, 0.1f, 0.0f, 10000.0f, "%.2f")) {
                                l->weight = (std::max)(0.0f, l->weight);
                                dirty_ = true;
                            }
                        }
                        ImGui::SameLine();
                        const float pct = LinkPercent(*l);
                        if (pct >= 0.0f) ImGui::Text("%.0f%%", pct); else ImGui::TextDisabled("?%%");
                    }
                    ImGui::PopID();
                }
                if (AI::UsesWeights(n->type)) ImGui::TextDisabled("重みのピン (ノードの左下) に値をつなぐと、その値が重みになる");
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
                const float pct = LinkPercent(*l);
                if (pct >= 0.0f) ImGui::Text("= %.0f%%", pct);
            }
            if (ImGui::Button("Delete Link")) DeleteSelection();
            return;
        }

        // ---------- 選択した値のリンク ----------
        if (const AI::BTDataLink* d = asset_.FindDataLink(selectedDataLink_)) {
            const AI::BTNode* from = asset_.FindNode(d->from);
            const AI::BTNode* to = asset_.FindNode(d->to);
            ImGui::Text("Value: %s -> %s.%s", from ? from->name.c_str() : "?", to ? to->name.c_str() : "?", d->port.c_str());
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
        std::vector<std::string> notes;

        lastTrace_.clear();
        dryValues_.clear();
        dryErrors_.clear();
        AI::BehaviorTreeRunner::Context ctx;
        ctx.blackboard = &bb;
        ctx.rng = &rng;
        ctx.trace = &lastTrace_;
        ctx.values = &dryValues_;
        ctx.errors = &dryErrors_;
        if (!dryDifficulty_.empty()) ctx.difficulty = &dryDifficulty_;
        ctx.loadAsset = MakeLoader();
        ctx.onAction = [&actions](const std::string& a) { actions.push_back(a); return AI::Status::Success; };
        ctx.onNote = [&notes](const std::string& s) { notes.push_back(s); };

        const AI::Status s = AI::BehaviorTreeRunner::Run(asset_, ctx);

        // 通らなかった値ノードも、表示のために計算しておく
        for (const auto& n : asset_.nodes) {
            if (AI::IsValueNode(n.type) && !dryValues_.count(n.id)) AI::BehaviorTreeRunner::Evaluate(asset_, n.id, ctx);
        }

        dryLines_.clear();
        dryLines_.push_back(std::string("Result: ") + (s == AI::Status::Success ? "Success" : "Failure"));
        for (const auto& a : actions) dryLines_.push_back("Action: " + a);
        for (const auto& note : notes) dryLines_.push_back(note);
        dryLines_.push_back("Intent after: " + (bb.intent.empty() ? std::string("(none)") : bb.intent));
    }

    void BehaviorTreeEditorWindow::RunSimulation(int runs) {
        lastTrace_.clear();
        std::random_device rd;
        const auto r = AI::BehaviorTreeRunner::Simulate(asset_, dryIntent_, runs, MakeLoader(), rd(),
            dryDifficulty_.empty() ? nullptr : &dryDifficulty_);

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
        // 難易度 : 空 = 今の難易度 (DifficultyManager)
        {
            const std::string label = dryDifficulty_.empty() ? "(今の難易度 : " + DifficultyManager::Get().GetCurrent() + ")" : dryDifficulty_;
            if (ImGui::BeginCombo("Difficulty", label.c_str())) {
                if (ImGui::Selectable("(今の難易度)", dryDifficulty_.empty())) dryDifficulty_.clear();
                for (const auto& d : AI::DifficultyRegistry::Get().Difficulties()) {
                    if (ImGui::Selectable(d.c_str(), d == dryDifficulty_)) dryDifficulty_ = d;
                }
                ImGui::EndCombo();
            }
        }
        ImGui::TextWrapped("ゲームの値 (GetObject / GetField / GetVariable) は、ノードに書いた Dry Run の値を使う");

        if (ImGui::Button("Tick Once")) RunTickOnce();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f);
        ImGui::DragInt("##runs", &dryRuns_, 10.0f, 1, 1000000);
        dryRuns_ = (std::max)(1, dryRuns_);
        ImGui::SameLine();
        if (ImGui::Button("Run x N")) RunSimulation(dryRuns_);

        if ((!lastTrace_.empty() || !dryValues_.empty()) && ImGui::SmallButton("Clear Highlight")) {
            lastTrace_.clear();
            dryValues_.clear();
            dryErrors_.clear();
        }
        for (const auto& line : dryLines_) ImGui::TextUnformatted(line.c_str());
    }

    // ---------- Live : Play 中のエージェントが、最後に判断したときの道と値 ----------
    BehaviorTreeAgent* BehaviorTreeEditorWindow::LiveAgent() const {
        if (!liveEnabled_ || assetName_.empty()) return nullptr;
        BehaviorTreeAgent* first = nullptr;
        for (BehaviorTreeAgent* agent : BehaviorTreeAgent::LiveAgents()) {
            if (!agent->IsRunning() || agent->TreeName() != assetName_) continue;
            if (liveObject_ != 0 && agent->owner.GetId() == liveObject_) return agent;
            if (!first) first = agent;
        }
        return first;
    }

    void BehaviorTreeEditorWindow::DrawLiveSection() {
        if (!ImGui::CollapsingHeader("Live (Play 中)", ImGuiTreeNodeFlags_DefaultOpen)) return;
        ImGui::Checkbox("ノードに Play 中の値を出す", &liveEnabled_);

        std::vector<BehaviorTreeAgent*> agents;
        for (BehaviorTreeAgent* agent : BehaviorTreeAgent::LiveAgents()) {
            if (agent->IsRunning() && agent->TreeName() == assetName_) agents.push_back(agent);
        }
        if (agents.empty()) {
            ImGui::TextDisabled("このツリーを動かしているオブジェクトはありません (Play すると出ます)");
            return;
        }
        BehaviorTreeAgent* live = LiveAgent();
        auto labelOf = [](BehaviorTreeAgent* a) { return a->owner.GetName() + "  #" + std::to_string(a->owner.GetId()); };
        const std::string preview = live ? labelOf(live) : std::string("(選ぶ)");
        if (ImGui::BeginCombo("Object", preview.c_str())) {
            for (BehaviorTreeAgent* a : agents) {
                if (ImGui::Selectable(labelOf(a).c_str(), a == live)) liveObject_ = a->owner.GetId();
            }
            ImGui::EndCombo();
        }
        if (!live) return;
        const AI::Blackboard& bb = live->GetBlackboard();
        ImGui::Text("Intent: %s", bb.intent.empty() ? "(none)" : bb.intent.c_str());
        ImGui::Text("判断した回数: %d   time: %.1f", live->TickCount(), bb.time);
        for (const auto& a : live->LastActions()) ImGui::BulletText("Action: %s", a.c_str());
        if (!bb.variables.empty()) {
            ImGui::TextUnformatted("Variables");
            for (const auto& [k, v] : bb.variables) ImGui::BulletText("%s = %s", k.c_str(), v.ToString().c_str());
        }
        for (const auto& [id, text] : live->LastErrors()) {
            const AI::BTNode* n = asset_.FindNode(id);
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s: %s", n ? n->name.c_str() : "?", text.c_str());
        }
        if (dirty_) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "未保存の変更は、保存して Play し直すと使われる");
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
    // 表示する値 (Play 中なら Live、そうでなければ Dry Run)
    // ============================================================
    const std::map<uint32_t, AI::BTValue>* BehaviorTreeEditorWindow::ShownValues() const {
        if (BehaviorTreeAgent* live = LiveAgent()) return &live->LastValues();
        return dryValues_.empty() ? nullptr : &dryValues_;
    }

    const std::map<uint32_t, std::string>* BehaviorTreeEditorWindow::ShownErrors() const {
        if (BehaviorTreeAgent* live = LiveAgent()) return &live->LastErrors();
        return dryErrors_.empty() ? nullptr : &dryErrors_;
    }

    const std::vector<uint32_t>& BehaviorTreeEditorWindow::ShownTrace() const {
        if (BehaviorTreeAgent* live = LiveAgent()) return live->LastTrace();
        return lastTrace_;
    }

    std::string BehaviorTreeEditorWindow::ValueText(uint32_t nodeId) const {
        const auto* values = ShownValues();
        if (!values) return "";
        auto it = values->find(nodeId);
        if (it == values->end()) return "";
        if (it->second.kind == AI::BTValue::Kind::Object) {
            if (BehaviorTreeAgent* live = LiveAgent()) {
                const GameObject go = live->owner.WithId(it->second.object);
                if (go.IsValid()) return go.GetName();
            }
        }
        if (it->second.IsNone()) return "(none)";
        return it->second.ToString();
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

    float BehaviorTreeEditorWindow::NodeWidth(const AI::BTNode& n) const {
        return AI::IsValueNode(n.type) ? kValueW : kNodeW;
    }

    float BehaviorTreeEditorWindow::NodeBaseHeight(const AI::BTNode& n) const {
        return AI::IsValueNode(n.type) ? kHeaderH + 20.0f : kNodeH;
    }

    float BehaviorTreeEditorWindow::NodeHeight(const AI::BTNode& n) const {
        const size_t ports = asset_.InputPorts(n).size();
        float h = NodeBaseHeight(n) + kPortH * static_cast<float>(ports);
        if (AI::IsValueNode(n.type)) h += kResultH;
        else if (ports > 0) h += 4.0f;
        return h;
    }

    void BehaviorTreeEditorWindow::NodeRect(const AI::BTNode& n, ImVec2& mn, ImVec2& mx) const {
        mn = ToScreen(ImVec2(n.x, n.y));
        mx = ImVec2(mn.x + NodeWidth(n) * zoom_, mn.y + NodeHeight(n) * zoom_);
    }

    ImVec2 BehaviorTreeEditorWindow::InPin(const AI::BTNode& n) const {
        const ImVec2 mn = ToScreen(ImVec2(n.x, n.y));
        return ImVec2(mn.x, mn.y + kNodeH * 0.5f * zoom_);
    }

    ImVec2 BehaviorTreeEditorWindow::OutPin(const AI::BTNode& n) const {
        const ImVec2 mn = ToScreen(ImVec2(n.x, n.y));
        return ImVec2(mn.x + NodeWidth(n) * zoom_, mn.y + kNodeH * 0.5f * zoom_);
    }

    ImVec2 BehaviorTreeEditorWindow::ValueOutPin(const AI::BTNode& n) const {
        const ImVec2 mn = ToScreen(ImVec2(n.x, n.y));
        return ImVec2(mn.x + NodeWidth(n) * zoom_, mn.y + kHeaderH * 0.5f * zoom_);
    }

    ImVec2 BehaviorTreeEditorWindow::PortPin(const AI::BTNode& n, size_t index) const {
        const ImVec2 mn = ToScreen(ImVec2(n.x, n.y));
        return ImVec2(mn.x, mn.y + (NodeBaseHeight(n) + kPortH * (static_cast<float>(index) + 0.5f)) * zoom_);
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

    bool BehaviorTreeEditorWindow::DataLinkPoints(const AI::BTDataLink& l, ImVec2 p[4]) const {
        const AI::BTNode* a = asset_.FindNode(l.from);
        const AI::BTNode* b = asset_.FindNode(l.to);
        if (!a || !b) return false;
        const auto ports = asset_.InputPorts(*b);
        size_t index = ports.size();
        for (size_t i = 0; i < ports.size(); ++i) if (ports[i].key == l.port) { index = i; break; }
        if (index == ports.size()) return false;
        p[0] = ValueOutPin(*a);
        p[3] = PortPin(*b, index);
        const float d = (std::max)(40.0f * zoom_, std::fabs(p[3].x - p[0].x) * 0.5f);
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

    uint32_t BehaviorTreeEditorWindow::HitValueOutPin(const ImVec2& mouse) const {
        const float r = (kPinR + 5.0f) * zoom_;
        for (auto it = asset_.nodes.rbegin(); it != asset_.nodes.rend(); ++it) {
            if (!AI::IsValueNode(it->type)) continue;
            const ImVec2 p = ValueOutPin(*it);
            const float dx = mouse.x - p.x, dy = mouse.y - p.y;
            if (dx * dx + dy * dy <= r * r) return it->id;
        }
        return 0;
    }

    // 入力ピン (丸の周りと、その行の左側の名前の所)
    bool BehaviorTreeEditorWindow::HitInputPort(const ImVec2& mouse, uint32_t& node, std::string& port) const {
        for (auto it = asset_.nodes.rbegin(); it != asset_.nodes.rend(); ++it) {
            const auto ports = asset_.InputPorts(*it);
            for (size_t i = 0; i < ports.size(); ++i) {
                const ImVec2 p = PortPin(*it, i);
                const bool rowY = std::fabs(mouse.y - p.y) <= kPortH * 0.5f * zoom_;
                const bool onPin = std::fabs(mouse.x - p.x) <= (kPortR + 6.0f) * zoom_;
                const bool onRow = mouse.x >= p.x && mouse.x <= p.x + 70.0f * zoom_;
                if (rowY && (onPin || onRow)) { node = it->id; port = ports[i].key; return true; }
            }
        }
        return false;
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
            const float d = BezierDistance(p, mouse);
            if (d < bestDist) { bestDist = d; best = l.id; }
        }
        return best;
    }

    uint32_t BehaviorTreeEditorWindow::HitDataLink(const ImVec2& mouse) const {
        uint32_t best = 0;
        float bestDist = 6.0f;
        for (const auto& l : asset_.dataLinks) {
            ImVec2 p[4];
            if (!DataLinkPoints(l, p)) continue;
            const float d = BezierDistance(p, mouse);
            if (d < bestDist) { bestDist = d; best = l.id; }
        }
        return best;
    }

    // ============================================================
    // 表示用の文字列
    // ============================================================
    // 同じ親・(条件のあるノードでは同じ条件)の兄弟の中での、この分岐が選ばれる確率(%)。
    // 重みに値をつないでいて、その値がまだ分からないときは -1
    float BehaviorTreeEditorWindow::LinkPercent(const AI::BTLink& l) const {
        const AI::BTNode* from = asset_.FindNode(l.from);
        if (!from) return 0.0f;
        const auto* values = ShownValues();
        bool known = true;
        auto weightOf = [&](const AI::BTLink& o) {
            if (const AI::BTDataLink* d = asset_.DataLinkTo(o.from, "w:" + std::to_string(o.id))) {
                if (values) {
                    auto it = values->find(d->from);
                    if (it != values->end()) return it->second.AsNumber();
                }
                known = false;
                return 0.0f;
            }
            return o.weight;
        };
        double total = 0.0;
        int count = 0;
        float mine = 0.0f;
        for (const auto& o : asset_.links) {
            if (o.from != l.from) continue;
            if (from->type == AI::NodeType::IfIntent && o.intent != l.intent) continue;
            if (from->type == AI::NodeType::IfDifficulty && o.difficulty != l.difficulty) continue;
            if (from->type == AI::NodeType::IfValue && (o.cmp != l.cmp || o.cmpA != l.cmpA || o.cmpB != l.cmpB)) continue;
            const float w = (std::max)(0.0f, weightOf(o));
            if (o.id == l.id) mine = w;
            total += w;
            ++count;
        }
        if (!known) return -1.0f;
        if (count == 0) return 0.0f;
        if (total <= 0.0) return 100.0f / count;
        return static_cast<float>(100.0 * mine / total);
    }

    std::string BehaviorTreeEditorWindow::LinkLabel(const AI::BTLink& l) const {
        const AI::BTNode* from = asset_.FindNode(l.from);
        if (!from) return "";
        char buf[160];
        const float pct = LinkPercent(l);
        const bool inputWeight = asset_.DataLinkTo(l.from, "w:" + std::to_string(l.id)) != nullptr;
        char weight[48];
        if (inputWeight) {
            if (pct >= 0.0f) std::snprintf(weight, sizeof(weight), "w <- (%.0f%%)", pct);
            else std::snprintf(weight, sizeof(weight), "w <- input");
        } else {
            std::snprintf(weight, sizeof(weight), "w %g (%.0f%%)", l.weight, pct);
        }
        switch (from->type) {
        case AI::NodeType::WeightedSelector:
            return weight;
        case AI::NodeType::IfIntent:
            std::snprintf(buf, sizeof(buf), "[%s] %s", l.intent.empty() ? "else" : l.intent.c_str(), weight);
            return buf;
        case AI::NodeType::IfDifficulty:
            std::snprintf(buf, sizeof(buf), "[%s] %s", l.difficulty.empty() ? "else" : l.difficulty.c_str(), weight);
            return buf;
        case AI::NodeType::IfValue: {
            std::string cond = "else";
            if (l.cmp == "true" || l.cmp == "false") cond = l.cmp;
            else if (l.cmp == "between") cond = l.cmpA + " .. " + l.cmpB;
            else if (!l.cmp.empty()) cond = l.cmp + " " + l.cmpA;
            std::snprintf(buf, sizeof(buf), "[%s] %s", cond.c_str(), weight);
            return buf;
        }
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
        auto field = [&]() {
            if (n.index > 0) return n.component + "[" + std::to_string(n.index) + "]." + n.field;
            return n.component + "." + n.field;
        };
        auto opCall = [&]() {
            const AI::OpInfo* op = AI::FindOp(n.type, n.op);
            if (!op) return n.op + " (?)";
            std::string s = n.op + "(";
            for (size_t i = 0; i < op->inputs.size(); ++i) s += (i ? ", " : "") + std::string(op->inputs[i]);
            return s + ")";
        };
        switch (n.type) {
        case AI::NodeType::Root:             return "entry";
        case AI::NodeType::WeightedSelector: return "pick by weight";
        case AI::NodeType::Sequence:         return "in order (top to bottom)";
        case AI::NodeType::IfIntent:         return "branch by intent";
        case AI::NodeType::IfDifficulty:     return "branch by difficulty";
        case AI::NodeType::IfValue:          return "branch by value";
        case AI::NodeType::Condition:        return "success if true";
        case AI::NodeType::SetIntent: {
            if (n.intent.empty()) return "intent: (none)";
            const bool missing = !AI::IntentRegistry::Get().Contains(n.intent);
            return "intent: " + n.intent + (missing ? " (missing!)" : "");
        }
        case AI::NodeType::SetVariable: return "var " + (n.key.empty() ? std::string("(none)") : n.key) + " = value";
        case AI::NodeType::SetField:    return field() + " = value";
        case AI::NodeType::Action:      return "action";
        case AI::NodeType::SubTree:     return n.subTree.empty() ? "tree: (none)" : "tree: " + n.subTree;
        case AI::NodeType::Constant:    return n.value.ToString();
        case AI::NodeType::GetGameObject:
            if (n.op == "Name" || n.op == "Tag" || n.op == "Child") return n.op + ": " + (n.key.empty() ? std::string("(none)") : n.key);
            return n.op;
        case AI::NodeType::GetField:    return field();
        case AI::NodeType::GetVariable: return "var " + (n.key.empty() ? std::string("(none)") : n.key);
        case AI::NodeType::Math:
        case AI::NodeType::Logic:
        case AI::NodeType::Random:      return opCall();
        case AI::NodeType::Compare:
            if (n.op == "Between") return "min <= value <= max";
            return "a " + n.op + " b";
        }
        return "";
    }

    void BehaviorTreeEditorWindow::DeleteSelection() {
        if (selectedDataLink_ != 0) {
            asset_.RemoveDataLink(selectedDataLink_);
            dirty_ = true;
        } else if (selectedLink_ != 0) {
            asset_.RemoveLink(selectedLink_);
            dirty_ = true;
        } else {
            std::vector<uint32_t> victims = selection_;
            if (victims.empty() && selectedNode_ != 0) victims.push_back(selectedNode_);
            for (uint32_t id : victims) {
                const AI::BTNode* n = asset_.FindNode(id);
                if (n && n->type != AI::NodeType::Root) {
                    asset_.RemoveNode(id);
                    dirty_ = true;
                }
            }
        }
        selectedNode_ = selectedLink_ = selectedDataLink_ = draggingNode_ = 0;
        selection_.clear();
    }

    // ============================================================
    // いくつも選ぶ・元に戻す / やり直す・コピー / 貼り付け
    // ============================================================
    namespace {
        struct TreeClipboard {
            std::vector<AI::BTNode> nodes;
            std::vector<AI::BTLink> links;          // コピーしたノード同士のツリーの線
            std::vector<AI::BTDataLink> dataLinks;  // コピーしたノード同士の値の線
        };
        TreeClipboard& Clipboard() {
            static TreeClipboard clipboard;     // 別のツリーにも貼れる
            return clipboard;
        }
        std::string TreeKey(const AI::BTAsset& asset) { return asset.ToJson().dump(); }
    }

    bool BehaviorTreeEditorWindow::IsSelected(uint32_t id) const {
        return std::find(selection_.begin(), selection_.end(), id) != selection_.end();
    }

    void BehaviorTreeEditorWindow::SelectOnly(uint32_t id) {
        selection_.assign(1, id);
        selectedNode_ = id;
        selectedLink_ = selectedDataLink_ = 0;
    }

    void BehaviorTreeEditorWindow::ClearSelection() {
        selection_.clear();
        selectedNode_ = selectedLink_ = selectedDataLink_ = 0;
    }

    void BehaviorTreeEditorWindow::SelectInRect(const ImVec2& mn, const ImVec2& mx, bool add) {
        if (!add) selection_.clear();
        selectedLink_ = selectedDataLink_ = 0;
        for (const AI::BTNode& n : asset_.nodes) {
            ImVec2 a, b;
            NodeRect(n, a, b);
            if (CanvasRangeSelect::Overlaps(mn, mx, ToCanvas(a), ToCanvas(b)) && !IsSelected(n.id)) selection_.push_back(n.id);
        }
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
    }

    void BehaviorTreeEditorWindow::SelectAll() {
        selection_.clear();
        for (const AI::BTNode& n : asset_.nodes) selection_.push_back(n.id);
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = selectedDataLink_ = 0;
    }

    void BehaviorTreeEditorWindow::HandleShortcuts() {
        ImGuiIO& io = ImGui::GetIO();
        if (!io.KeyCtrl || io.WantTextInput || !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return;
        if (linking_ || dataLinking_ || draggingNode_ != 0) return;
        if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) { if (io.KeyShift) Redo(); else Undo(); }
        else if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) Redo();
        else if (ImGui::IsKeyPressed(ImGuiKey_C, false)) CopySelection();
        else if (ImGui::IsKeyPressed(ImGuiKey_V, false)) PasteClipboard();
        else if (ImGui::IsKeyPressed(ImGuiKey_A, false)) SelectAll();
    }

    void BehaviorTreeEditorWindow::AfterHistoryApplied() {
        selection_.erase(std::remove_if(selection_.begin(), selection_.end(),
            [this](uint32_t id) { return asset_.FindNode(id) == nullptr; }), selection_.end());
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = selectedDataLink_ = 0;
        dirty_ = true;
    }

    void BehaviorTreeEditorWindow::Undo() {
        const std::string name = asset_.name;
        if (!history_.Undo(asset_, TreeKey)) return;
        asset_.name = name;
        AfterHistoryApplied();
    }

    void BehaviorTreeEditorWindow::Redo() {
        const std::string name = asset_.name;
        if (!history_.Redo(asset_, TreeKey)) return;
        asset_.name = name;
        AfterHistoryApplied();
    }

    void BehaviorTreeEditorWindow::CopySelection() {
        TreeClipboard copied;
        for (uint32_t id : selection_) {
            const AI::BTNode* n = asset_.FindNode(id);
            if (n && n->type != AI::NodeType::Root) copied.nodes.push_back(*n);   // Root は 1 つだけなので写さない
        }
        if (copied.nodes.empty()) return;
        auto inCopy = [&copied](uint32_t id) {
            for (const AI::BTNode& n : copied.nodes) if (n.id == id) return true;
            return false;
        };
        for (const AI::BTLink& l : asset_.links) if (inCopy(l.from) && inCopy(l.to)) copied.links.push_back(l);
        for (const AI::BTDataLink& l : asset_.dataLinks) if (inCopy(l.from) && inCopy(l.to)) copied.dataLinks.push_back(l);
        Clipboard() = std::move(copied);
    }

    void BehaviorTreeEditorWindow::PasteClipboard() {
        const TreeClipboard& clip = Clipboard();
        if (clip.nodes.empty()) return;
        // 貼る場所 : マウスがキャンバスの上なら、そこにまとまりの左上を。外なら元の所から少しずらす
        float minX = FLT_MAX, minY = FLT_MAX;
        for (const AI::BTNode& n : clip.nodes) { minX = (std::min)(minX, n.x); minY = (std::min)(minY, n.y); }
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        float dx = 30.0f, dy = 30.0f;
        if (mouse.x >= canvasMin_.x && mouse.y >= canvasMin_.y && mouse.x < canvasMax_.x && mouse.y < canvasMax_.y) {
            const ImVec2 c = ToCanvas(mouse);
            dx = c.x - minX;
            dy = c.y - minY;
        }
        std::map<uint32_t, uint32_t> newIds;
        selection_.clear();
        for (const AI::BTNode& n : clip.nodes) {
            const uint32_t id = asset_.AddNode(n.type, n.name, n.x + dx, n.y + dy);
            if (AI::BTNode* added = asset_.FindNode(id)) {
                AI::BTNode copy = n;
                copy.id = id;
                copy.x = n.x + dx;
                copy.y = n.y + dy;
                *added = std::move(copy);
            }
            newIds[n.id] = id;
            selection_.push_back(id);
        }
        // ツリーの線 (親から子へ。重み・分岐の条件も写す)
        for (const AI::BTLink& l : clip.links) {
            const auto from = newIds.find(l.from), to = newIds.find(l.to);
            if (from == newIds.end() || to == newIds.end() || !asset_.Connect(from->second, to->second)) continue;
            for (AI::BTLink& added : asset_.links) {
                if (added.from != from->second || added.to != to->second) continue;
                const uint32_t id = added.id;
                added = l;
                added.id = id;
                added.from = from->second;
                added.to = to->second;
                break;
            }
        }
        // 値の線
        for (const AI::BTDataLink& l : clip.dataLinks) {
            const auto from = newIds.find(l.from), to = newIds.find(l.to);
            if (from != newIds.end() && to != newIds.end()) asset_.ConnectData(from->second, to->second, l.port);
        }
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = selectedDataLink_ = 0;
        dirty_ = true;
    }

    void BehaviorTreeEditorWindow::AddNodeAt(AI::NodeType type, const std::string& op, const ImVec2& canvasPos) {
        const std::string name = op.empty() ? AI::ToString(type) : op;
        const uint32_t id = asset_.AddNode(type, name, canvasPos.x - 60.0f, canvasPos.y - 20.0f);
        if (!op.empty()) {
            if (AI::BTNode* n = asset_.FindNode(id)) n->op = op;
        }
        SelectOnly(id);
        dirty_ = true;
    }

    // 右クリック (空き) のメニュー : ツリーのノード / 値のノード
    void BehaviorTreeEditorWindow::DrawAddNodeMenu() {
        ImGui::TextDisabled("Add Node");
        ImGui::Separator();
        for (AI::NodeType t : kTreeTypes) {
            if (ImGui::MenuItem(AI::ToString(t))) AddNodeAt(t, "", contextPos_);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", TreeTypeHelp(t));
        }
        ImGui::Separator();
        ImGui::TextDisabled("Values (値)");
        if (ImGui::MenuItem("Constant")) AddNodeAt(AI::NodeType::Constant, "", contextPos_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("決まった値 (数・真偽・ベクトル・文字列)");
        if (ImGui::BeginMenu("GetObject")) {
            for (const auto& o : AI::ObjectModes()) {
                if (ImGui::MenuItem(o.name)) AddNodeAt(AI::NodeType::GetGameObject, o.name, contextPos_);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", o.description);
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("GetField")) AddNodeAt(AI::NodeType::GetField, "", contextPos_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("オブジェクトのコンポーネントの値 (Transform.position / Health.hp など)");
        if (ImGui::MenuItem("GetVariable")) AddNodeAt(AI::NodeType::GetVariable, "", contextPos_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("AI の変数 (SetVariable / スクリプトで入れた物、intent / time / difficulty)");
        struct Group { const char* label; AI::NodeType type; };
        const Group groups[] = { { "Math", AI::NodeType::Math }, { "Compare", AI::NodeType::Compare },
                                 { "Logic", AI::NodeType::Logic }, { "Random", AI::NodeType::Random } };
        for (const auto& g : groups) {
            if (ImGui::BeginMenu(g.label)) {
                for (const auto& o : *AI::OpsOf(g.type)) {
                    if (ImGui::MenuItem(o.name)) AddNodeAt(g.type, o.name, contextPos_);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", o.description);
                }
                ImGui::EndMenu();
            }
        }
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

    void BehaviorTreeEditorWindow::DrawDataLink(ImDrawList* dl, const AI::BTDataLink& l) {
        ImVec2 p[4];
        if (!DataLinkPoints(l, p)) return;
        const bool selected = (l.id == selectedDataLink_);
        const ImU32 col = selected ? IM_COL32(255, 240, 160, 255) : IM_COL32(235, 195, 80, 170);
        dl->AddBezierCubic(p[0], p[1], p[2], p[3], col, (selected ? 2.5f : 1.6f) * zoom_);
    }

    void BehaviorTreeEditorWindow::DrawNode(ImDrawList* dl, const AI::BTNode& n) {
        ImVec2 mn, mx;
        NodeRect(n, mn, mx);
        const bool isValue = AI::IsValueNode(n.type);
        const float rounding = (isValue ? 9.0f : 6.0f) * zoom_;
        const bool selected = (n.id == selectedNode_) || IsSelected(n.id);
        const auto& trace = ShownTrace();
        const bool traced = std::find(trace.begin(), trace.end(), n.id) != trace.end();
        const auto* errors = ShownErrors();
        const bool hasError = errors && errors->count(n.id);

        dl->AddRectFilled(mn, mx, isValue ? IM_COL32(32, 34, 40, 250) : IM_COL32(38, 38, 46, 255), rounding);
        dl->AddRectFilled(mn, ImVec2(mx.x, mn.y + kHeaderH * zoom_), NodeColor(n.type), rounding, ImDrawFlags_RoundCornersTop);
        ImU32 border = IM_COL32(95, 95, 110, 255);
        if (traced) border = IM_COL32(80, 220, 120, 255);
        if (hasError) border = IM_COL32(255, 90, 90, 255);
        if (selected) border = IM_COL32(255, 200, 60, 255);
        dl->AddRect(mn, mx, border, rounding, 0, (selected || traced || hasError) ? 2.5f : 1.0f);

        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize() * zoom_;
        const float pad = 10.0f * zoom_;
        dl->PushClipRect(mn, mx, true);

        if (isValue) {
            // 見出し : 名前 (決まった名前のままなら種類と op)。2 行目 : 中身
            const bool defaultName = n.name.empty() || n.name == n.op || n.name == AI::ToString(n.type);
            const std::string title = defaultName ? std::string(AI::ToString(n.type)) + "  " + n.op : n.name;
            dl->AddText(font, fs, ImVec2(mn.x + pad, mn.y + 3.0f * zoom_), IM_COL32(255, 255, 255, 255), Shorten(title, 28).c_str());
            dl->AddText(font, fs * 0.85f, ImVec2(mn.x + pad, mn.y + (kHeaderH + 3.0f) * zoom_), IM_COL32(170, 200, 210, 255),
                Shorten(NodeSummary(n), 30).c_str());
        } else {
            dl->AddText(font, fs, ImVec2(mn.x + pad, mn.y + 3.0f * zoom_), IM_COL32(255, 255, 255, 255), AI::ToString(n.type));
            dl->AddText(font, fs, ImVec2(mn.x + pad, mn.y + (kHeaderH + 3.0f) * zoom_), IM_COL32(235, 235, 240, 255), n.name.c_str());
            const std::string summary = NodeSummary(n);
            const bool warn = summary.find("missing") != std::string::npos;
            dl->AddText(font, fs * 0.85f, ImVec2(mn.x + pad, mn.y + (kHeaderH + 20.0f) * zoom_),
                warn ? IM_COL32(255, 110, 110, 255) : IM_COL32(150, 150, 165, 255), summary.c_str());
        }

        // 入力ピンの行 : 名前と、つながっていなければ書いた値
        const auto ports = asset_.InputPorts(n);
        for (size_t i = 0; i < ports.size(); ++i) {
            const ImVec2 pin = PortPin(n, i);
            const bool connected = asset_.DataLinkTo(n.id, ports[i].key) != nullptr;
            std::string text = ports[i].label;
            if (!connected) {
                auto it = n.literals.find(ports[i].key);
                if (it != n.literals.end() && !it->second.IsNone()) {
                    text += " = " + it->second.ToString();
                } else if (ports[i].key.rfind("w:", 0) == 0) {
                    const auto linkId = static_cast<uint32_t>(std::strtoul(ports[i].key.c_str() + 2, nullptr, 10));
                    if (const AI::BTLink* l = asset_.FindLink(linkId)) {
                        char w[32];
                        std::snprintf(w, sizeof(w), " = %g", l->weight);
                        text += w;
                    }
                }
            }
            dl->AddText(font, fs * 0.85f, ImVec2(pin.x + pad, pin.y - fs * 0.45f),
                connected ? IM_COL32(240, 215, 140, 255) : IM_COL32(150, 150, 160, 255), Shorten(text, 30).c_str());
        }

        // 値のノード : 最後に計算した値
        if (isValue) {
            const std::string value = ValueText(n.id);
            const float y = mn.y + (NodeBaseHeight(n) + kPortH * static_cast<float>(ports.size()) + 1.0f) * zoom_;
            const std::string shown = value.empty() ? std::string("= ?") : Shorten("= " + value, 30);
            dl->AddText(font, fs * 0.85f, ImVec2(mn.x + pad, y),
                value.empty() ? IM_COL32(110, 110, 120, 255) : IM_COL32(150, 235, 160, 255), shown.c_str());
        }
        dl->PopClipRect();

        // ピン: ツリーの入力(白) / 出力(青)、値の出力(黄)、値の入力(黄の小さい丸。つながっていなければ中抜き)
        if (AI::HasInput(n.type))  dl->AddCircleFilled(InPin(n), kPinR * zoom_, IM_COL32(215, 215, 225, 255));
        if (AI::HasOutput(n.type)) dl->AddCircleFilled(OutPin(n), kPinR * zoom_, IM_COL32(110, 190, 255, 255));
        if (isValue) dl->AddCircleFilled(ValueOutPin(n), kPinR * zoom_, kDataColor);
        for (size_t i = 0; i < ports.size(); ++i) {
            const ImVec2 pin = PortPin(n, i);
            if (asset_.DataLinkTo(n.id, ports[i].key)) dl->AddCircleFilled(pin, kPortR * zoom_, kDataColor);
            else dl->AddCircle(pin, kPortR * zoom_, kDataColor, 0, 1.5f * zoom_);
        }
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
            zoom_ = (std::max)(0.3f, (std::min)(2.0f, zoom_ * (io.MouseWheel > 0.0f ? 1.1f : 1.0f / 1.1f)));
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

        // ---------------- 左クリック ----------------
        //   ツリーの出力ピン → 接続開始 / 値の出力ピン → 値の接続開始 / つながった入力ピン → つなぎ直し
        //   ノード → 選択とドラッグ (Ctrl : 選ぶ / 外す) / リンク → 選択
        //   空き → ドラッグで四角の範囲選択   Shift + クリック → 範囲の角を止める (次のクリックまでを選ぶ)
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt) {
            uint32_t portNode = 0;
            std::string portKey;
            ImVec2 rangeMin, rangeMax;
            const bool anchor = range_.HasAnchor();
            if (!anchor && HitOutputPin(mouse) != 0) {
                const uint32_t pin = HitOutputPin(mouse);
                linking_ = true;
                linkFrom_ = pin;
                SelectOnly(pin);
            } else if (!anchor && HitValueOutPin(mouse) != 0) {
                const uint32_t vpin = HitValueOutPin(mouse);
                dataLinking_ = true;
                dataFrom_ = vpin;
                SelectOnly(vpin);
            } else if (!anchor && HitInputPort(mouse, portNode, portKey) && asset_.DataLinkTo(portNode, portKey)) {
                // つながっている入力ピン : 外して、元のノードからドラッグしている状態にする
                const AI::BTDataLink* d = asset_.DataLinkTo(portNode, portKey);
                dataLinking_ = true;
                dataFrom_ = d->from;
                asset_.RemoveDataLink(d->id);
                dirty_ = true;
                ClearSelection();
            } else if (io.KeyShift || anchor) {
                // 範囲の角 : 1 回目は止めるだけ、2 回目でその四角のノードを選ぶ (Ctrl も押していれば足す)
                if (range_.Click(ToCanvas(mouse), rangeMin, rangeMax)) SelectInRect(rangeMin, rangeMax, io.KeyCtrl);
            } else if (const uint32_t node = HitNode(mouse)) {
                if (io.KeyCtrl) {
                    if (IsSelected(node)) selection_.erase(std::find(selection_.begin(), selection_.end(), node));
                    else selection_.push_back(node);
                    selectedNode_ = selection_.size() == 1 ? selection_.front() : (IsSelected(node) ? node : 0);
                    selectedLink_ = selectedDataLink_ = 0;
                } else {
                    if (!IsSelected(node)) SelectOnly(node);
                    else { selectedNode_ = node; selectedLink_ = selectedDataLink_ = 0; }
                    draggingNode_ = node;
                    const AI::BTNode* n = asset_.FindNode(node);
                    const ImVec2 c = ToCanvas(mouse);
                    dragOffset_ = ImVec2(c.x - n->x, c.y - n->y);
                    dragOrigins_.clear();
                    for (uint32_t id : selection_) {
                        const AI::BTNode* sn = asset_.FindNode(id);
                        dragOrigins_.push_back(sn ? ImVec2(sn->x, sn->y) : ImVec2(0, 0));
                    }
                }
            } else if (const uint32_t link = HitLink(mouse)) {
                selection_.clear();
                selectedLink_ = link;
                selectedNode_ = selectedDataLink_ = 0;
            } else if (const uint32_t dlink = HitDataLink(mouse)) {
                selection_.clear();
                selectedDataLink_ = dlink;
                selectedNode_ = selectedLink_ = 0;
            } else {
                if (!io.KeyCtrl) ClearSelection();
                range_.BeginDrag(ToCanvas(mouse));
            }
        }

        // ---------------- 四角の範囲選択 (ドラッグを離したとき) ----------------
        {
            ImVec2 rangeMin, rangeMax;
            if (range_.UpdateDrag(ToCanvas(mouse), rangeMin, rangeMax)) SelectInRect(rangeMin, rangeMax, io.KeyCtrl);
        }

        // ---------------- ノードのドラッグ移動 (選んでいる物をまとめて) ----------------
        if (draggingNode_ != 0) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const auto it = std::find(selection_.begin(), selection_.end(), draggingNode_);
                if (asset_.FindNode(draggingNode_) && it != selection_.end() && dragOrigins_.size() == selection_.size()) {
                    const ImVec2 origin = dragOrigins_[static_cast<size_t>(it - selection_.begin())];
                    const ImVec2 c = ToCanvas(mouse);
                    float nx = c.x - dragOffset_.x;
                    float ny = c.y - dragOffset_.y;
                    if (io.KeyCtrl) {                                   // Ctrl: 20 単位のグリッドにスナップ
                        nx = std::round(nx / 20.0f) * 20.0f;
                        ny = std::round(ny / 20.0f) * 20.0f;
                    }
                    const float dx = nx - origin.x, dy = ny - origin.y;
                    for (size_t i = 0; i < selection_.size(); ++i) {
                        AI::BTNode* n = asset_.FindNode(selection_[i]);
                        if (!n) continue;
                        const float x = dragOrigins_[i].x + dx, y = dragOrigins_[i].y + dy;
                        if (x != n->x || y != n->y) { n->x = x; n->y = y; dirty_ = true; }
                    }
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

        // ---------------- 値の接続の確定(値の出力から、離した位置の入力ピンへ) ----------------
        if (dataLinking_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            uint32_t portNode = 0;
            std::string portKey;
            if (HitInputPort(mouse, portNode, portKey)) {
                if (asset_.ConnectData(dataFrom_, portNode, portKey)) dirty_ = true;
            } else if (const uint32_t node = HitNode(mouse)) {
                // ノードの上で離したら、最初の空いている入力ピンへ
                if (const AI::BTNode* n = asset_.FindNode(node)) {
                    for (const auto& p : asset_.InputPorts(*n)) {
                        if (!asset_.DataLinkTo(node, p.key) && asset_.ConnectData(dataFrom_, node, p.key)) { dirty_ = true; break; }
                    }
                }
            }
            dataLinking_ = false;
            dataFrom_ = 0;
        }

        // ---------------- 右クリックメニュー ----------------
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
            contextPos_ = ToCanvas(mouse);
            contextNode_ = HitNode(mouse);
            contextLink_ = contextNode_ ? 0 : HitLink(mouse);
            const uint32_t contextData = (contextNode_ || contextLink_) ? 0 : HitDataLink(mouse);
            selectedDataLink_ = 0;
            if (contextNode_) { if (!IsSelected(contextNode_)) SelectOnly(contextNode_); }
            else if (contextLink_) { selection_.clear(); selectedLink_ = contextLink_; selectedNode_ = 0; }
            else if (contextData) { selection_.clear(); selectedDataLink_ = contextData; selectedNode_ = selectedLink_ = 0; }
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

        for (const auto& l : asset_.dataLinks) DrawDataLink(dl, l);
        for (const auto& l : asset_.links) DrawLink(dl, l);
        for (const auto& n : asset_.nodes) DrawNode(dl, n);
        range_.Draw(dl, [this](const ImVec2& p) { return ToScreen(p); }, ToCanvas(mouse));

        // 接続中は、出力ピンからマウスまで仮の線を引く
        if (linking_) {
            if (const AI::BTNode* from = asset_.FindNode(linkFrom_)) {
                const ImVec2 a = OutPin(*from);
                const float d = (std::max)(50.0f * zoom_, std::fabs(mouse.x - a.x) * 0.5f);
                dl->AddBezierCubic(a, ImVec2(a.x + d, a.y), ImVec2(mouse.x - d, mouse.y), mouse,
                    IM_COL32(255, 200, 60, 255), 2.5f * zoom_);
            }
        }
        if (dataLinking_) {
            if (const AI::BTNode* from = asset_.FindNode(dataFrom_)) {
                const ImVec2 a = ValueOutPin(*from);
                const float d = (std::max)(40.0f * zoom_, std::fabs(mouse.x - a.x) * 0.5f);
                dl->AddBezierCubic(a, ImVec2(a.x + d, a.y), ImVec2(mouse.x - d, mouse.y), mouse, kDataColor, 2.0f * zoom_);
            }
        }

        // 操作ヒント
        dl->AddText(ImVec2(canvasMin_.x + 8.0f, canvasMax_.y - 20.0f), IM_COL32(150, 150, 165, 180),
            "Right-click: add   Blue -> white pin: tree   Yellow -> yellow: value   Drag / Shift+click: select range   Ctrl+Z/Y: undo/redo   Ctrl+C/V: copy/paste   MMB / Alt+drag: pan");
        if (LiveAgent()) {
            dl->AddText(ImVec2(canvasMin_.x + 8.0f, canvasMin_.y + 6.0f), IM_COL32(120, 230, 140, 230), "LIVE");
        }
        dl->PopClipRect();

        // ---------------- ポップアップの中身 ----------------
        if (ImGui::BeginPopup("##btContext")) {
            if (contextNode_ != 0) {
                const AI::BTNode* n = asset_.FindNode(contextNode_);
                if (n && n->type != AI::NodeType::Root && ImGui::MenuItem("Copy", "Ctrl+C")) CopySelection();
                if (n && n->type != AI::NodeType::Root && ImGui::MenuItem(selection_.size() > 1 ? "Delete Selected" : "Delete Node", "Delete")) DeleteSelection();
                if (n && AI::HasInput(n->type) && ImGui::MenuItem("Disconnect From Parent")) {
                    if (const AI::BTLink* p = asset_.ParentLink(contextNode_)) { asset_.RemoveLink(p->id); dirty_ = true; }
                }
                if (n && ImGui::MenuItem("Disconnect Values")) {
                    const uint32_t id = contextNode_;
                    asset_.dataLinks.erase(std::remove_if(asset_.dataLinks.begin(), asset_.dataLinks.end(),
                        [id](const AI::BTDataLink& l) { return l.to == id || l.from == id; }), asset_.dataLinks.end());
                    dirty_ = true;
                }
            } else if (contextLink_ != 0) {
                if (ImGui::MenuItem("Delete Link")) DeleteSelection();
            } else if (selectedDataLink_ != 0) {
                if (ImGui::MenuItem("Delete Value Link")) DeleteSelection();
            } else {
                if (!Clipboard().nodes.empty() && ImGui::MenuItem("Paste", "Ctrl+V")) PasteClipboard();
                DrawAddNodeMenu();
            }
            ImGui::EndPopup();
        }
    }

} // namespace EGGEngine

#endif
