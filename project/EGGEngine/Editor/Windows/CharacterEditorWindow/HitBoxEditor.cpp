#include "HitBoxEditor.h"
#ifdef EGG_EDITOR
#include "externals/ImGuizmo/ImGuizmo.h"
#include "externals/imgui/imgui.h"
#include "EditorImageCache.h"
#include<algorithm>
#include"CharacterDataUtility.h"

void HitBoxEditor::Draw(
    CharacterData& character,
    int& selectedActionIndex,
    int& currentPreviewFrame)
{
    currentPreviewFrame_ = currentPreviewFrame;

    if (selectedActionIndex < 0 || selectedActionIndex >= (int)character.actions.size())
    {
        ImGui::Text("アクションを選択してください");
        lastActionIndex_ = -1;
        return;
    }

    if (selectedActionIndex != lastActionIndex_)
    {
        selectedBoxes_.clear();
        undoStack_.clear();
        redoStack_.clear();
        multiDragActive_ = false;
        wasUsingLastFrame_ = false;
        lastActionIndex_ = selectedActionIndex;
    }

    ActionData& action = character.actions[selectedActionIndex];

    ImVec2 avail = ImGui::GetContentRegionAvail();

    constexpr float kCanvasHeight = 300.0f; // ← 割合ではなく固定値にする
    ImVec2 canvasSize(avail.x, kCanvasHeight);

    ImGui::BeginChild("PreviewCanvas", canvasSize, true);
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 innerCanvasSize = ImGui::GetContentRegionAvail();
    DrawHitboxPreviewPanel(character, action, canvasPos, canvasSize);
    ImGui::EndChild();

    // ImGui::Separator();
    DrawBoxNumericEditor(action);

    // ---- ボタン類をキャンバスの外、通常のレイアウトに移動 ----
    DrawBodyPartControls(action);

    if (ImGui::Button("攻撃側ヒットボックス追加"))
    {
        PushUndo(action);
        action.attackBoxKeyframes.push_back(MakeDefaultAttackEntry(currentPreviewFrame_));
    }
    ImGui::SameLine();
    if (ImGui::Button("やられ側ヒットボックス追加"))
    {
        PushUndo(action);
        action.hurtBoxKeyframes.push_back(MakeDefaultHurtEntry(currentPreviewFrame_));
    }
    ImGui::SameLine();
    if (ImGui::Button("Bodyパーツをやられ判定にコピー"))
    {
        PushUndo(action);
        for (auto& part : action.bodyParts)
        {
            HitboxEntry copy = part.entry;
            action.hurtBoxKeyframes.push_back(copy);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("弾発射追加"))
    {
        PushUndo(action);
        action.projectile.enabled = true;
    }

    DrawProjectileControls(action);

    ImGui::Separator();
    // ---- フレームデータ編集（変更なし） ----
    ImGui::Text("フレームデータ");
    ImGui::SetNextItemWidth(80);
    ImGui::DragInt("発生##startup", &action.startupFrames, 1.0f, 1, 300);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::DragInt("持続##active", &action.activeFrames, 1.0f, 1, 300);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::DragInt("後隙##recovery", &action.recoveryFrames, 1.0f, 0, 300);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::DragInt("ダメージ##damage", &action.damage, 1.0f, 0, 999);

    action.startupFrames = std::max(action.startupFrames, 1);
    action.activeFrames = std::max(action.activeFrames, 1);
    action.recoveryFrames = std::max(action.recoveryFrames, 0);

    int totalFrames = action.startupFrames + action.activeFrames + action.recoveryFrames;
    ImGui::Text("全体フレーム: %d  (発生4F目= frame index %d)", totalFrames, action.startupFrames);

    if (ImGui::Button("選択中の攻撃判定にフレームデータを反映"))
    {
        if (selectedBoxes_.size() == 1 && selectedBoxes_[0].kind == BoxKind::Attack)
        {
            HitboxEntry* entry = GetEntry(action, selectedBoxes_[0]);
            if (entry)
            {
                PushUndo(action);
                entry->startFrame = action.startupFrames;
                entry->endFrame = action.startupFrames + action.activeFrames - 1;
            }
        }
    }

    if (selectedBoxes_.size() == 1)
    {
        HitboxEntry* selectedEntry = GetEntry(action, selectedBoxes_[0]); // Body/Projectileはnullptr

        if (selectedEntry)
        {
            ImGui::Separator();
            ImGui::Text("選択中判定の存在期間");
            ImGui::SetNextItemWidth(80);
            if (ImGui::DragInt("出現フレーム##entryStart", &selectedEntry->startFrame, 1.0f, 0, 300))
            {
                if (selectedEntry->endFrame < selectedEntry->startFrame)
                    selectedEntry->endFrame = selectedEntry->startFrame;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80);
            if (ImGui::DragInt("消滅フレーム##entryEnd", &selectedEntry->endFrame, 1.0f, 0, 300))
            {
                if (selectedEntry->startFrame > selectedEntry->endFrame)
                    selectedEntry->startFrame = selectedEntry->endFrame;
            }
            ImGui::Text("持続: %dフレーム", selectedEntry->endFrame - selectedEntry->startFrame + 1);
        }
    }
    // ---- ここまで新規追加 ----

    ImGui::Separator();

    std::vector<HitboxTimelineTrack> tracks;
    CreateTimelineTracks(action, tracks);

    timelineEditor_.Draw(
        tracks,
        currentPreviewFrame,
        action.startupFrames,
        action.activeFrames,
        action.recoveryFrames);
}


namespace
{
    bool HitTestBox(const ImVec2& mouse, const ImVec2& rMin, const ImVec2& rMax)
    {
        return mouse.x >= rMin.x && mouse.x <= rMax.x &&
            mouse.y >= rMin.y && mouse.y <= rMax.y;
    }

    constexpr float kRootHandleRadius = 8.0f;
}

void HitBoxEditor::DrawHitboxPreviewPanel(
    CharacterData& character,
    ActionData& action,
    ImVec2 canvasPos,
    ImVec2 canvasSize)
{

    if (action.rootKeyframes.empty())
        action.rootKeyframes.push_back(MakeDefaultRootKeyframe());

    if (action.bodyParts.empty())
        action.bodyParts = MakeDefaultBodyParts();

    HitboxRect& rootBox = GetCurrentKeyframe(action.rootKeyframes, currentPreviewFrame_)->box;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 origin = canvasPos;
    ImVec2 size = canvasSize;

    dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(40, 40, 40, 255));

    ImVec2 charOriginLocal(size.x * 0.5f + rootBox.x, size.y * 0.5f + rootBox.y);
    ImVec2 charOrigin(origin.x + charOriginLocal.x, origin.y + charOriginLocal.y);

    if (!character.referenceImagePath.empty())
    {
        ImTextureID texId = EditorImageCache::GetOrLoad(character.referenceImagePath);
        if (texId != 0)
        {
            float imgW = character.referenceImageWidth;
            float imgH = character.referenceImageHeight;

            ImVec2 imgCenter(
                charOrigin.x + character.referenceImageOffsetX,
                charOrigin.y + character.referenceImageOffsetY);

            ImVec2 imgMin(imgCenter.x - imgW * 0.5f, imgCenter.y - imgH * 0.5f);
            ImVec2 imgMax(imgCenter.x + imgW * 0.5f, imgCenter.y + imgH * 0.5f);

            dl->AddImage(texId, imgMin, imgMax);
        }
    }

    // ---- ルートは小さいクロスマーカーとして描画（もう大きい緑矩形ではない） ----
    bool rootSelected = IsSelected(BoxRef{ BoxKind::Body, 0 });
    ImU32 rootCol = rootSelected ? IM_COL32(255, 255, 0, 255) : IM_COL32(200, 200, 200, 200);
    dl->AddLine(ImVec2(charOrigin.x - kRootHandleRadius, charOrigin.y),
        ImVec2(charOrigin.x + kRootHandleRadius, charOrigin.y), rootCol, 2.0f);
    dl->AddLine(ImVec2(charOrigin.x, charOrigin.y - kRootHandleRadius),
        ImVec2(charOrigin.x, charOrigin.y + kRootHandleRadius), rootCol, 2.0f);

    // ← ここに追加：以後この関数内で使い回す当たり判定用の矩形
    ImVec2 bodyMin(charOrigin.x - kRootHandleRadius, charOrigin.y - kRootHandleRadius);
    ImVec2 bodyMax(charOrigin.x + kRootHandleRadius, charOrigin.y + kRootHandleRadius);

    // ---- ボディパーツ描画（頭・胴・脚など、複数） ----
    int bodyPartDrawIdx = 0;
    for (auto& part : action.bodyParts)
    {
        BoxRef ref{ BoxKind::BodyPart, bodyPartDrawIdx };

        HitboxRect box;
        if (!TryGetDisplayBox(action, ref, currentPreviewFrame_, box))
        {
            bodyPartDrawIdx++;
            continue;
        }

        bool isSelected = IsSelected(ref);
        ImU32 col = isSelected ? IM_COL32(80, 255, 80, 170) : IM_COL32(0, 200, 0, 100);

        ImVec2 rMin(charOrigin.x + box.x, charOrigin.y + box.y);
        ImVec2 rMax(charOrigin.x + box.x + box.w, charOrigin.y + box.y + box.h);
        dl->AddRectFilled(rMin, rMax, col);
        dl->AddRect(rMin, rMax, IM_COL32(0, 255, 0, 200));

        bodyPartDrawIdx++;
    }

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

    ImGuiIO& io = ImGui::GetIO();
    bool gizmoBusy = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    bool clickedNow = ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    bool canSelect = !gizmoBusy && clickedNow;
    ImVec2 mousePos = ImGui::GetMousePos();

    // クリックした瞬間、選択中ボックスの「内側」を押したかどうかを先に調べておく
    bool clickedInsideSelection = false;
    if (clickedNow && !gizmoBusy && selectedBoxes_.size() > 1)
    {
        for (auto& ref : selectedBoxes_)
        {
            HitboxRect b; // ← ポインタではなく値として持つ（未初期化ポインタのバグを避ける）
            if (!TryGetDisplayBox(action, ref, currentPreviewFrame_, b)) continue;

            ImVec2 rMin, rMax;
            if (ref.kind == BoxKind::Body)
            {
                rMin = ImVec2(charOrigin.x - kRootHandleRadius, charOrigin.y - kRootHandleRadius);
                rMax = ImVec2(charOrigin.x + kRootHandleRadius, charOrigin.y + kRootHandleRadius);
            } else
            {
                rMin = ImVec2(charOrigin.x + b.x, charOrigin.y + b.y);
                rMax = ImVec2(rMin.x + b.w, rMin.y + b.h);
            }
            if (HitTestBox(mousePos, rMin, rMax)) { clickedInsideSelection = true; break; }
        }
    }


    bool hitSomething = false;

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

    // ---- クリック選択判定：ボディパーツ用のループ ----
    int partIdx = 0;
    for (auto& part : action.bodyParts)
    {
        BoxRef ref{ BoxKind::BodyPart, partIdx };

        HitboxRect box;
        if (!TryGetDisplayBox(action, ref, currentPreviewFrame_, box))
        {
            partIdx++;
            continue;
        }

        ImVec2 rMin(charOrigin.x + box.x, charOrigin.y + box.y);
        ImVec2 rMax(charOrigin.x + box.x + box.w, charOrigin.y + box.y + box.h);

        if (canSelect && !clickedInsideSelection && !hitSomething && HitTestBox(mousePos, rMin, rMax))
        {
            ToggleSelect(ref, io.KeyCtrl);
            hitSomething = true;
        }
        partIdx++;
    }

    // ---- 攻撃側ヒットボックス描画・選択 ----
    int attackIdx = 0;
    for (auto& entry : action.attackBoxKeyframes)
    {
        BoxRef ref{ BoxKind::Attack, attackIdx };

        HitboxRect box;
        if (!TryGetDisplayBox(action, ref, currentPreviewFrame_, box))
        {
            attackIdx++;
            continue;
        }

        bool isSelected = IsSelected(ref);
        ImU32 col = isSelected ? IM_COL32(255, 80, 80, 180) : IM_COL32(255, 0, 0, 120);

        ImVec2 rMin(charOrigin.x + box.x, charOrigin.y + box.y);
        ImVec2 rMax(charOrigin.x + box.x + box.w, charOrigin.y + box.y + box.h);
        dl->AddRectFilled(rMin, rMax, col);

        if (canSelect && !clickedInsideSelection && HitTestBox(mousePos, rMin, rMax))
        {
            ToggleSelect(ref, io.KeyCtrl);
            hitSomething = true;
        }

        attackIdx++;
    }


    // ---- やられ側ヒットボックス描画・選択 ----
    int hurtIdx = 0;
    for (auto& entry : action.hurtBoxKeyframes)
    {
        BoxRef ref{ BoxKind::Hurt, hurtIdx };

        HitboxRect box;
        if (!TryGetDisplayBox(action, ref, currentPreviewFrame_, box))
        {
            hurtIdx++;
            continue;
        }

        bool isSelected = IsSelected(ref);
        ImU32 col = isSelected ? IM_COL32(80, 160, 255, 180) : IM_COL32(0, 100, 255, 120);

        ImVec2 rMin(charOrigin.x + box.x, charOrigin.y + box.y);
        ImVec2 rMax(charOrigin.x + box.x + box.w, charOrigin.y + box.y + box.h);
        dl->AddRectFilled(rMin, rMax, col);

        if (canSelect && !clickedInsideSelection && !hitSomething && HitTestBox(mousePos, rMin, rMax))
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

    HandleCopyPaste(action);

    // Ctrl + Z
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z) && !ImGuizmo::IsUsing())
    {
        Undo(action);
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y) && !ImGuizmo::IsUsing())
    {
        Redo(action);
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Delete) && !ImGuizmo::IsUsing())
    {
        PushUndo(action);
        DeleteSelectedBoxes(action);
    }

    // ---- 選択数に応じて操作方法を分岐 ----
    if (selectedBoxes_.size() == 1)
    {
        BoxRef ref = selectedBoxes_[0];

        HitboxRect box;
        bool hasBox = TryGetDisplayBox(action, ref, currentPreviewFrame_, box);

        if (hasBox)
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

            bool isRoot = (ref.kind == BoxKind::Body);

            ImGuizmo::OPERATION op = isRoot
                ? ImGuizmo::TRANSLATE
                : (ImGuizmo::OPERATION)(ImGuizmo::TRANSLATE | ImGuizmo::SCALE_X | ImGuizmo::SCALE_Y);

            float centerX, centerY;
            if (isRoot)
            {
                centerX = charOriginLocal.x;
                centerY = charOriginLocal.y;
            } else
            {
                centerX = charOriginLocal.x + box.x + box.w * 0.5f;
                centerY = charOriginLocal.y + box.y + box.h * 0.5f;
            }

            float halfW = isRoot ? 10.0f : box.w * 0.5f;
            float halfH = isRoot ? 10.0f : box.h * 0.5f;

            float model[16] = {
                halfW, 0,    0, 0,
                0,     halfH,0, 0,
                0,     0,    1, 0,
                centerX, centerY, 0, 1
            };

            // ---- Shiftキー押下中はグリッドスナップを有効にする ----
            bool snapEnabled = ImGui::GetIO().KeyShift;
            float snapValues[3] = { kGridSnapSize, kGridSnapSize, kGridSnapSize };

            bool manipulated = ImGuizmo::Manipulate(
                view, proj, op, ImGuizmo::LOCAL, model,
                nullptr,
                snapEnabled ? snapValues : nullptr); // ← 追加

            if (manipulated)
            {
                if (!wasUsingLastFrame_)
                    PushUndo(action);

                HitboxRect* editBox = GetOrCreateBoxPtr(action, ref);
                if (editBox)
                {
                    if (isRoot)
                    {
                        editBox->x = model[12] - charOriginLocal.x;
                        editBox->y = model[13] - charOriginLocal.y;
                    } else
                    {
                        editBox->w = model[0] * 2.0f;
                        editBox->h = model[5] * 2.0f;
                        editBox->x = model[12] - charOriginLocal.x - editBox->w * 0.5f;
                        editBox->y = model[13] - charOriginLocal.y - editBox->h * 0.5f;
                        editBox->w = std::max(editBox->w, 4.0f);
                        editBox->h = std::max(editBox->h, 4.0f);
                    }
                }
            }

            wasUsingLastFrame_ = ImGuizmo::IsUsing();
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
                        if (ref.kind == BoxKind::Body) continue;

                        HitboxRect* b = GetOrCreateBoxPtr(action, ref); // ← GetBoxPtrから変更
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
    if (canSelect && !hitSomething)
    {
        selectedBoxes_.clear();
    }
}

void HitBoxEditor::DrawKeyframeTimeline(ActionData& action, int& currentPreviewFrame)
{
    // ここに ImSequencer (ImGuizmo同梱) を使ったタイムラインを実装する想定
    ImGui::Text("キーフレームタイムライン (現在フレーム: %d)", currentPreviewFrame);
    ImGui::SliderInt("フレーム位置", &currentPreviewFrame, 0, 60);
}

// HitBoxEditor.cpp に追加
void HitBoxEditor::DrawProjectileControls(ActionData& action)
{
    if (!action.projectile.enabled)
        return;

    ImGui::Separator();
    ImGui::Text("弾パラメータ");
    ImGui::SetNextItemWidth(80);
    ImGui::SliderFloat("弾速##proj", &action.projectile.speed, 0.0f, 50.0f);
    ImGui::SetNextItemWidth(80);
    ImGui::SliderFloat2("射出位置(オフセット)##proj", &action.projectile.box.x, -100.0f, 100.0f);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::SliderFloat2("サイズ##proj", &action.projectile.box.w, 1.0f, 100.0f);
    ImGui::SetNextItemWidth(80);
    ImGui::SliderInt("弾強度##proj", &action.projectile.strength, 0, 10);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::SliderInt("ヒット回数##proj", &action.projectile.hitCount, 1, 10);
}

bool HitBoxEditor::TryGetDisplayBox(ActionData& action, const BoxRef& ref, int frame, HitboxRect& outBox)
{
    switch (ref.kind)
    {
    case BoxKind::Body:
        outBox = EvaluateHitboxKeyframes(action.rootKeyframes, frame);
        return true;

    case BoxKind::BodyPart:
        if (ref.index < 0 || ref.index >= (int)action.bodyParts.size()) return false;
        if (!IsHitboxActiveAtFrame(action.bodyParts[ref.index].entry, frame)) return false;
        outBox = EvaluateHitboxKeyframes(action.bodyParts[ref.index].entry.keyframes, frame);
        return true;

    case BoxKind::Attack:
        if (ref.index < 0 || ref.index >= (int)action.attackBoxKeyframes.size()) return false;
        if (!IsHitboxActiveAtFrame(action.attackBoxKeyframes[ref.index], frame)) return false;
        outBox = EvaluateHitboxKeyframes(action.attackBoxKeyframes[ref.index].keyframes, frame);
        return true;

    case BoxKind::Hurt:
        if (ref.index < 0 || ref.index >= (int)action.hurtBoxKeyframes.size()) return false;
        if (!IsHitboxActiveAtFrame(action.hurtBoxKeyframes[ref.index], frame)) return false;
        outBox = EvaluateHitboxKeyframes(action.hurtBoxKeyframes[ref.index].keyframes, frame);
        return true;

    case BoxKind::Projectile:
        if (!action.projectile.enabled) return false;
        outBox = action.projectile.box;
        return true;
    }
    return false;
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
            HitboxRect box;
            if (TryGetDisplayBox(action, ref, currentPreviewFrame_, box))
                clipboard_.push_back({ ref.kind, box });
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
                HitboxEntry entry = MakeDefaultAttackEntry(currentPreviewFrame_); // ← 変更
                entry.keyframes.front().box = newBox; // コピーした位置で上書き
                action.attackBoxKeyframes.push_back(entry);
                selectedBoxes_.push_back({ BoxKind::Attack, (int)action.attackBoxKeyframes.size() - 1 });
            } else if (kind == BoxKind::Hurt)
            {
                HitboxEntry entry = MakeDefaultHurtEntry(currentPreviewFrame_); // ← 変更
                entry.keyframes.front().box = newBox;
                action.hurtBoxKeyframes.push_back(entry);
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

        case BoxKind::BodyPart:
            if (ref.index >= 0 && ref.index < (int)action.bodyParts.size())
                action.bodyParts.erase(action.bodyParts.begin() + ref.index);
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

void HitBoxEditor::CreateTimelineTracks(ActionData& action, std::vector<HitboxTimelineTrack>& tracks)
{
    tracks.clear();

    // Body（変更なし）
    if (IsSelected({ BoxKind::Body, 0 }))
    {
        HitboxTimelineTrack body;
        body.track.type = TimelineTrackType::Hitbox;
        body.track.name = "Body";
        body.source = &action.rootKeyframes;
        for (auto& key : action.rootKeyframes)
            body.track.keys.push_back(&key.timeline);
        tracks.push_back(body);
    }

    for (size_t i = 0; i < action.bodyParts.size(); i++) {

        BoxRef ref{ BoxKind::BodyPart, (int)i };
        if (!IsSelected(ref))continue;

        HitboxTimelineTrack part;
        part.track.type = TimelineTrackType::Hitbox;
        part.track.name = action.bodyParts[i].name;
        part.source = &action.bodyParts[i].entry.keyframes;

        for (auto& key : action.bodyParts[i].entry.keyframes)  part.track.keys.push_back(&key.timeline);

        tracks.push_back(part);

    }

    // Attack
    for (size_t i = 0; i < action.attackBoxKeyframes.size(); i++)
    {
        BoxRef ref{ BoxKind::Attack, (int)i };
        if (!IsSelected(ref)) continue;

        HitboxTimelineTrack attack;
        attack.track.type = TimelineTrackType::Hitbox;
        attack.track.name = "Attack " + std::to_string(i);
        attack.source = &action.attackBoxKeyframes[i].keyframes; // ← .keyframes追加

        for (auto& key : action.attackBoxKeyframes[i].keyframes) // ← .keyframes追加
            attack.track.keys.push_back(&key.timeline);

        tracks.push_back(attack);
    }

    // Hurt
    for (size_t i = 0; i < action.hurtBoxKeyframes.size(); i++)
    {
        BoxRef ref{ BoxKind::Hurt, (int)i };
        if (!IsSelected(ref)) continue;

        HitboxTimelineTrack hurt;
        hurt.track.type = TimelineTrackType::Hitbox;
        hurt.track.name = "Hurt " + std::to_string(i);
        hurt.source = &action.hurtBoxKeyframes[i].keyframes; // ← .keyframes追加

        for (auto& key : action.hurtBoxKeyframes[i].keyframes) // ← .keyframes追加
            hurt.track.keys.push_back(&key.timeline);

        tracks.push_back(hurt);
    }
}

HitboxEntry* HitBoxEditor::GetEntry(ActionData& action, const BoxRef& ref)
{
    switch (ref.kind)
    {
    case BoxKind::BodyPart:
        if (ref.index < 0 || ref.index >= (int)action.bodyParts.size()) return nullptr;
        return &action.bodyParts[ref.index].entry;

    case BoxKind::Attack:
        if (ref.index < 0 || ref.index >= (int)action.attackBoxKeyframes.size()) return nullptr;
        return &action.attackBoxKeyframes[ref.index];

    case BoxKind::Hurt:
        if (ref.index < 0 || ref.index >= (int)action.hurtBoxKeyframes.size()) return nullptr;
        return &action.hurtBoxKeyframes[ref.index];

    default:
        return nullptr;
    }
}

void HitBoxEditor::DrawBodyPartControls(ActionData& action)
{
    static char newPartName[32] = "NewPart";
    ImGui::SetNextItemWidth(120);
    ImGui::InputText("##partname", newPartName, IM_ARRAYSIZE(newPartName));
    ImGui::SameLine();
    if (ImGui::Button("Bodyパーツ追加(常時)"))
    {
        PushUndo(action);
        action.bodyParts.push_back(MakeBodyPart(newPartName, HitboxRect{ 50, 0, 50, 50 }));
    }

    ImGui::SameLine();

    if (ImGui::Button("Bodyパーツ追加(このフレームのみ)")) {

        PushUndo(action);

        NamedHitboxEntry part;
        part.name = newPartName;
        part.entry.keyframes.push_back(MakeKeyframe(currentPreviewFrame_, HitboxRect(60, 60, 80, 30)));
        part.entry.startFrame = currentPreviewFrame_;
        part.entry.endFrame = currentPreviewFrame_ + 5;


        action.bodyParts.push_back(part);

    }

    ImGui::SameLine();
    if (ImGui::Button("ヒットボックスリセット(現フレームを通常姿勢に戻す)")) // ← 新規
    {
        ResetBodyPartsToDefault(action);
    }

}

// HitBoxEditor.cpp に追加
HitboxRect* HitBoxEditor::GetOrCreateBoxPtr(ActionData& action, const BoxRef& ref)
{
    switch (ref.kind)
    {
    case BoxKind::Body:
        return &GetOrCreateKeyframe(action.rootKeyframes, currentPreviewFrame_)->box;

    case BoxKind::BodyPart:
        if (ref.index < 0 || ref.index >= (int)action.bodyParts.size()) return nullptr;
        return &GetOrCreateKeyframe(action.bodyParts[ref.index].entry.keyframes, currentPreviewFrame_)->box;

    case BoxKind::Attack:
        if (ref.index < 0 || ref.index >= (int)action.attackBoxKeyframes.size()) return nullptr;
        return &GetOrCreateKeyframe(action.attackBoxKeyframes[ref.index].keyframes, currentPreviewFrame_)->box;

    case BoxKind::Hurt:
        if (ref.index < 0 || ref.index >= (int)action.hurtBoxKeyframes.size()) return nullptr;
        return &GetOrCreateKeyframe(action.hurtBoxKeyframes[ref.index].keyframes, currentPreviewFrame_)->box;

    case BoxKind::Projectile:
        return action.projectile.enabled ? &action.projectile.box : nullptr;
    }
    return nullptr;
}

// HitBoxEditor.cpp に追加
void HitBoxEditor::ResetBodyPartsToDefault(ActionData& action)
{
    PushUndo(action);

    std::vector<NamedHitboxEntry> defaults = MakeDefaultBodyPartsForStance(action.stance);

    for (auto& def : defaults)
    {
        NamedHitboxEntry* target = nullptr;
        for (auto& part : action.bodyParts)
        {
            if (part.name == def.name) { target = &part; break; }
        }

        if (!target)
        {
            action.bodyParts.push_back(def);
            target = &action.bodyParts.back();
        }

        if (!def.entry.keyframes.empty())
        {
            HitboxKeyframe* kf = GetOrCreateKeyframe(target->entry.keyframes, currentPreviewFrame_);
            if (kf)
                kf->box = def.entry.keyframes.front().box;
        }
    }
}

void HitBoxEditor::DrawBoxNumericEditor(ActionData& action)
{
    if (selectedBoxes_.size() != 1)
        return;

    BoxRef ref = selectedBoxes_[0];
    bool isRoot = (ref.kind == BoxKind::Body);

    // ---- 表示用：補間済みの値を読むだけ。キーフレームは作らない ----
    HitboxRect box;
    if (!TryGetDisplayBox(action, ref, currentPreviewFrame_, box))
        return;

    ImGui::Text("数値入力で編集");

    float x = box.x, y = box.y, w = box.w, h = box.h;

    ImGui::SetNextItemWidth(80);
    ImGui::DragFloat("X##boxNumX", &x, 1.0f);
    bool xEdited = ImGui::IsItemDeactivatedAfterEdit(); // ドラッグ/入力が終わった瞬間だけtrue

    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::DragFloat("Y##boxNumY", &y, 1.0f);
    bool yEdited = ImGui::IsItemDeactivatedAfterEdit();

    bool wEdited = false, hEdited = false;
    if (!isRoot)
    {
        ImGui::SetNextItemWidth(80);
        ImGui::DragFloat("W##boxNumW", &w, 1.0f, 4.0f, 2000.0f);
        wEdited = ImGui::IsItemDeactivatedAfterEdit();

        ImGui::SameLine();
        ImGui::SetNextItemWidth(80);
        ImGui::DragFloat("H##boxNumH", &h, 1.0f, 4.0f, 2000.0f);
        hEdited = ImGui::IsItemDeactivatedAfterEdit();
    }

    // ---- 実際に確定編集された時だけ、キーフレームを取得/作成して書き込む ----
    if (xEdited || yEdited || wEdited || hEdited)
    {
        PushUndo(action);

        HitboxRect* editBox = GetOrCreateBoxPtr(action, ref); // ← ここで初めて呼ぶ
        if (editBox)
        {
            editBox->x = x;
            editBox->y = y;
            if (!isRoot)
            {
                editBox->w = std::max(w, 4.0f);
                editBox->h = std::max(h, 4.0f);
            }
        }
    }
}

#endif