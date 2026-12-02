#pragma once
// ============================================================
// CharacterEditorModel : 格ゲーキャラメーカーのプレビューで重ねるモデル (FBX) を読む
//   (Model / ModelManager は DirectX を使うので、ウィンドウの本体から分けてある)
// ============================================================
#include <string>

#include "EGGEngine/Model/SkeletalAnimation.h"

namespace EGGEngine::CharacterEditorModel {

    struct Loaded {
        const SkinnedModelData* skin = nullptr;     // ボーン (無ければ nullptr)
        const ModelData* data = nullptr;            // メッシュ (頂点はバインドポーズ)
    };

    // path : プロジェクトからのパス (例 : resources/Characters/Hero.fbx)。読めなければ false と error
    bool Load(const std::string& path, Loaded& out, std::string& error);

} // namespace EGGEngine::CharacterEditorModel
