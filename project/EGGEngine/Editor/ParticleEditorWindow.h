#pragma once
// ============================================================
// ParticleEditorWindow : 「Particles」ウィンドウ
//   ・プレビュー : 編集中もパーティクルを動かす / 止める / 最初から / 速さ
//   ・表示       : フィールドの範囲 (白い立方体) と流れる線、エミッターの出る形 (黄色)
//   ・作る       : エミッター・フィールドを、よく使う設定 (プリセット) から作る。選択中の物にプリセットを当て直すこともできる
//   ・一覧       : シーンのエミッター / フィールド。クリックで選択 → 細かい値は Inspector で変える
// ============================================================
#ifdef EGG_EDITOR

#include <string>
#include <vector>

#include "EGGEngine/Editor/EditorWindow.h"

namespace EGGEngine {

    namespace ParticleEditing {
        const std::vector<std::string>& EmitterPresets();     // Basic / Fire / Smoke / Sparkle / Snow / Explosion / Holy (モデルの面から光の粒)
        const std::vector<std::string>& FieldPresets();       // Wind / Gravity / Attract / Repel / Vortex / Drag / Turbulence
        // 新しいオブジェクトとして作って選択する (選択中のオブジェクトがあれば、その位置に作る)。作ったオブジェクトの id
        uint32_t CreateEmitter(const std::string& preset);
        uint32_t CreateField(const std::string& preset);
    }

    class ParticleEditorWindow final : public EditorWindow {
    public:
        void Update() override;
        void Draw() override;
        const char* GetName() const override { return "Particles"; }
    };

} // namespace EGGEngine

#endif // EGG_EDITOR
