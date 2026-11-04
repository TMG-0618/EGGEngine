// ============================================================
// GameComponents.cpp
//   ゲーム固有の C++ コンポーネントをここで登録する(エンジン本体からは切り離してある)。
//   ・ふだんは AngelScript で書く : エディタの Add Component → "+ New Script Component..." (Assets/Scripts に作られる)
//   ・C++ で書きたい場合は、このフォルダにヘッダを置き、下の RegisterGameComponents に1行足す。
//     Add Component では「ゲーム (C++)」に並ぶ (ComponentRegistry::Get().SetCategory(名前, "見出し") で変えられる)
//       例 : #include "Assets/NativeComponents/MyComponent.h"
//            r.Register<EGGEngine::MyComponent>("MyComponent");
// ============================================================
#include "EGGEngine/Component/Component.h"

namespace {

    void RegisterGameComponents() {
        auto& r = EGGEngine::ComponentRegistry::Get();
        (void)r;
    }

    // プログラム起動時(main より前)に1回だけ登録する
    struct AutoRegister {
        AutoRegister() { RegisterGameComponents(); }
    };
    const AutoRegister kAutoRegister;

} // namespace
