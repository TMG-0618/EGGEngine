#pragma once
// ============================================================
// EditHistory : エディタのウィンドウの「元に戻す / やり直す」と、ノードのキャンバスの範囲選択の部品
//
//   EditHistory<T> : いじる物 (グラフ・ツリーなど) を丸ごと覚えて戻す。
//     Track を毎フレーム呼ぶ。キー・マウスのボタンを離した後、落ち着いた (busy でない) ときに前と比べ、
//     変わっていれば 1 回分として覚える (ドラッグは離したところまでで 1 回)。比べるのは serialize の文字列 (保存する JSON など)
//     Undo / Redo は doc を書き換える (書き換えた後の「いじった」扱いは呼んだ側で)
//     別のファイルを開いたら Reset
//
//   CanvasRangeSelect : ノードのキャンバスの範囲選択
//     ・空いている所を左ドラッグ : 四角で囲んだノードを選ぶ
//     ・Shift + クリック : そこを角として止める → 次にクリックした所までの四角のノードを選ぶ (Esc / 右クリックでやめる)
// ============================================================
#ifdef EGG_EDITOR

#include <algorithm>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "externals/imgui/imgui.h"

namespace EGGEngine {

    namespace EditHistoryInput {
        // このフレームに、キーかマウスのボタンを離したか (操作が 1 つ終わったかもしれない)
        inline bool AnyReleased() {
            for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key) {
                if (ImGui::IsKeyReleased(static_cast<ImGuiKey>(key))) return true;
            }
            return false;
        }
        // 操作の途中 (入力欄・スライダーをいじっている / マウスのボタンを押している)
        inline bool PointerBusy() {
            return ImGui::IsAnyItemActive() || ImGui::IsMouseDown(ImGuiMouseButton_Left)
                || ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle);
        }
    }

    template <typename T>
    class EditHistory {
    public:
        static constexpr size_t kMax = 100;

        void Reset() {
            undo_.clear();
            redo_.clear();
            current_ = State{};
            needsBaseline_ = true;
            pending_ = false;
        }

        template <typename Serialize>
        void Track(const T& doc, Serialize&& serialize, bool busy) {
            if (EditHistoryInput::AnyReleased()) pending_ = true;
            if (busy || !(pending_ || needsBaseline_)) return;
            std::string key = serialize(doc);
            if (needsBaseline_) {
                current_ = State{ doc, std::move(key) };
                needsBaseline_ = false;
            } else if (key != current_.key) {
                Push(doc, std::move(key));
            }
            pending_ = false;
        }

        template <typename Serialize>
        bool Undo(T& doc, Serialize&& serialize) {
            if (needsBaseline_) return false;
            Capture(doc, serialize);           // まだ覚えていない変化があれば、先に覚える (それを戻す)
            if (undo_.empty()) return false;
            redo_.push_back(std::move(current_));
            current_ = std::move(undo_.back());
            undo_.pop_back();
            doc = current_.doc;
            pending_ = false;
            return true;
        }

        template <typename Serialize>
        bool Redo(T& doc, Serialize&& serialize) {
            if (needsBaseline_ || redo_.empty()) return false;
            if (Capture(doc, serialize)) return false;     // 戻した後に何か変えていたら、やり直しは捨てる
            undo_.push_back(std::move(current_));
            current_ = std::move(redo_.back());
            redo_.pop_back();
            doc = current_.doc;
            pending_ = false;
            return true;
        }

        bool CanUndo() const { return !undo_.empty(); }
        bool CanRedo() const { return !redo_.empty(); }

    private:
        struct State {
            T doc{};
            std::string key;
        };
        void Push(const T& doc, std::string key) {
            undo_.push_back(std::move(current_));
            if (undo_.size() > kMax) undo_.pop_front();
            redo_.clear();
            current_ = State{ doc, std::move(key) };
        }
        template <typename Serialize>
        bool Capture(const T& doc, Serialize& serialize) {
            std::string key = serialize(doc);
            if (key == current_.key) return false;
            Push(doc, std::move(key));
            return true;
        }

        State current_;
        std::deque<State> undo_;
        std::vector<State> redo_;
        bool needsBaseline_ = true;
        bool pending_ = false;
    };

    // ノードのキャンバスの範囲選択 (座標はキャンバスの座標)
    class CanvasRangeSelect {
    public:
        bool IsDragging() const { return dragging_; }
        bool HasAnchor() const { return anchorSet_; }
        void Cancel() { dragging_ = false; anchorSet_ = false; }

        // 空いている所を左クリックした : ドラッグの四角を始める
        void BeginDrag(const ImVec2& canvasPos) { dragging_ = true; moved_ = false; dragStart_ = canvasPos; }
        // ドラッグ中 : ボタンを離したら四角を返して true (動かしていなければ false)
        bool UpdateDrag(const ImVec2& canvasMouse, ImVec2& mn, ImVec2& mx) {
            if (!dragging_ || ImGui::IsMouseDown(ImGuiMouseButton_Left)) return false;
            dragging_ = false;
            if (!moved_) return false;
            moved_ = false;
            Rect(dragStart_, canvasMouse, mn, mx);
            return true;
        }
        // 範囲の角をクリックした (1 回目 : 止める → false / 2 回目 : 四角を返して true)
        bool Click(const ImVec2& canvasPos, ImVec2& mn, ImVec2& mx) {
            if (!anchorSet_) {
                anchorSet_ = true;
                anchor_ = canvasPos;
                return false;
            }
            anchorSet_ = false;
            Rect(anchor_, canvasPos, mn, mx);
            return true;
        }

        // 四角と、止めた角を描く。toScreen : キャンバス → 画面の座標
        template <typename ToScreen>
        void Draw(ImDrawList* dl, ToScreen&& toScreen, const ImVec2& canvasMouse) {
            if (dragging_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)) moved_ = true;
            if (dragging_ && moved_) DrawRect(dl, toScreen(dragStart_), toScreen(canvasMouse), false);
            if (anchorSet_) {
                const ImVec2 a = toScreen(anchor_);
                DrawRect(dl, a, toScreen(canvasMouse), true);
                dl->AddCircleFilled(a, 4.5f, IM_COL32(255, 200, 60, 255));
                dl->AddText(ImVec2(a.x + 8.0f, a.y - 18.0f), IM_COL32(255, 200, 60, 230), "クリックで範囲を選ぶ (Esc でやめる)");
            }
            if (anchorSet_ && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))) anchorSet_ = false;
        }

        // 四角とノードの四角が重なるか
        static bool Overlaps(const ImVec2& mn, const ImVec2& mx, const ImVec2& nodeMin, const ImVec2& nodeMax) {
            return nodeMax.x >= mn.x && nodeMin.x <= mx.x && nodeMax.y >= mn.y && nodeMin.y <= mx.y;
        }

    private:
        static void Rect(const ImVec2& a, const ImVec2& b, ImVec2& mn, ImVec2& mx) {
            mn = ImVec2((std::min)(a.x, b.x), (std::min)(a.y, b.y));
            mx = ImVec2((std::max)(a.x, b.x), (std::max)(a.y, b.y));
        }
        static void DrawRect(ImDrawList* dl, const ImVec2& a, const ImVec2& b, bool preview) {
            ImVec2 mn, mx;
            Rect(a, b, mn, mx);
            dl->AddRectFilled(mn, mx, preview ? IM_COL32(255, 200, 60, 18) : IM_COL32(110, 160, 255, 40));
            dl->AddRect(mn, mx, preview ? IM_COL32(255, 200, 60, 200) : IM_COL32(130, 180, 255, 220), 0.0f, 0, 1.2f);
        }

        bool dragging_ = false;
        bool moved_ = false;
        ImVec2 dragStart_{ 0, 0 };
        bool anchorSet_ = false;
        ImVec2 anchor_{ 0, 0 };
    };

} // namespace EGGEngine

#endif
