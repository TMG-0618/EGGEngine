#pragma once
// ============================================================
// UnsavedChangesDialog : エディタを閉じる前 (× ボタン・Alt+F4・ランチャーに戻る) の「保存していない変更」の確認
//
//   Request(onProceed) : 保存していない変更が無ければ、すぐ onProceed を呼ぶ。
//     あれば確認のダイアログを出し、「保存して閉じる」「保存せずに閉じる」なら onProceed を呼ぶ (「キャンセル」なら何もしない)
//   Draw : ImGui を組み立てている間に、毎フレーム呼ぶ (Editor::DrawMenuBar)
//   ウィンドウの × / Alt+F4 は WindowApp の閉じる前の確認 (SetCloseRequestCallback) からここへ来る
// ============================================================
#ifdef EGG_EDITOR

#include <functional>
#include <string>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/SceneEditor.h"

namespace EGGEngine {

    class UnsavedChangesDialog {
    public:
        static UnsavedChangesDialog* GetInstance() {
            static UnsavedChangesDialog instance;
            return &instance;
        }

        // 今のシーンに保存していない変更があるか (Play 中なら、Play を始める前の状態で見る)
        static bool HasUnsaved() {
            return SceneEditor::GetInstance()->HasUnsavedEdits();
        }

        void Request(std::function<void()> onProceed) {
            if (!HasUnsaved()) {
                if (onProceed) onProceed();
                return;
            }
            onProceed_ = std::move(onProceed);
            openRequested_ = true;
            error_.clear();
        }

        void Draw() {
            static constexpr const char* kPopup = "保存していない変更があります###unsavedChanges";
            if (openRequested_) {
                ImGui::OpenPopup(kPopup);
                openRequested_ = false;
            }
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
            SceneEditor* editor = SceneEditor::GetInstance();
            ImGui::Text("今のシーンに、保存していない変更があります。");
            if (editor->IsPlaying()) ImGui::TextDisabled("(Play 中の変化は保存しません。Play を始める前の状態を保存します)");
            if (!error_.empty()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "%s", error_.c_str());
            ImGui::Separator();
            if (ImGui::Button("保存して閉じる")) {
                if (editor->IsPlaying()) editor->Stop(false);   // Play を始める前の状態に戻してから保存する
                editor->Save();
                if (editor->HasUnsavedChanges()) {
                    error_ = "保存できませんでした (ファイルが開けない・書き込めない場所かもしれません)";
                } else {
                    ImGui::CloseCurrentPopup();
                    Proceed();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("保存せずに閉じる")) {
                ImGui::CloseCurrentPopup();
                Proceed();
            }
            ImGui::SameLine();
            if (ImGui::Button("キャンセル")) {
                onProceed_ = nullptr;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

    private:
        UnsavedChangesDialog() = default;
        void Proceed() {
            auto proceed = std::move(onProceed_);
            onProceed_ = nullptr;
            if (proceed) proceed();
        }

        std::function<void()> onProceed_;
        bool openRequested_ = false;
        std::string error_;
    };

} // namespace EGGEngine

#endif
