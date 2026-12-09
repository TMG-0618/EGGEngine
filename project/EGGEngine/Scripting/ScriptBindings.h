#pragma once
// ============================================================
// ScriptBindings : AngelScript に見せるエンジンの API (型・関数の登録)
//
//   ・ここは「スクリプトから何が見えるか」だけを決める。実際の処理は Backend (ScriptEngine.cpp が実装) に任せる
//     (エンジン無しでもスクリプトのコンパイルを確かめられるように、エンジンの型には触らない)
//   ・Component (スクリプトのコンポーネントの基底クラス) はスクリプトで書いてある : kCoreScript
//   ・WritePredefined : 登録した API を as.predefined (VSCode の AngelScript 拡張が補完に使うファイル) に書き出す
// ============================================================
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

class asIScriptEngine;

namespace EGGEngine::ScriptApi {

    // ---- スクリプトと受け渡す値 (メモリの並びはスクリプトの型と同じ) ----
    struct Vec2 { float x, y; };
    struct Vec3 { float x, y, z; };
    struct Quat { float x, y, z, w; };          // スクリプトの Quaternion (回転)
    struct Color { float r, g, b, a; };
    struct ObjectRef { uint32_t id; };          // スクリプトの GameObject
    // スクリプトの Transform (参照型。transform.position += v と書けるように)
    struct TransformRef {
        explicit TransformRef(uint32_t objectId) : id(objectId) {}
        int refCount = 1;
        uint32_t id = 0;
    };
    struct SoundRef { uint32_t id; };           // スクリプトの SoundHandle
    struct RaycastHit { Vec3 point; Vec3 normal; float distance; };

    // C++ のコンポーネントの値 1 つ分 (Native::GetFloat など。kind で中身が決まる)
    struct NativeValue {
        enum Kind { Float, Int, Bool, String, Vector3, Color, Object };
        Kind kind = Float;
        float f = 0.0f;
        int i = 0;
        bool b = false;
        std::string s;
        Vec3 v{ 0.0f, 0.0f, 0.0f };
        ScriptApi::Color c{ 1.0f, 1.0f, 1.0f, 1.0f };
        uint32_t object = 0;
    };

    // C++ のコンポーネントの公開している値 (Reflect) の 1 つ。インクルード用のクラスを作るのに使う
    struct NativeField {
        NativeValue::Kind kind = NativeValue::Float;
        bool isKey = false;             // KeyCode (int で受け渡す)
        std::string name;
    };

    // ---- エンジン側の処理 (ScriptEngine.cpp が実装する) ----
    class Backend {
    public:
        virtual ~Backend() = default;

        virtual void Log(int level, const std::string& text) = 0;   // 0 = Log, 1 = Warning, 2 = Error

        // オブジェクト
        virtual bool IsValid(uint32_t id) = 0;
        virtual std::string GetName(uint32_t id) = 0;
        virtual std::string GetTag(uint32_t id) = 0;
        virtual void SetTag(uint32_t id, const std::string& tag) = 0;
        virtual bool IsActive(uint32_t id) = 0;
        virtual bool IsActiveInHierarchy(uint32_t id) = 0;
        virtual void SetActive(uint32_t id, bool active) = 0;
        virtual uint32_t FindByName(const std::string& name) = 0;
        virtual uint32_t FindWithTag(const std::string& tag) = 0;
        virtual std::vector<uint32_t> FindAllWithTag(const std::string& tag) = 0;
        virtual uint32_t GetParent(uint32_t id) = 0;
        virtual uint32_t FindInChildren(uint32_t id, const std::string& name) = 0;
        virtual std::vector<uint32_t> GetChildren(uint32_t id) = 0;

        // 位置・回転 (度)・拡大
        virtual Vec3 GetLocalPosition(uint32_t id) = 0;
        virtual void SetLocalPosition(uint32_t id, const Vec3& v) = 0;
        virtual Vec3 GetWorldPosition(uint32_t id) = 0;
        virtual void SetWorldPosition(uint32_t id, const Vec3& v) = 0;
        virtual Vec3 GetRotation(uint32_t id) = 0;
        virtual void SetRotation(uint32_t id, const Vec3& v) = 0;
        // 回転 (ローカル。クォータニオン)
        virtual Quat GetRotationQuat(uint32_t id) = 0;
        virtual void SetRotationQuat(uint32_t id, const Quat& q) = 0;
        virtual Vec3 GetScale(uint32_t id) = 0;
        virtual void SetScale(uint32_t id, const Vec3& v) = 0;
        // ワールドでの向き (0 = 右 (+X)、1 = 上 (+Y)、2 = 前 (+Z))。長さ 1
        virtual Vec3 GetAxis(uint32_t id, int axis) = 0;

        // 生成・削除・イベント
        virtual uint32_t Instantiate(uint32_t sourceId, const Vec3& worldPosition) = 0;
        virtual void Destroy(uint32_t id) = 0;
        virtual void RaiseEvent(const std::string& name, uint32_t senderId) = 0;
        virtual bool ExecuteAction(uint32_t id, const std::string& label, float value) = 0;
        // id のオブジェクトの、typeName (またはその派生) のスクリプトのコンポーネント。無ければ nullptr (参照は増やさない)
        virtual void* FindScriptObject(uint32_t id, const std::string& typeName) = 0;
        // シーン全体から typeName のスクリプトのコンポーネントを集める
        virtual std::vector<void*> FindAllScriptObjects(const std::string& typeName) = 0;
        virtual void SetModelColor(uint32_t id, const Color& color) = 0;
        // 表示しているモデルのパス (プリミティブなら "primitive:Ring?outerRadius=1&..." の文字列)。差し替えもできる
        virtual std::string GetModelPath(uint32_t /*id*/) { return std::string(); }
        virtual void SetModelPath(uint32_t /*id*/, const std::string& /*path*/) {}
        // 前のフレームでカメラに映っていたか (そのオブジェクトか子・孫のモデル。視錐台カリングの結果)
        virtual bool IsVisible(uint32_t /*id*/) { return true; }

        // 物理 (Rigidbody)
        virtual bool HasRigidbody(uint32_t id) = 0;
        virtual Vec3 GetVelocity(uint32_t id) = 0;
        virtual void SetVelocity(uint32_t id, const Vec3& v) = 0;
        virtual bool IsGrounded(uint32_t id) = 0;
        virtual bool Raycast(const Vec3& origin, const Vec3& direction, float maxDistance, uint32_t ignoreId, RaycastHit& hit) = 0;

        // 入力
        virtual bool GetKey(int code, int mode) = 0;            // mode 0 = 押している、1 = 押した瞬間、2 = 離した瞬間
        virtual bool GetMouseButton(int button, int mode) = 0;
        virtual bool IsGamePadConnected() = 0;
        virtual bool GetPadButton(int mask, int mode) = 0;
        virtual float GetPadAxis(int axis) = 0;                 // 0:LX 1:LY 2:RX 3:RY 4:LT 5:RT
        // アクション (Input Actions : resources/InputActions.inputactions.json)。mode は GetKey と同じ
        virtual bool GetAction(const std::string& /*name*/, int /*mode*/) { return false; }
        virtual float GetActionAxis(const std::string& /*name*/, bool& found) { found = false; return 0.0f; }
        // パッドの振動 (left / right = 0〜1。オプションで振動がオフなら震えない)
        virtual void SetVibration(float /*left*/, float /*right*/) {}
        virtual bool IsVibrationEnabled() { return true; }
        virtual void SetVibrationEnabled(bool /*enabled*/) {}
        virtual Vec2 GetMousePosition() = 0;                    // UI の基準解像度 (1280x720) のピクセル

        // シーン・カメラ
        virtual void LoadScene(const std::string& name, const std::string& transition) = 0;
        virtual void ReloadScene(const std::string& transition) = 0;
        virtual void SetActiveCamera(int index) = 0;

        // 音
        virtual uint32_t AudioPlay(const std::string& clip, const std::string& tag, bool loop, float volume, float pitch,
            float fadeIn, bool keepOnSceneChange, bool ignorePause) = 0;
        virtual bool AudioPreload(const std::string& clip) = 0;
        virtual void AudioStop(uint32_t handle, float fadeOut) = 0;
        virtual void AudioStopTag(const std::string& tag, float fadeOut) = 0;
        virtual void AudioSetVolume(uint32_t handle, float volume, float fade) = 0;
        virtual void AudioSetTagVolume(const std::string& tag, float volume, float fade) = 0;
        virtual float AudioGetTagVolume(const std::string& tag) = 0;
        virtual void AudioSetPitch(uint32_t handle, float pitch) = 0;
        virtual void AudioSetTagPitch(const std::string& tag, float pitch) = 0;
        virtual void AudioSetPaused(uint32_t handle, bool paused) = 0;
        virtual void AudioSetTagPaused(const std::string& tag, bool paused) = 0;
        virtual bool AudioIsPlaying(uint32_t handle) = 0;
        virtual bool AudioIsTagPlaying(const std::string& tag) = 0;
        virtual float AudioGetVolume(int which) = 0;                 // 0 = master, 1 = BGM, 2 = SE
        virtual void AudioSetVolumeOf(int which, float volume) = 0;
        virtual bool AudioSaveVolumeSettings() = 0;

        // C++ のコンポーネント (type の index 番目) の値を読む / 書く。見つからなければ false
        virtual bool NativeProperty(uint32_t id, const std::string& type, int index, const std::string& name, bool write, NativeValue& value) = 0;
        virtual int NativeCount(uint32_t id, const std::string& type) = 0;

        // 難易度 (DifficultyManager)
        virtual std::string GetDifficulty() = 0;
        virtual void SetDifficulty(const std::string& name) = 0;
        virtual int GetDifficultyIndex() = 0;
        virtual std::vector<std::string> GetDifficultyNames() = 0;

        // UI (UIGauge / UIText の値)
        virtual void SetGauge(const std::string& name, float value, float max) = 0;
        virtual void SetUIValue(const std::string& name, float value) = 0;
        virtual void SetUIText(const std::string& name, const std::string& text) = 0;

        // ビヘイビアツリー (id のオブジェクトの BehaviorTreeAgent)。無ければ何もしない
        virtual std::string AIGetIntent(uint32_t /*id*/) { return std::string(); }
        virtual void AISetIntent(uint32_t /*id*/, const std::string& /*intent*/) {}
        virtual void AISetVariable(uint32_t /*id*/, const std::string& /*key*/, const NativeValue& /*value*/) {}
        // 変数が無ければ false (value は kind の初期値のまま)
        virtual bool AIGetVariable(uint32_t /*id*/, const std::string& /*key*/, NativeValue& /*value*/) { return false; }
        virtual void AITick(uint32_t /*id*/) {}

        // アニメーター (id のオブジェクトの Animator)。無ければ何もしない
        //   AnimSetParam : kind が Float / Int / Bool はその値、Trigger は kind = Bool で b = true / false (立てる / 戻す)
        virtual void AnimSetParam(uint32_t /*id*/, const std::string& /*name*/, const NativeValue& /*value*/, bool /*trigger*/) {}

        // シーンの描画の設定 (RenderSettings)。name は環境・平行光源・ポストプロセスの項目 (ScriptEngine.cpp の表)。
        //   value.kind はスクリプトが求める型。項目が無い / 型が違う / Play 中でなければ false
        virtual bool SceneSetting(const std::string& /*name*/, bool /*write*/, NativeValue& /*value*/) { return false; }

        // 画面 (Screen::)。ウィンドウの大きさ・フルスクリーン (WindowApp)
        virtual int ScreenWidth() { return 1280; }
        virtual int ScreenHeight() { return 720; }
        virtual bool ScreenIsFullscreen() { return false; }
        virtual void ScreenSetResolution(int /*width*/, int /*height*/, bool /*fullscreen*/) {}
        virtual int ScreenModeCount() { return 0; }
        virtual int ScreenModeIndex() { return -1; }
        virtual void ScreenSetModeIndex(int /*index*/) {}
        virtual std::string ScreenModeName(int /*index*/) { return std::string(); }
        virtual float AnimGetParam(uint32_t /*id*/, const std::string& /*name*/) { return 0.0f; }
        virtual bool AnimPlay(uint32_t /*id*/, const std::string& /*state*/, float /*fade*/) { return false; }
        virtual std::string AnimGetState(uint32_t /*id*/) { return std::string(); }
        virtual float AnimGetNormalizedTime(uint32_t /*id*/) { return 0.0f; }
        virtual bool AnimIsInTransition(uint32_t /*id*/) { return false; }
        virtual void AnimSetSpeed(uint32_t /*id*/, float /*speed*/) {}
        virtual float AnimGetSpeed(uint32_t /*id*/) { return 1.0f; }

        // 演出 : prefab (DamagePopup / HitEffect のひな形) を複製して world に出す。作った物の id (失敗したら 0)
        virtual uint32_t ShowDamagePopup(uint32_t /*prefab*/, const Vec3& /*world*/, int /*damage*/, bool /*strong*/) { return 0; }
        virtual uint32_t ShowHitEffect(uint32_t /*prefab*/, const Vec3& /*world*/, float /*angle*/, bool /*strong*/) { return 0; }
    };

    // 時間 (ScriptEngine が毎フレーム書く)
    struct TimeState {
        float deltaTime = 0.0f;
        float time = 0.0f;
        int frameCount = 0;
    };
    TimeState& Time();

    // engine に API を全部登録する (backend は engine より長く生きること)。失敗したら false
    bool Register(asIScriptEngine* engine, Backend* backend, std::string& error);

    // Component の基底クラス (スクリプト)。どのモジュールにも最初に足す
    extern const char* const kCoreScriptName;
    extern const char* const kCoreScript;

    // ---- インクルード (#include "EGGEngine/...") ----
    // C++ のコンポーネント type を、スクリプトから使うクラス (同じ名前) にした物
    std::string MakeComponentInclude(const std::string& type, bool isAction, const std::vector<NativeField>& fields);
    // 難易度 (#include "EGGEngine/Difficulty.as")
    extern const char* const kDifficultyInclude;
    // AngelScript の予約語か (C++ の値の名前をそのまま使えないとき)
    bool IsReservedWord(const std::string& word);

    // 登録した API を as.predefined の形で書き出す (VSCode の AngelScript 拡張の補完用)
    void WritePredefined(asIScriptEngine* engine, std::ostream& out);

} // namespace EGGEngine::ScriptApi
