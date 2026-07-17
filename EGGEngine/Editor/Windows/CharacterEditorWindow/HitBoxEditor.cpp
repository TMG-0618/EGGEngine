#include "HitBoxEditor.h"
#include "externals/ImGuizmo/ImGuizmo.h"
#include<algorithm>
#include"CharacterDataUtility.h"

void HitBoxEditor::Draw(
    CharacterData& character,
    int& selectedActionIndex,
    int& currentPreviewFrame)
{

    currentPreviewFrame_ = currentPreviewFrame;

    if (selectedActionIndex < 0 ||
        selectedActionIndex >= (int)character.actions.size())
    {
        ImGui::Text("アクションを選択してください");
        return;
    }

    ActionData& action = character.actions[selectedActionIndex];

    ImVec2 avail = ImGui::GetContentRegionAvail();
    avail.y *= 0.6f;

    ImGui::BeginChild("PreviewCanvas", avail, true);

    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();

    DrawHitboxPreviewPanel(
        action,
        canvasPos,
        canvasSize);

    ImGui::EndChild();

    ImGui::Separator();

    std::vector<HitboxTimelineTrack> tracks;

    CreateTimelineTracks(
        action,
        tracks);

    timelineEditor_.Draw(
        tracks,
        currentPreviewFrame);
}

namespace
{
    bool HitTestBox(const ImVec2& mouse, const ImVec2& rMin, const ImVec2& rMax)
    {
        return mouse.x >= rMin.x && mouse.x <= rMax.x &&
            mouse.y >= rMin.y && mouse.y <= rMax.y;
    }
}

void HitBoxEditor::DrawHitboxPreviewPanel(
    ActionData& action,
    ImVec2 canvasPos,
    ImVec2 canvasSize)
{

    if (action.bodyKeyframes.empty())
        action.bodyKeyframes.push_back(MakeDefaultBodyKeyframe());

    HitboxRect& bodyBox = GetCurrentKeyframe(action.bodyKeyframes, currentPreviewFrame_)->box;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 origin = canvasPos;
    ImVec2 size = canvasSize;

    dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(40, 40, 40, 255));

    // 本体の位置 = キャンバス中央 + bodyBox.x/y（bodyBox.x/yが「キャラクターの実際の座標」に相当）
    ImVec2 charOriginLocal(size.x * 0.5f - bodyBox.w * 0.5f + bodyBox.x,
        size.y * 0.5f - bodyBox.h * 0.5f + bodyBox.y);

    ImVec2 charOrigin(origin.x + charOriginLocal.x,
        origin.y + charOriginLocal.y);

    // ---- 本体描画（選択中は色を変える） ----
    bool bodySelected = IsSelected(BoxRef{ BoxKind::Body, 0 });
    ImU32 bodyCol = bodySelected ? IM_COL32(80, 255, 80, 160) : IM_COL32(0, 200, 0, 100);
    ImVec2 bodyMin = charOrigin;
    ImVec2 bodyMax = ImVec2(charOrigin.x + bodyBox.w, charOrigin.y + bodyBox.h);
    dl->AddRectFilled(bodyMin, bodyMax, bodyCol);

    if (action.projectile.enabled)
    {
        HitboxRect& box = action.projectile.box;

        ImVec2 pMin(
            charOrigin.x + box.x,
            charOrigin.y + box.y);

        ImVec2 pMax(
            pMin.x + box.w,
            pMin.y + box.h);

        bool selected = IsSelected({ BoxKind::Projectile, 0 });

        ImU32 col = selected
            ? IM_COL32(255, 255, 0, 180)
            : IM_COL32(255, 255, 0, 120);

        dl->AddRectFilled(pMin, pMax, col);
    }

    // ---- ボタン類 ----
    ImGui::SetCursorScreenPos(ImVec2(origin.x + 4, origin.y + size.y - 28));
    if (ImGui::Button("攻撃側ヒットボックス追加"))
    {
        PushUndo(action);
        action.attackBoxKeyframes.push_back({MakeDefaultAttackKeyframe()});
    }
    ImGui::SameLine();
    if (ImGui::Button("やられ側ヒットボックス追加"))
    {
        PushUndo(action);
        action.hurtBoxKeyframes.push_back({MakeDefaultHurtKeyframe()});
    }
    ImGui::SameLine();
    if (ImGui::Button("弾発射追加"))
    {
        PushUndo(action);
        action.projectile.enabled = true;
    }

    ImGuiIO& io = ImGui::GetIO();
    bool gizmoBusy = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    bool clickedNow = ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    bool canSelect = !gizmoBusy && clickedNow;
    ImVec2 mousePos = ImGui::GetMousePos();

    // クリックした瞬間、選択中ボックスの「内側」を押したかどうかを先に調べておく
    // (複数選択のドラッグ開始判定に使う。ギズモが単独選択時に処理を奪うのでその場合はここに来ない)
    bool clickedInsideSelection = false;
    if (clickedNow && !gizmoBusy && selectedBoxes_.size() > 1)
    {
        for (auto& ref : selectedBoxes_)
        {
            HitboxRect* b = GetBoxPtr(action, ref);
            if (!b) continue;
            ImVec2 rMin, rMax;
            if (ref.kind == BoxKind::Body)
            {
                rMin = charOrigin; rMax = ImVec2(charOrigin.x + b->w, charOrigin.y + b->h);
            } else
            {
                rMin = ImVec2(charOrigin.x + b->x, charOrigin.y + b->y);
                rMax = ImVec2(rMin.x + b->w, rMin.y + b->h);
            }
            if (HitTestBox(mousePos, rMin, rMax)) { clickedInsideSelection = true; break; }
        }
    }


    bool hitSomething = false;

    // ---- 攻撃側ヒットボックス描画・選択（複数選択時はここではドラッグ開始のみ判定） ----
    int attackIdx = 0;
    for (auto& kfs : action.attackBoxKeyframes)
    {
        if (kfs.empty()) { attackIdx++; continue; }
        auto& box = GetCurrentKeyframe(kfs, currentPreviewFrame_)->box;

        BoxRef ref{ BoxKind::Attack, attackIdx };
        bool isSelected = IsSelected(ref);
        ImU32 col = isSelected ? IM_COL32(255, 80, 80, 180) : IM_COL32(255, 0, 0, 120);

        ImVec2 rMin(charOrigin.x + box.x, charOrigin.y + box.y);
        ImVec2 rMax(charOrigin.x + box.x + box.w, charOrigin.y + box.y + box.h);
        dl->AddRectFilled(rMin, rMax, col);

        if (canSelect &&
            !clickedInsideSelection &&
            HitTestBox(mousePos, rMin, rMax))
        {
            ToggleSelect(ref, io.KeyCtrl);
            hitSomething = true;
        }

        attackIdx++;
    }

    if (action.projectile.enabled)
    {
        HitboxRect& box = action.projectile.box;

        ImVec2 rMin(
            charOrigin.x + box.x,
            charOrigin.y + box.y);

        ImVec2 rMax(
            rMin.x + box.w,
            rMin.y + box.h);

        if (canSelect &&
            !clickedInsideSelection &&
            !hitSomething &&
            HitTestBox(mousePos, rMin, rMax))
        {
            ToggleSelect({ BoxKind::Projectile, 0 }, io.KeyCtrl);
            hitSomething = true;
        }
    }


    // ---- やられ側ヒットボックス描画・選択 ----
    int hurtIdx = 0;
    for (auto& kfs : action.hurtBoxKeyframes)
    {
        if (kfs.empty()) { hurtIdx++; continue; }
        auto& box = GetCurrentKeyframe(kfs, currentPreviewFrame_)->box;

        BoxRef ref{ BoxKind::Hurt, hurtIdx };
        bool isSelected = IsSelected(ref);
        ImU32 col = isSelected ? IM_COL32(80, 160, 255, 180) : IM_COL32(0, 100, 255, 120);

        ImVec2 rMin(charOrigin.x + box.x, charOrigin.y + box.y);
        ImVec2 rMax(charOrigin.x + box.x + box.w, charOrigin.y + box.y + box.h);
        dl->AddRectFilled(rMin, rMax, col);

        if (canSelect &&
            !clickedInsideSelection &&
            !hitSomething &&
            HitTestBox(mousePos, rMin, rMax))
        {
            ToggleSelect(ref, io.KeyCtrl);
            hitSomething = true;
        }

        hurtIdx++;
    }

    // ---- 本体のクリック選択（他のボックスより手前判定にしたくないので最後に判定） ----
    if (canSelect &&
        !clickedInsideSelection &&
        !hitSomething &&
        HitTestBox(mousePos, bodyMin, bodyMax))
    {
        ToggleSelect(BoxRef{ BoxKind::Body,0 }, io.KeyCtrl);
    }

    // ---- 弾パラメータ調整UI ----
    if (action.projectile.enabled)
    {
        ImGui::Text("弾速: %.1f", action.projectile.speed);
        ImGui::SliderFloat("弾速##proj", &action.projectile.speed, 0.0f, 50.0f);
        ImGui::SliderFloat2("射出位置(オフセット)##proj", &action.projectile.box.x, -100.0f, 100.0f);
        ImGui::SliderFloat2("サイズ##proj", &action.projectile.box.w, 1.0f, 100.0f);
        ImGui::SliderInt("弾強度##proj", &action.projectile.strength, 0, 10);
        ImGui::SliderInt("ヒット回数##proj", &action.projectile.hitCount, 1, 10);
    }

    HandleCopyPaste(action);

    // Ctrl + Z
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z))
    {
        Undo(action);
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y))
    {
        Redo(action);
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Delete))
    {
        PushUndo(action);
        DeleteSelectedBoxes(action);
    }

    // ---- 選択数に応じて操作方法を分岐 ----
    if (selectedBoxes_.size() == 1)
    {
        // 単一選択：ImGuizmoで移動+リサイズ（本体は移動のみ）
        HitboxRect* selectedBox = GetBoxPtr(action, selectedBoxes_[0]);
        if (selectedBox != nullptr)
        {
            ImGuizmo::SetDrawlist(dl);
            ImGuizmo::SetRect(origin.x, origin.y, size.x, size.y);
            ImGuizmo::SetOrthographic(true);

            float view[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
            float proj[16] = {
                2.0f / size.x, 0, 0, 0,
                0, -2.0f / size.y, 0, 0,
                0, 0, 1, 0,
                -1, 1, 0, 1
            };

            HitboxRect& box = *selectedBox;
            bool isBody = (selectedBoxes_[0].kind == BoxKind::Body);

            // 本体は「charOriginLocalそのもの」が座標なので中心計算が少し違う
            float centerX, centerY;
            if (isBody)
            {
                centerX = charOriginLocal.x + box.w * 0.5f;
                centerY = charOriginLocal.y + box.h * 0.5f;
            } else
            {
                centerX = charOriginLocal.x + box.x + box.w * 0.5f;
                centerY = charOriginLocal.y + box.y + box.h * 0.5f;
            }

            float model[16] = {
                box.w * 0.5f, 0,            0, 0,
                0,            box.h * 0.5f, 0, 0,
                0,            0,            1, 0,
                centerX,      centerY,      0, 1
            };

            ImGuizmo::OPERATION op = isBody
                ? ImGuizmo::TRANSLATE
                : (ImGuizmo::OPERATION)(ImGuizmo::TRANSLATE | ImGuizmo::SCALE_X | ImGuizmo::SCALE_Y);

            bool usingNow = ImGuizmo::IsUsing();

            if (usingNow && !wasUsingLastFrame_)
            {
                PushUndo(action);
            }

            wasUsingLastFrame_ = usingNow;

            ImGuizmo::Manipulate(view, proj, op, ImGuizmo::LOCAL, model);

            box.w = model[0] * 2.0f;
            box.h = model[5] * 2.0f;

            if (isBody)
            {
                // 本体の場合、model[12]/[13]は「charOriginLocal + w/2」なので、
                // bodyBox.x/y = キャンバス中央からのオフセットとして書き戻す
                box.x = (model[12] - box.w * 0.5f) - (size.x * 0.5f - box.w * 0.5f);
                box.y = (model[13] - box.h * 0.5f) - (size.y * 0.5f - box.h * 0.5f);
            } else
            {
                box.x = model[12] - charOriginLocal.x - box.w * 0.5f;
                box.y = model[13] - charOriginLocal.y - box.h * 0.5f;
            }

            box.w = std::max(box.w, 4.0f);
            box.h = std::max(box.h, 4.0f);

            box.w = std::max(box.w, 4.0f);
            box.h = std::max(box.h, 4.0f);
        }
    } else if (selectedBoxes_.size() > 1)
    {
        // 複数選択：ImGuizmoは使わず、ドラッグ開始判定した時だけ全選択物を同じ量だけ動かす
        if (clickedInsideSelection)
            multiDragActive_ = true;

        if (multiDragActive_)
        {
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            {
                ImVec2 delta = io.MouseDelta;
                if (delta.x != 0.0f || delta.y != 0.0f)
                {
                    for (auto& ref : selectedBoxes_)
                    {
                        // 本体を複数選択に含めると、本体が動くことで判定側も
                        // charOrigin経由で二重に動いてしまうため、本体は同時移動の対象外にする
                        if (ref.kind == BoxKind::Body) continue;

                        HitboxRect* b = GetBoxPtr(action, ref);
                        if (!b) continue;
                        b->x += delta.x;
                        b->y += delta.y;
                    }
                }
            }

            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
                multiDragActive_ = false;
        }
    }

    // 何もない場所をクリックしたら選択解除
    if (canSelect && !clickedInsideSelection &&
        !HitTestBox(mousePos, bodyMin, bodyMax))
    {
        bool hitAny = false;
        // (すでに上のループでヒットしていればToggleSelectが呼ばれているので、
        //  ここに来た時点でどこにも当たっていなければ選択解除)
        // 簡易的に：selectedBoxes_を変更した形跡がなければ空クリックとみなす
        // より厳密にやるならヒット有無をフラグで持ち回すのが安全です
    }
}

void HitBoxEditor::DrawKeyframeTimeline(ActionData& action, int& currentPreviewFrame)
{
    // ここに ImSequencer (ImGuizmo同梱) を使ったタイムラインを実装する想定
    ImGui::Text("キーフレームタイムライン (現在フレーム: %d)", currentPreviewFrame);
    ImGui::SliderInt("フレーム位置", &currentPreviewFrame, 0, 60);
}

HitboxRect* HitBoxEditor::GetBoxPtr(
    ActionData& action,
    const BoxRef& ref)
{
    switch (ref.kind)
    {
    case BoxKind::Body:
    {
        HitboxKeyframe* key =
            GetCurrentKeyframe(action.bodyKeyframes, currentPreviewFrame_);

        return key ? &key->box : nullptr;
    }

    case BoxKind::Attack:
    {
        if (ref.index < 0 ||
            ref.index >= (int)action.attackBoxKeyframes.size())
            return nullptr;

        HitboxKeyframe* key =
            GetCurrentKeyframe(
                action.attackBoxKeyframes[ref.index],
                currentPreviewFrame_);

        return key ? &key->box : nullptr;
    }

    case BoxKind::Hurt:
    {
        if (ref.index < 0 ||
            ref.index >= (int)action.hurtBoxKeyframes.size())
            return nullptr;

        HitboxKeyframe* key =
            GetCurrentKeyframe(
                action.hurtBoxKeyframes[ref.index],
                currentPreviewFrame_);

        return key ? &key->box : nullptr;
    }

    case BoxKind::Projectile:
        return action.projectile.enabled
            ? &action.projectile.box
            : nullptr;
    }

    return nullptr;
}

bool HitBoxEditor::IsSelected(const BoxRef& ref) const
{
    for (auto& s : selectedBoxes_)
        if (s == ref) return true;
    return false;
}

void HitBoxEditor::ToggleSelect(const BoxRef& ref, bool additive)
{
    if (!additive)
    {
        // Ctrlを押していない通常クリック：単一選択に切り替え
        selectedBoxes_.clear();
        selectedBoxes_.push_back(ref);
        return;
    }

    // Ctrl+クリック：追加/解除トグル
    auto it = std::find(selectedBoxes_.begin(), selectedBoxes_.end(), ref);
    if (it != selectedBoxes_.end())
        selectedBoxes_.erase(it);
    else
        selectedBoxes_.push_back(ref);
}

void HitBoxEditor::HandleCopyPaste(ActionData& action)
{
    ImGuiIO& io = ImGui::GetIO();

    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
        return;

    // Ctrl+C：選択中の攻撃/やられ判定をコピー（本体はコピー対象外）
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C))
    {
        clipboard_.clear();
        for (auto& ref : selectedBoxes_)
        {
            if (ref.kind == BoxKind::Body) continue;
            HitboxRect* box = GetBoxPtr(action, ref);
            if (box) clipboard_.push_back({ ref.kind, *box });
        }
    }

    // Ctrl+V：コピーした分を少しオフセットして貼り付け、貼り付けたものを選択状態にする
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V) && !clipboard_.empty())
    {
        selectedBoxes_.clear();
        for (auto& [kind, box] : clipboard_)
        {
            HitboxRect newBox = box;
            newBox.x += 20.0f;
            newBox.y += 20.0f;

            if (kind == BoxKind::Attack)
            {
                action.attackBoxKeyframes.push_back({ MakeDefaultAttackKeyframe()});
                selectedBoxes_.push_back({ BoxKind::Attack, (int)action.attackBoxKeyframes.size() - 1 });
            } else if (kind == BoxKind::Hurt)
            {
                action.hurtBoxKeyframes.push_back({ MakeDefaultHurtKeyframe()});
                selectedBoxes_.push_back({ BoxKind::Hurt, (int)action.hurtBoxKeyframes.size() - 1 });
            }
        }
    }
}

void HitBoxEditor::DeleteSelectedBoxes(ActionData& action)
{
    for (auto& ref : selectedBoxes_)
    {
        switch (ref.kind)
        {
        case BoxKind::Attack:
            if (ref.index >= 0 &&
                ref.index < (int)action.attackBoxKeyframes.size())
            {
                action.attackBoxKeyframes.erase(
                    action.attackBoxKeyframes.begin() + ref.index);
            }
            break;

        case BoxKind::Hurt:
            if (ref.index >= 0 &&
                ref.index < (int)action.hurtBoxKeyframes.size())
            {
                action.hurtBoxKeyframes.erase(
                    action.hurtBoxKeyframes.begin() + ref.index);
            }
            break;

        case BoxKind::Projectile:
            action.projectile.enabled = false;
            action.projectile.box = HitboxRect{};
            action.projectile.speed = 10.0f;
            action.projectile.strength = 1;
            action.projectile.hitCount = 1;
            break;

        case BoxKind::Body:
        default:
            // 本体は削除不可
            break;
        }
    }

    selectedBoxes_.clear();
}

void HitBoxEditor::PushUndo(const ActionData& action)
{
    undoStack_.push_back({ action });

    if (undoStack_.size() > kMaxUndoCount)
    {
        undoStack_.erase(undoStack_.begin());
    }

    redoStack_.clear();
}

void HitBoxEditor::Undo(ActionData& action)
{
    if (undoStack_.empty())
        return;

    redoStack_.push_back({ action });

    action = undoStack_.back().action;

    undoStack_.pop_back();

    selectedBoxes_.clear();
}

void HitBoxEditor::Redo(ActionData& action)
{
    if (redoStack_.empty())
        return;

    undoStack_.push_back({ action });

    action = redoStack_.back().action;

    redoStack_.pop_back();

    selectedBoxes_.clear();
}

HitboxKeyframe* HitBoxEditor::GetCurrentKeyframe(
    std::vector<HitboxKeyframe>& keyframes,
    int frame)
{
    if (keyframes.empty())
    {
        return nullptr;
    }

    HitboxKeyframe* result = &keyframes.front();

    for (auto& keyframe : keyframes)
    {
        if (keyframe.timeline.frame <= frame)
        {
            result = &keyframe;
        } else
        {
            // frame順に並んでいる前提なので、
            // これ以降は見る必要がない
            break;
        }
    }

    return result;
}

HitboxKeyframe* HitBoxEditor::GetOrCreateKeyframe(
    std::vector<HitboxKeyframe>& keyframes,
    int frame)
{
    // 同じフレームが存在するなら返す
    for (auto& key : keyframes)
    {
        if (key.timeline.frame == frame)
            return &key;
    }

    // 一番近いキーをコピー
    HitboxKeyframe base = *GetCurrentKeyframe(keyframes, frame);

    base.timeline.frame = frame;

    keyframes.push_back(base);

    std::sort(
        keyframes.begin(),
        keyframes.end(),
        [](const HitboxKeyframe& a,
            const HitboxKeyframe& b)
        {
            return a.timeline.frame < b.timeline.frame;
        });

    // 作ったキーを返す
    for (auto& key : keyframes)
    {
        if (key.timeline.frame == frame)
            return &key;
    }

    return nullptr;
}

void HitBoxEditor::CreateTimelineTracks(
    ActionData& action,
    std::vector<HitboxTimelineTrack>& tracks)
{
    tracks.clear();

    //--------------------------
    // Body
    //--------------------------

    if (IsSelected({ BoxKind::Body, 0 }))
    {
        HitboxTimelineTrack body;

        body.track.type = TimelineTrackType::Hitbox;
        body.track.name = "Body";

        body.source = &action.bodyKeyframes;

        for (auto& key : action.bodyKeyframes)
        {
            body.track.keys.push_back(&key.timeline);
        }

        tracks.push_back(body);
    }

    //--------------------------
    // Attack
    //--------------------------

    for (size_t i = 0; i < action.attackBoxKeyframes.size(); i++)
    {

        BoxRef ref{ BoxKind::Attack, (int)i };

        if (!IsSelected(ref))
            continue;

        HitboxTimelineTrack attack;

        attack.track.type = TimelineTrackType::Hitbox;
        attack.track.name = "Attack " + std::to_string(i);

        attack.source =
            &action.attackBoxKeyframes[i];

        for (auto& key : action.attackBoxKeyframes[i])
        {
            attack.track.keys.push_back(
                &key.timeline);
        }

        tracks.push_back(attack);
    }

    //--------------------------
    // Hurt
    //--------------------------

    for (size_t i = 0; i < action.hurtBoxKeyframes.size(); i++)
    {

        BoxRef ref{ BoxKind::Hurt, (int)i };

        if (!IsSelected(ref))
            continue;

        HitboxTimelineTrack hurt;

        hurt.track.type = TimelineTrackType::Hitbox;
        hurt.track.name = "Hurt " + std::to_string(i);

        hurt.source = &action.hurtBoxKeyframes[i];

        for (auto& key : action.hurtBoxKeyframes[i])
        {
            hurt.track.keys.push_back(&key.timeline);
        }

        tracks.push_back(hurt);
    }
}