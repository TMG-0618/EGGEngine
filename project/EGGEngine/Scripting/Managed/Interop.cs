// ============================================================
// Interop.cs
//   C++ エンジン ⇔ C# スクリプトの境界で受け渡す関数表。
//   並び順・型は EGGEngine/Scripting/ScriptInterop.h と完全に一致させること。
//   (片方だけ変えると、起動時のサイズチェックで読み込みが止まる)
// ============================================================
using System.Runtime.InteropServices;

namespace EGGEngine.Interop
{
    [StructLayout(LayoutKind.Sequential)]
    public struct NativeVector3
    {
        public float x, y, z;
        public NativeVector3(Vector3 v) { x = v.x; y = v.y; z = v.z; }
        public Vector3 ToVector3() => new Vector3(x, y, z);
    }

    // C++ 側が実装し、C# から呼ぶ関数
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct NativeApi
    {
        public int version;
        public int size;

        public delegate* unmanaged[Cdecl]<int, byte*, void> Log;

        // ---- GameObject ----
        public delegate* unmanaged[Cdecl]<uint, int> IsValid;
        public delegate* unmanaged[Cdecl]<uint, byte*, int, int> GetName;
        public delegate* unmanaged[Cdecl]<uint, byte*, int, int> GetTag;
        public delegate* unmanaged[Cdecl]<uint, int> IsActive;
        public delegate* unmanaged[Cdecl]<uint, int> IsActiveInHierarchy;
        public delegate* unmanaged[Cdecl]<uint, int, void> SetActive;
        public delegate* unmanaged[Cdecl]<byte*, uint> FindByName;
        public delegate* unmanaged[Cdecl]<byte*, uint> FindWithTag;

        // ---- Transform ----
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> GetLocalPosition;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> SetLocalPosition;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> GetWorldPosition;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> SetWorldPosition;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> GetRotation;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> SetRotation;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> GetScale;
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> SetScale;

        // ---- 生成 / 削除 / イベント ----
        public delegate* unmanaged[Cdecl]<uint, NativeVector3*, uint> Instantiate;
        public delegate* unmanaged[Cdecl]<uint, void> Destroy;
        public delegate* unmanaged[Cdecl]<byte*, uint, void> RaiseEvent;

        // ---- 入力 ----
        public delegate* unmanaged[Cdecl]<int, int> GetKey;
        public delegate* unmanaged[Cdecl]<int, int> GetKeyDown;
        public delegate* unmanaged[Cdecl]<int, int> GetKeyUp;
        public delegate* unmanaged[Cdecl]<int, int> GetMouseButton;
        public delegate* unmanaged[Cdecl]<int, int> GetMouseButtonDown;
        public delegate* unmanaged[Cdecl]<int, int> GetMouseButtonUp;
        public delegate* unmanaged[Cdecl]<int> IsGamePadConnected;
        public delegate* unmanaged[Cdecl]<int, float> GetGamePadAxis;
        public delegate* unmanaged[Cdecl]<int, int> GetGamePadButton;
        public delegate* unmanaged[Cdecl]<int, int> GetGamePadButtonDown;
        public delegate* unmanaged[Cdecl]<int, int> GetGamePadButtonUp;

        // ---- シーン / カメラ ----
        public delegate* unmanaged[Cdecl]<byte*, void> LoadScene;
        public delegate* unmanaged[Cdecl]<int, void> SetActiveCamera;

        // ---- C++ の動作コンポーネント(ActionComponent)を動かす ----
        public delegate* unmanaged[Cdecl]<uint, byte*, float, float, int> ExecuteAction;

        // ---- 音 (Audio のタグ付きの再生) ----
        public delegate* unmanaged[Cdecl]<byte*, byte*, int, float, float, float, int, uint> AudioPlay;
        public delegate* unmanaged[Cdecl]<uint, float, void> AudioStop;
        public delegate* unmanaged[Cdecl]<byte*, float, void> AudioStopTag;
        public delegate* unmanaged[Cdecl]<uint, float, float, void> AudioSetVolume;
        public delegate* unmanaged[Cdecl]<byte*, float, float, void> AudioSetTagVolume;
        public delegate* unmanaged[Cdecl]<byte*, float> AudioGetTagVolume;
        public delegate* unmanaged[Cdecl]<uint, float, void> AudioSetPitch;
        public delegate* unmanaged[Cdecl]<byte*, float, void> AudioSetTagPitch;
        public delegate* unmanaged[Cdecl]<uint, int, void> AudioSetPaused;
        public delegate* unmanaged[Cdecl]<byte*, int, void> AudioSetTagPaused;
        public delegate* unmanaged[Cdecl]<uint, int> AudioIsPlaying;
        public delegate* unmanaged[Cdecl]<byte*, int> AudioIsTagPlaying;
        public delegate* unmanaged[Cdecl]<byte*, int> AudioPreload;
        public delegate* unmanaged[Cdecl]<float, void> AudioSetMasterVolume;
        public delegate* unmanaged[Cdecl]<float> AudioGetMasterVolume;
        // 版 4
        public delegate* unmanaged[Cdecl]<float, void> AudioSetBGMVolume;
        public delegate* unmanaged[Cdecl]<float> AudioGetBGMVolume;
        public delegate* unmanaged[Cdecl]<float, void> AudioSetSEVolume;
        public delegate* unmanaged[Cdecl]<float> AudioGetSEVolume;
        public delegate* unmanaged[Cdecl]<int> AudioSaveVolumeSettings;
    }

    // C# 側が実装し、C++ から呼ぶ関数(Bridge.Initialize で埋める)
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct ManagedApi
    {
        public int version;
        public int size;

        public delegate* unmanaged[Cdecl]<byte*, int> LoadGameAssembly;
        public delegate* unmanaged[Cdecl]<void> UnloadGameAssembly;
        public delegate* unmanaged[Cdecl]<byte*, int, int> GetTypesJson;
        public delegate* unmanaged[Cdecl]<byte*, uint, int> CreateInstance;
        public delegate* unmanaged[Cdecl]<int, void> DestroyInstance;
        public delegate* unmanaged[Cdecl]<int, byte*, void> SetFields;
        public delegate* unmanaged[Cdecl]<int, void> InvokeStart;
        public delegate* unmanaged[Cdecl]<int, float, void> InvokeUpdate;
        public delegate* unmanaged[Cdecl]<int, float, void> InvokeLateUpdate;
        public delegate* unmanaged[Cdecl]<int, int, uint, void> InvokeContact;
        public delegate* unmanaged[Cdecl]<int, byte*, uint, void> InvokeEvent;
        public delegate* unmanaged[Cdecl]<float, void> BeginFrame;
    }

    public static class InteropVersion
    {
        // ScriptInterop.h の kScriptInteropVersion と同じ値にする
        public const int Value = 4;
    }
}
