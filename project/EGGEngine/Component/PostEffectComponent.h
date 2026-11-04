#pragma once
// ============================================================
// PostEffect : ポストエフェクトグラフ (resources/posteffects/*.postfx.json) を画面に掛ける
//
//   ・graph           : 掛けるグラフ。エディタの「Post Effect Graph」ウィンドウで作る・いじる
//                       (グレースケール・ぼかし・アウトライン・ディゾルブなどのプリセットも resources/posteffects にある)
//   ・scope           : Screen = 画面全体に掛ける (どのオブジェクトに付けてもよい。カメラに付けると分かりやすい)
//                       Object = 付けたオブジェクト (と子) が映っている所だけに掛ける (手前の物に隠れた所には掛からない)。
//                                グラフの「マスク」「マスクのふち」ノードで、その形を使える (アウトラインなど)
//   ・includeChildren : Object のとき、子のモデルも形に入れる
//   ・intensity       : 強さ (0 = 掛けない、1 = グラフのまま)。グラフの「パラメータ」ノードの「強さ」でも読める
//   ・order           : 掛ける順番 (小さい順。同じなら Hierarchy の順)。前のエフェクトの結果に、次のエフェクトが掛かる
//   ・paramA〜paramD  : グラフの「パラメータ」ノードで読める値 (ディゾルブの進み具合など。スクリプトから動かす)
//   ・enabled         : オフで掛けない
//   掛かるのは 3D の物・半透明の物・パーティクルまで。UI・シーン遷移の幕には掛からない
//
//   スクリプトから : #include "EGGEngine/PostEffect.as"  →  PostEffect fx(gameObject); fx.paramA = 0.5f; fx.intensity = 1.0f;
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"

namespace EGGEngine {

    struct PostEffectSettings {
        bool enabled = true;
        std::string graph;                  // .postfx.json
        std::string scope = "Screen";       // Screen / Object
        bool includeChildren = true;
        float intensity = 1.0f;
        int order = 0;
        float paramA = 0.0f, paramB = 0.0f, paramC = 0.0f, paramD = 0.0f;

        bool IsObjectScope() const { return scope == "Object"; }
    };

    const std::vector<std::string>& PostEffectScopes();
    void ReflectPostEffectSettings(PropertyVisitor& v, PostEffectSettings& s);
    PostEffectSettings ReadPostEffectSettings(const nlohmann::json& params);

    class PostEffectComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectPostEffectSettings(v, settings_); }

        PostEffectSettings& Settings() { return settings_; }
        const PostEffectSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void SetEnabled(bool enabled) { settings_.enabled = enabled; }
        void SetIntensity(float intensity) { settings_.intensity = intensity; }
        void SetParam(int index, float value) {
            switch (index) {
            case 0: settings_.paramA = value; break;
            case 1: settings_.paramB = value; break;
            case 2: settings_.paramC = value; break;
            case 3: settings_.paramD = value; break;
            default: break;
            }
        }

    private:
        PostEffectSettings settings_;
    };

} // namespace EGGEngine
