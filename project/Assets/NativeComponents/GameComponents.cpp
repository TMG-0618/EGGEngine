// ============================================================
// GameComponents.cpp
//   ゲーム固有の C++ コンポーネントをここで登録する(エンジン本体からは切り離してある)。
//   ・C# で書く場合は、エディタの Add Component → "+ New C# Component..." を使う(Assets/Scripts に作られる)
//   ・C++ で書きたい場合は、このフォルダにヘッダを置き、下の RegisterGameComponents に1行足す
// ============================================================
#include "EGGEngine/Component/Component.h"
#include "Assets/NativeComponents/PlayerController.h"
#include "Assets/NativeComponents/Action2DPlayerController.h"
#include "Assets/NativeComponents/Boss2DCombatComponents.h"
#include "Assets/NativeComponents/MonkeyBoss2D.h"
#include "Assets/NativeComponents/HunterPlayerController.h"
#include "Assets/NativeComponents/MonsterHealth.h"
#include "Assets/NativeComponents/DamagePopup.h"
#include "Assets/NativeComponents/TrainingDummy.h"
#include "Assets/NativeComponents/HitEffect.h"
#include "Assets/NativeComponents/QuestEndDirector.h"
#include "Assets/NativeComponents/ScenePuppet.h"
#include "Assets/NativeComponents/EffectTriggers.h"

namespace {

    void RegisterGameComponents() {
        auto& r = EGGEngine::ComponentRegistry::Get();
        r.Register<EGGEngine::PlayerController>("PlayerController");
        r.Register<EGGEngine::Action2DPlayerController>("Action2DPlayerController");
        r.Register<EGGEngine::Boss2DCombatController>("Boss2DCombatController");
        r.Register<EGGEngine::BossProjectile>("BossProjectile");
        r.Register<EGGEngine::BossFightPlayerHealth>("BossFightPlayerHealth");
        r.Register<EGGEngine::MonkeyBoss2D>("MonkeyBoss2D");
        r.Register<EGGEngine::HunterPlayerController>("HunterPlayerController");
        r.Register<EGGEngine::HunterBlade>("HunterBlade");
        r.Register<EGGEngine::MonsterHealth>("MonsterHealth");
        r.Register<EGGEngine::DamagePopup>("DamagePopup");
        r.Register<EGGEngine::TrainingDummy>("TrainingDummy");
        r.Register<EGGEngine::HitEffect>("HitEffect");
        r.Register<EGGEngine::HitFlashPart>("HitFlashPart");
        r.Register<EGGEngine::QuestEndDirector>("QuestEndDirector");
        r.Register<EGGEngine::ScenePuppet>("ScenePuppet");
        r.Register<EGGEngine::ImpactWave>("ImpactWave");
        r.Register<EGGEngine::ParticleBurstTrigger>("ParticleBurstTrigger");
    }

    // プログラム起動時(main より前)に1回だけ登録する
    struct AutoRegister {
        AutoRegister() { RegisterGameComponents(); }
    };
    const AutoRegister kAutoRegister;

} // namespace
