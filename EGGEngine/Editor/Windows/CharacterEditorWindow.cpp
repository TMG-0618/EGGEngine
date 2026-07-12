// CharacterEditorWindow.cpp
#include "CharacterEditorWindow.h"
#include "externals/imgui/imgui.h"
#include "externals/ImGuizmo/ImGuizmo.h"

namespace EGGEngine
{
    void CharacterEditorWindow::Draw()
    {
        ImGui::Begin("格ゲーキャラメーカー");

        if (!creationStarted_)
        {
            DrawStartButton();
        } else
        {
            ImGui::BeginChild("ActionList", ImVec2(220, 0), true);
            DrawActionList();
            ImGui::EndChild();

            ImGui::SameLine();

            ImVec2 avail = ImGui::GetContentRegionAvail();
            avail.y *= 0.6f; // 下半分をタイムラインに空ける

            ImGui::BeginChild("PreviewCanvas", avail, true);

            ImVec2 canvasPos = ImGui::GetCursorScreenPos();
            ImVec2 canvasSize = ImGui::GetContentRegionAvail();

            DrawHitboxPreviewPanel(canvasPos, canvasSize); // ← ここで座標を渡す

            ImGui::EndChild(); // ← ギズモ処理を含めて全部終わってからEndChild

            ImGui::Separator();
            DrawKeyframeTimeline();
        }

        ImGui::End();
    }

    void CharacterEditorWindow::DrawStartButton()
    {
        if (ImGui::Button("製作開始"))
        {
            creationStarted_ = true;

            const char* defaultButtons[] = { "P", "K", "S", "HS", "D" };
            for (auto& b : defaultButtons)
            {
                ActionData a;
                a.bodyKeyframes.push_back({ 0, HitboxRect{0, 0, 100, 200} });
                a.name = b;
                a.isDefaultButton = true;
                actions_.push_back(a);
            }
            selectedActionIndex_ = 0;
        }
    }

    void CharacterEditorWindow::DrawActionList()
    {
        for (int i = 0; i < (int)actions_.size(); i++)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(actions_[i].name.c_str(), selectedActionIndex_ == i))
                selectedActionIndex_ = i;
            ImGui::PopID();
        }

        ImGui::Separator();

        if (ImGui::Button("コマンド追加", ImVec2(-1, 0)))
            ImGui::OpenPopup("CommandAddPopup");

        DrawCommandAddPopup();
    }

    void CharacterEditorWindow::DrawCommandAddPopup()
    {
        if (ImGui::BeginPopup("CommandAddPopup"))
        {
            static int patternIdx = 0;
            static int buttonMask = 0;
            const char* patterns[] = { "通常", "波動(↓↘→)", "竜巻(↓↙←)", "昇竜(→↓↘)", "溜め←→", "溜め↓↑" };

            ImGui::Combo("方向入力パターン", &patternIdx, patterns, IM_ARRAYSIZE(patterns));

            ImGui::CheckboxFlags("P", &buttonMask, 1 << 0);
            ImGui::SameLine();
            ImGui::CheckboxFlags("K", &buttonMask, 1 << 1);
            ImGui::SameLine();
            ImGui::CheckboxFlags("S", &buttonMask, 1 << 2);
            ImGui::SameLine();
            ImGui::CheckboxFlags("HS", &buttonMask, 1 << 3);

            if (ImGui::Button("追加"))
            {
                PushUndo();
                ActionData a;
                a.name = std::string(patterns[patternIdx]) + "_技" + std::to_string(actions_.size());
                a.pattern = static_cast<ActionData::InputPattern>(patternIdx);
                a.buttonMask = buttonMask;
                a.bodyKeyframes.push_back({ 0, HitboxRect{0, 0, 100, 200} });
                actions_.push_back(a);
                selectedActionIndex_ = (int)actions_.size() - 1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    namespace
    {
        bool HitTestBox(const ImVec2& mouse, const ImVec2& rMin, const ImVec2& rMax)
        {
            return mouse.x >= rMin.x && mouse.x <= rMax.x &&
                mouse.y >= rMin.y && mouse.y <= rMax.y;
        }
    }

    void CharacterEditorWindow::DrawHitboxPreviewPanel(ImVec2 canvasPos, ImVec2 canvasSize)
    {
        if (selectedActionIndex_ < 0) return;
        ActionData& action = actions_[selectedActionIndex_];

        if (action.bodyKeyframes.empty())
            action.bodyKeyframes.push_back({ 0, HitboxRect{0, 0, 100, 200} });

        HitboxRect& bodyBox = action.bodyKeyframes.front().box;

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
            PushUndo();
            action.attackBoxKeyframes.push_back({ HitboxKeyframe{0, HitboxRect{}} });
        }
        ImGui::SameLine();
        if (ImGui::Button("やられ側ヒットボックス追加"))
        {
            PushUndo();
            action.hurtBoxKeyframes.push_back({ HitboxKeyframe{0, HitboxRect{0,0,bodyBox.w,bodyBox.h}} });
        }
        ImGui::SameLine();
        if (ImGui::Button("弾発射追加"))
        {
            PushUndo();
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
            auto& box = kfs.front().box;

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
            auto& box = kfs.front().box;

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
            Undo();
        }

        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y))
        {
            Redo();
        }

        if (ImGui::IsKeyPressed(ImGuiKey_Delete))
        {
            PushUndo();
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
                    PushUndo();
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


    HitboxRect* CharacterEditorWindow::GetBoxPtr(ActionData& action, const BoxRef& ref)
    {
        switch (ref.kind)
        {
        case BoxKind::Body:
            if (action.bodyKeyframes.empty())
                return nullptr;
            return &action.bodyKeyframes.front().box;

        case BoxKind::Attack:
            if (ref.index < 0 || ref.index >= (int)action.attackBoxKeyframes.size())
                return nullptr;
            if (action.attackBoxKeyframes[ref.index].empty())
                return nullptr;
            return &action.attackBoxKeyframes[ref.index].front().box;

        case BoxKind::Hurt:
            if (ref.index < 0 || ref.index >= (int)action.hurtBoxKeyframes.size())
                return nullptr;
            if (action.hurtBoxKeyframes[ref.index].empty())
                return nullptr;
            return &action.hurtBoxKeyframes[ref.index].front().box;

        case BoxKind::Projectile:
            if (!action.projectile.enabled)
                return nullptr;
            return &action.projectile.box;
        }

        return nullptr;
    }

    bool CharacterEditorWindow::IsSelected(const BoxRef& ref) const
    {
        for (auto& s : selectedBoxes_)
            if (s == ref) return true;
        return false;
    }

    void CharacterEditorWindow::ToggleSelect(const BoxRef& ref, bool additive)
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

    void CharacterEditorWindow::HandleCopyPaste(ActionData& action)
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
                    action.attackBoxKeyframes.push_back({ HitboxKeyframe{0, newBox} });
                    selectedBoxes_.push_back({ BoxKind::Attack, (int)action.attackBoxKeyframes.size() - 1 });
                } else if (kind == BoxKind::Hurt)
                {
                    action.hurtBoxKeyframes.push_back({ HitboxKeyframe{0, newBox} });
                    selectedBoxes_.push_back({ BoxKind::Hurt, (int)action.hurtBoxKeyframes.size() - 1 });
                }
            }
        }
    }

    void CharacterEditorWindow::DrawKeyframeTimeline()
    {
        // ここに ImSequencer (ImGuizmo同梱) を使ったタイムラインを実装する想定
        ImGui::Text("キーフレームタイムライン (現在フレーム: %d)", currentPreviewFrame_);
        ImGui::SliderInt("フレーム位置", &currentPreviewFrame_, 0, 60);
    }

    void CharacterEditorWindow::DeleteSelectedBoxes(ActionData& action)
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


    void CharacterEditorWindow::PushUndo()
    {
        UndoState state;
        state.actions = actions_;

        undoStack_.push_back(state);

        if (undoStack_.size() > kMaxUndoCount)
        {
            undoStack_.erase(undoStack_.begin());
        }

        redoStack_.clear();
    }

    void CharacterEditorWindow::Undo()
    {
        if (undoStack_.empty())
        {
            return;
        }

        redoStack_.push_back({ actions_ });

        actions_ = undoStack_.back().actions;
        undoStack_.pop_back();

        selectedBoxes_.clear();

        if (selectedActionIndex_ >= (int)actions_.size())
        {
            selectedActionIndex_ = (int)actions_.size() - 1;
        }
    }

    void CharacterEditorWindow::Redo()
    {
        if (redoStack_.empty())
            return;

        undoStack_.push_back({ actions_ });

        actions_ = redoStack_.back().actions;
        redoStack_.pop_back();

        selectedBoxes_.clear();

        if (selectedActionIndex_ >= (int)actions_.size())
            selectedActionIndex_ = (int)actions_.size() - 1;
    }
}