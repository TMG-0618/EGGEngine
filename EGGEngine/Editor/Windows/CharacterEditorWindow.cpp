// CharacterEditorWindow.cpp
#include "CharacterEditorWindow.h"
#include "externals/imgui/imgui.h"
#include "externals/ImGuizmo/ImGuizmo.h"
#include <fstream>
#include <externals/nlohmann/json.hpp>
#include <filesystem>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace EGGEngine
{
    void CharacterEditorWindow::Draw()
    {
        ImGui::Begin("格ゲーキャラメーカー");

        if (!creationStarted_)
        {
            DrawStartMenu();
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

    void CharacterEditorWindow::DrawStartMenu()
    {
        if (characterFiles_.empty())
        {
            RefreshCharacterList();
        }

        ImGui::Text("格ゲーキャラメーカー");
        ImGui::Separator();

        //------------------------------------
        // 新規作成
        //------------------------------------

        if (ImGui::Button("新規作成"))
        {
            creationStarted_ = true;

            character_.actions.clear();

            const char* defaults[] =
            {
                "A","B","C","D"
            };

            for (auto b : defaults)
            {
                ActionData a;
                a.name = b;
                a.isDefaultButton = true;
                a.bodyKeyframes.push_back(
                    {
                        0,
                        HitboxRect{0,0,100,200}
                    });

                character_.actions.push_back(a);
            }

            strcpy_s(characterName_, "NewCharacter");
        }

        ImGui::SameLine();

        //------------------------------------
        // キャラ一覧更新
        //------------------------------------

        if (ImGui::Button("更新"))
        {
            RefreshCharacterList();
        }

        ImGui::Separator();

        ImGui::Text("Character一覧");

        //------------------------------------
        // Character一覧
        //------------------------------------

        for (const auto& file : characterFiles_)
        {
            if (ImGui::Selectable(file.c_str()))
            {
                LoadCharacter("resources/Character/" + file);

                std::string name =
                    fs::path(file).stem().string();

                strcpy_s(characterName_, name.c_str());

                creationStarted_ = true;
            }
        }
    }

    void CharacterEditorWindow::DrawStartButton()
    {
        if (ImGui::Button("製作開始"))
        {
            creationStarted_ = true;

            const char* defaultButtons[] = { "A", "B", "C", "D" };
            for (auto& b : defaultButtons)
            {
                ActionData a;
                a.bodyKeyframes.push_back({ 0, HitboxRect{0, 0, 100, 200} });
                a.name = b;
                a.isDefaultButton = true;
                character_.actions.push_back(a);
            }
            selectedActionIndex_ = 0;
        }
    }

    void CharacterEditorWindow::DrawActionList()
    {
        for (int i = 0; i < (int)character_.actions.size(); i++)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(character_.actions[i].name.c_str(), selectedActionIndex_ == i))
                selectedActionIndex_ = i;
            ImGui::PopID();
        }

        ImGui::Separator();

        if (ImGui::Button("コマンド追加", ImVec2(-1, 0)))
            ImGui::OpenPopup("CommandAddPopup");

        DrawCommandAddPopup();

        ImGui::Separator();

        ImGui::InputText("Character Name",
            characterName_,
            IM_ARRAYSIZE(characterName_));

        if (ImGui::Button("Save"))
        {
            std::string path =
                "resources/Character/" +
                std::string(characterName_) +
                ".json";

            SaveCharacter(path);
        }

        if (ImGui::Button("Load"))
        {
            LoadCharacter("resources/Character/TestCharacter.json");
        }

        ImGui::Separator();

        if (ImGui::Button("スタートメニューに戻る"))
        {
            ReturnToStartMenu();
        }
    }

    void CharacterEditorWindow::DrawCommandAddPopup()
    {
        if (ImGui::BeginPopup("CommandAddPopup"))
        {
            static int patternIdx = 0;
            static int buttonMask = 0;
            const char* patterns[] = { "通常", "波動(↓↘→)", "竜巻(↓↙←)", "昇竜(→↓↘)", "溜め←→", "溜め↓↑" };

            ImGui::Combo("方向入力パターン", &patternIdx, patterns, IM_ARRAYSIZE(patterns));

            ImGui::CheckboxFlags("A", &buttonMask, 1 << 0);
            ImGui::SameLine();
            ImGui::CheckboxFlags("B", &buttonMask, 1 << 1);
            ImGui::SameLine();
            ImGui::CheckboxFlags("C", &buttonMask, 1 << 2);
            ImGui::SameLine();
            ImGui::CheckboxFlags("D", &buttonMask, 1 << 3);

            if (ImGui::Button("追加"))
            {
                PushUndo();
                ActionData a;
                a.name = std::string(patterns[patternIdx]) + "_技" + std::to_string(character_.actions.size());
                a.pattern = static_cast<ActionData::InputPattern>(patternIdx);
                a.buttonMask = buttonMask;
                a.bodyKeyframes.push_back({ 0, HitboxRect{0, 0, 100, 200} });
                character_.actions.push_back(a);
                selectedActionIndex_ = (int)character_.actions.size() - 1;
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
        ActionData& action = character_.actions[selectedActionIndex_];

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

    void CharacterEditorWindow::ReturnToStartMenu()
    {
        //----------------------------------------
        // 画面状態
        //----------------------------------------
        creationStarted_ = false;

        //----------------------------------------
        // 編集対象
        //----------------------------------------
        character_ = CharacterData{};

        //----------------------------------------
        // 選択状態
        //----------------------------------------
        selectedBoxes_.clear();
        selectedActionIndex_ = -1;
        selectedBoxIndex_ = -1;

        //----------------------------------------
        // プレビュー
        //----------------------------------------
        currentPreviewFrame_ = 0;

        //----------------------------------------
        // Undo / Redo
        //----------------------------------------
        undoStack_.clear();
        redoStack_.clear();

        //----------------------------------------
        // コピー＆貼り付け
        //----------------------------------------
        clipboard_.clear();

        //----------------------------------------
        // ImGuizmo
        //----------------------------------------
        multiDragActive_ = false;
        wasUsingLastFrame_ = false;

        for (float& m : gizmoMatrix_)
        {
            m = 0.0f;
        }

        //----------------------------------------
        // キャラクター名
        //----------------------------------------
        strcpy_s(characterName_, "TestCharacter");

        //----------------------------------------
        // Character一覧更新
        //----------------------------------------
        RefreshCharacterList();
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
        state.actions = character_.actions;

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

        redoStack_.push_back({ character_.actions });

        character_.actions = undoStack_.back().actions;
        undoStack_.pop_back();

        selectedBoxes_.clear();

        if (selectedActionIndex_ >= (int)character_.actions.size())
        {
            selectedActionIndex_ = (int)character_.actions.size() - 1;
        }
    }

    void CharacterEditorWindow::Redo()
    {
        if (redoStack_.empty())
            return;

        undoStack_.push_back({ character_.actions });

        character_.actions = redoStack_.back().actions;
        redoStack_.pop_back();

        selectedBoxes_.clear();

        if (selectedActionIndex_ >= (int)character_.actions.size())
            selectedActionIndex_ = (int)character_.actions.size() - 1;
    }

    void CharacterEditorWindow::SaveCharacter(const std::string& path)
    {
        json root;

        root["ActionCount"] = character_.actions.size();

        json actionsJson = json::array();

        for (const auto& action : character_.actions)
        {
            json jAction;

            jAction["Name"] = action.name;
            jAction["Pattern"] = static_cast<int>(action.pattern);
            jAction["ButtonMask"] = action.buttonMask;

            jAction["Startup"] = action.startupFrames;
            jAction["Active"] = action.activeFrames;
            jAction["Recovery"] = action.recoveryFrames;
            jAction["Damage"] = action.damage;

            jAction["IsDefaultButton"] = action.isDefaultButton;

            json bodyArray = json::array();

            for (const auto& keyframe : action.bodyKeyframes)
            {
                json jKey;

                jKey["Frame"] = keyframe.frame;

                jKey["Rect"] =
                {
                    {"X", keyframe.box.x},
                    {"Y", keyframe.box.y},
                    {"W", keyframe.box.w},
                    {"H", keyframe.box.h}
                };

                bodyArray.push_back(jKey);
            }

            jAction["Body"] = bodyArray;

            //-----------------------------
            // AttackBox
            //-----------------------------
            json attackArray = json::array();

            for (const auto& attackBox : action.attackBoxKeyframes)
            {
                json keyframeArray = json::array();

                for (const auto& keyframe : attackBox)
                {
                    json jKey;

                    jKey["Frame"] = keyframe.frame;

                    jKey["Rect"] =
                    {
                    {"X", keyframe.box.x},
                    {"Y", keyframe.box.y},
                    {"W", keyframe.box.w},
                    {"H", keyframe.box.h}
                    };

                    keyframeArray.push_back(jKey);
                }

                attackArray.push_back(keyframeArray);
            }

            jAction["AttackBoxes"] = attackArray;

            //-----------------------------
            // HurtBox
            //-----------------------------
            json hurtArray = json::array();

            for (const auto& hurtBox : action.hurtBoxKeyframes )
            {
                json keyframeArray = json::array();

                for (const auto& keyframe : hurtBox)
                {
                    json jKey;

                    jKey["Frame"] = keyframe.frame;

                    jKey["Rect"] =
                    {
                    {"X", keyframe.box.x},
                    {"Y", keyframe.box.y},
                    {"W", keyframe.box.w},
                    {"H", keyframe.box.h}
                    };

                    keyframeArray.push_back(jKey);
                }

                hurtArray.push_back(keyframeArray);
            }

            jAction["HurtBoxes"] = hurtArray;

            //-----------------------------
            // Projectile
            //-----------------------------
            json projectile;

            projectile["Enabled"] = action.projectile.enabled;

            projectile["Box"] =
            {
                {"X", action.projectile.box.x},
                {"Y", action.projectile.box.y},
                {"W", action.projectile.box.w},
                {"H", action.projectile.box.h}
            };

            projectile["Speed"] = action.projectile.speed;
            projectile["Strength"] = action.projectile.strength;
            projectile["HitCount"] = action.projectile.hitCount;

            jAction["Projectile"] = projectile;

            actionsJson.push_back(jAction);
        }

        root["Actions"] = actionsJson;

        std::ofstream file(path);

        if (!file.is_open())
        {
            return;
        }

        file << root.dump(4);

        file.close();
    }

    void CharacterEditorWindow::LoadCharacter(const std::string& path)
    {
        std::ifstream file(path);

        if (!file.is_open())
        {
            return;
        }

        json root;
        file >> root;
        file.close();

        character_.actions.clear();

        if (!root.contains("Actions"))
        {
            return;
        }

        for (const auto& jAction : root["Actions"])
        {
            ActionData action;

            //-----------------------------------
            // 基本情報
            //-----------------------------------

            action.name = jAction.value("Name", "");

            action.pattern =
                static_cast<ActionData::InputPattern>(
                    jAction.value("Pattern", 0));

            action.buttonMask =
                jAction.value("ButtonMask", 0);

            action.startupFrames =
                jAction.value("Startup", 0);

            action.activeFrames =
                jAction.value("Active", 0);

            action.recoveryFrames =
                jAction.value("Recovery", 0);

            action.damage =
                jAction.value("Damage", 0);

            action.isDefaultButton =
                jAction.value("IsDefaultButton", false);

            //-----------------------------------
            // Body
            //-----------------------------------

            if (jAction.contains("Body"))
            {
                for (const auto& jKey : jAction["Body"])
                {
                    HitboxKeyframe key;

                    key.frame = jKey["Frame"];

                    auto rect = jKey["Rect"];

                    key.box.x = rect["X"];
                    key.box.y = rect["Y"];
                    key.box.w = rect["W"];
                    key.box.h = rect["H"];

                    action.bodyKeyframes.push_back(key);
                }
            }

            //-----------------------------------
            // AttackBoxes
            //-----------------------------------

            if (jAction.contains("AttackBoxes"))
            {
                for (const auto& jBox : jAction["AttackBoxes"])
                {
                    std::vector<HitboxKeyframe> box;

                    for (const auto& jKey : jBox)
                    {
                        HitboxKeyframe key;

                        key.frame = jKey["Frame"];

                        auto rect = jKey["Rect"];

                        key.box.x = rect["X"];
                        key.box.y = rect["Y"];
                        key.box.w = rect["W"];
                        key.box.h = rect["H"];

                        box.push_back(key);
                    }

                    action.attackBoxKeyframes.push_back(box);
                }
            }

            //-----------------------------------
            // HurtBoxes
            //-----------------------------------

            if (jAction.contains("HurtBoxes"))
            {
                for (const auto& jBox : jAction["HurtBoxes"])
                {
                    std::vector<HitboxKeyframe> box;

                    for (const auto& jKey : jBox)
                    {
                        HitboxKeyframe key;

                        key.frame = jKey["Frame"];

                        auto rect = jKey["Rect"];

                        key.box.x = rect["X"];
                        key.box.y = rect["Y"];
                        key.box.w = rect["W"];
                        key.box.h = rect["H"];

                        box.push_back(key);
                    }

                    action.hurtBoxKeyframes.push_back(box);
                }
            }

            //-----------------------------------
            // Projectile
            //-----------------------------------

            if (jAction.contains("Projectile"))
            {
                auto p = jAction["Projectile"];

                action.projectile.enabled =
                    p.value("Enabled", false);

                if (p.contains("Box"))
                {
                    auto rect = p["Box"];

                    action.projectile.box.x = rect["X"];
                    action.projectile.box.y = rect["Y"];
                    action.projectile.box.w = rect["W"];
                    action.projectile.box.h = rect["H"];
                }

                action.projectile.speed =
                    p.value("Speed", 10.0f);

                action.projectile.strength =
                    p.value("Strength", 1);

                action.projectile.hitCount =
                    p.value("HitCount", 1);
            }

            character_.actions.push_back(action);
        }

        selectedBoxes_.clear();

        if (!character_.actions.empty())
        {
            selectedActionIndex_ = 0;
        } else
        {
            selectedActionIndex_ = -1;
        }
    }

    void CharacterEditorWindow::RefreshCharacterList()
    {
        characterFiles_.clear();

        const std::string folder = "resources/Character";

        if (!fs::exists(folder))
            return;

        for (const auto& entry : fs::directory_iterator(folder))
        {
            if (!entry.is_regular_file())
                continue;

            if (entry.path().extension() != ".json")
                continue;

            characterFiles_.push_back(entry.path().filename().string());
        }

        std::sort(characterFiles_.begin(), characterFiles_.end());
    }
}