#pragma once
// ============================================================
// ScriptInterop.h
//   C++ エンジン ⇔ C# スクリプトの境界で受け渡す関数表。
//   並び順・型は EGGEngine/Scripting/Managed/Interop.cs と完全に一致させること。
//   (片方だけ変えると、起動時のサイズ / バージョンチェックで読み込みが止まる)
// ============================================================
#include <cstdint>

namespace EGGEngine::Scripting {

    constexpr int32_t kScriptInteropVersion = 4;

    struct NativeVector3 { float x, y, z; };

    // C++ 側が実装し、C# から呼ぶ関数(全部 C の呼び出し規約)
    struct NativeApi {
        int32_t version = kScriptInteropVersion;
        int32_t size = static_cast<int32_t>(sizeof(NativeApi));

        void (*Log)(int32_t level, const char* message) = nullptr;

        // ---- GameObject ----
        int32_t(*IsValid)(uint32_t id) = nullptr;
        int32_t(*GetName)(uint32_t id, char* buffer, int32_t capacity) = nullptr;   // 戻り値 = 必要なバイト数
        int32_t(*GetTag)(uint32_t id, char* buffer, int32_t capacity) = nullptr;
        int32_t(*IsActive)(uint32_t id) = nullptr;
        int32_t(*IsActiveInHierarchy)(uint32_t id) = nullptr;
        void (*SetActive)(uint32_t id, int32_t active) = nullptr;
        uint32_t(*FindByName)(const char* name) = nullptr;
        uint32_t(*FindWithTag)(const char* tag) = nullptr;

        // ---- Transform ----
        void (*GetLocalPosition)(uint32_t id, NativeVector3* out) = nullptr;
        void (*SetLocalPosition)(uint32_t id, NativeVector3* value) = nullptr;
        void (*GetWorldPosition)(uint32_t id, NativeVector3* out) = nullptr;
        void (*SetWorldPosition)(uint32_t id, NativeVector3* value) = nullptr;
        void (*GetRotation)(uint32_t id, NativeVector3* out) = nullptr;
        void (*SetRotation)(uint32_t id, NativeVector3* value) = nullptr;
        void (*GetScale)(uint32_t id, NativeVector3* out) = nullptr;
        void (*SetScale)(uint32_t id, NativeVector3* value) = nullptr;

        // ---- 生成 / 削除 / イベント ----
        uint32_t(*Instantiate)(uint32_t sourceId, NativeVector3* worldPosition) = nullptr;
        void (*Destroy)(uint32_t id) = nullptr;
        void (*RaiseEvent)(const char* name, uint32_t senderId) = nullptr;

        // ---- 入力 ----
        int32_t(*GetKey)(int32_t code) = nullptr;
        int32_t(*GetKeyDown)(int32_t code) = nullptr;
        int32_t(*GetKeyUp)(int32_t code) = nullptr;
        int32_t(*GetMouseButton)(int32_t button) = nullptr;
        int32_t(*GetMouseButtonDown)(int32_t button) = nullptr;
        int32_t(*GetMouseButtonUp)(int32_t button) = nullptr;
        int32_t(*IsGamePadConnected)() = nullptr;
        float (*GetGamePadAxis)(int32_t axis) = nullptr;   // 0:LX 1:LY 2:RX 3:RY 4:LT 5:RT
        int32_t(*GetGamePadButton)(int32_t mask) = nullptr;
        int32_t(*GetGamePadButtonDown)(int32_t mask) = nullptr;
        int32_t(*GetGamePadButtonUp)(int32_t mask) = nullptr;

        // ---- シーン / カメラ ----
        void (*LoadScene)(const char* name) = nullptr;
        void (*SetActiveCamera)(int32_t index) = nullptr;

        // ---- C++ の動作コンポーネント(ActionComponent)を動かす ----
        // label : "TransformAnimation" / "MoveAction#2" など(同じ型の2つ目以降は #2, #3)
        // 戻り値 : 見つかって実行できたら 1
        int32_t(*ExecuteAction)(uint32_t id, const char* label, float value, float dt) = nullptr;

        // ---- 音 (Audio のタグ付きの再生。C# の Audio クラス) ----
        // flags : 1 = シーンを切り替えても鳴らし続ける、2 = ポーズ中も鳴らす。戻り値 = ハンドル (0 = 失敗)
        uint32_t(*AudioPlay)(const char* clip, const char* tag, int32_t loop, float volume, float pitch, float fadeIn, int32_t flags) = nullptr;
        void (*AudioStop)(uint32_t handle, float fadeOut) = nullptr;
        void (*AudioStopTag)(const char* tag, float fadeOut) = nullptr;
        void (*AudioSetVolume)(uint32_t handle, float volume, float fade) = nullptr;
        void (*AudioSetTagVolume)(const char* tag, float volume, float fade) = nullptr;
        float (*AudioGetTagVolume)(const char* tag) = nullptr;
        void (*AudioSetPitch)(uint32_t handle, float pitch) = nullptr;
        void (*AudioSetTagPitch)(const char* tag, float pitch) = nullptr;
        void (*AudioSetPaused)(uint32_t handle, int32_t paused) = nullptr;
        void (*AudioSetTagPaused)(const char* tag, int32_t paused) = nullptr;
        int32_t(*AudioIsPlaying)(uint32_t handle) = nullptr;
        int32_t(*AudioIsTagPlaying)(const char* tag) = nullptr;
        int32_t(*AudioPreload)(const char* clip) = nullptr;
        void (*AudioSetMasterVolume)(float volume) = nullptr;
        float (*AudioGetMasterVolume)() = nullptr;
        // 版 4 : BGM / SE の音量と、音量の設定の保存
        void (*AudioSetBGMVolume)(float volume) = nullptr;
        float (*AudioGetBGMVolume)() = nullptr;
        void (*AudioSetSEVolume)(float volume) = nullptr;
        float (*AudioGetSEVolume)() = nullptr;
        int32_t(*AudioSaveVolumeSettings)() = nullptr;
    };

    // C# 側が実装し、C++ から呼ぶ関数(Bridge.Initialize が埋める)
    struct ManagedApi {
        int32_t version = kScriptInteropVersion;
        int32_t size = static_cast<int32_t>(sizeof(ManagedApi));

        int32_t(*LoadGameAssembly)(const char* path) = nullptr;          // 0 = 成功
        void (*UnloadGameAssembly)() = nullptr;
        int32_t(*GetTypesJson)(char* buffer, int32_t capacity) = nullptr; // 戻り値 = JSON のバイト数
        int32_t(*CreateInstance)(const char* typeName, uint32_t ownerId) = nullptr;   // 0 = 失敗
        void (*DestroyInstance)(int32_t handle) = nullptr;
        void (*SetFields)(int32_t handle, const char* json) = nullptr;
        void (*InvokeStart)(int32_t handle) = nullptr;
        void (*InvokeUpdate)(int32_t handle, float dt) = nullptr;
        void (*InvokeLateUpdate)(int32_t handle, float dt) = nullptr;
        void (*InvokeContact)(int32_t handle, int32_t kind, uint32_t otherId) = nullptr;   // 0:TriggerEnter 1:TriggerExit 2:CollisionEnter 3:CollisionExit
        void (*InvokeEvent)(int32_t handle, const char* name, uint32_t senderId) = nullptr;
        void (*BeginFrame)(float dt) = nullptr;
    };

} // namespace EGGEngine::Scripting
