// ============================================================
// EngineServices.cs : Input / Time / Debug / SceneManager
// ============================================================
using System;

namespace EGGEngine
{
    // キーボードのキー(値は DirectInput の DIK_ コード)
    public enum KeyCode
    {
        None = 0,
        Escape = 0x01,
        Alpha1 = 0x02, Alpha2 = 0x03, Alpha3 = 0x04, Alpha4 = 0x05, Alpha5 = 0x06,
        Alpha6 = 0x07, Alpha7 = 0x08, Alpha8 = 0x09, Alpha9 = 0x0A, Alpha0 = 0x0B,
        Backspace = 0x0E, Tab = 0x0F,
        Q = 0x10, W = 0x11, E = 0x12, R = 0x13, T = 0x14, Y = 0x15, U = 0x16, I = 0x17, O = 0x18, P = 0x19,
        Return = 0x1C, LeftControl = 0x1D,
        A = 0x1E, S = 0x1F, D = 0x20, F = 0x21, G = 0x22, H = 0x23, J = 0x24, K = 0x25, L = 0x26,
        LeftShift = 0x2A,
        Z = 0x2C, X = 0x2D, C = 0x2E, V = 0x2F, B = 0x30, N = 0x31, M = 0x32,
        RightShift = 0x36, LeftAlt = 0x38, Space = 0x39,
        F1 = 0x3B, F2 = 0x3C, F3 = 0x3D, F4 = 0x3E, F5 = 0x3F, F6 = 0x40, F7 = 0x41, F8 = 0x42, F9 = 0x43, F10 = 0x44,
        F11 = 0x57, F12 = 0x58,
        RightControl = 0x9D, RightAlt = 0xB8,
        UpArrow = 0xC8, LeftArrow = 0xCB, RightArrow = 0xCD, DownArrow = 0xD0,
    }

    // ゲームパッドのボタン(値は XInput のビット)
    [Flags]
    public enum GamePadButton
    {
        None = 0,
        DPadUp = 0x0001, DPadDown = 0x0002, DPadLeft = 0x0004, DPadRight = 0x0008,
        Start = 0x0010, Back = 0x0020,
        LeftThumb = 0x0040, RightThumb = 0x0080,
        LeftShoulder = 0x0100, RightShoulder = 0x0200,
        A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000,
    }

    public static unsafe class Input
    {
        private const float kDeadZone = 0.2f;

        public static bool GetKey(KeyCode key) => Native.Flag(Native.Api.GetKey, (int)key);
        public static bool GetKeyDown(KeyCode key) => Native.Flag(Native.Api.GetKeyDown, (int)key);
        public static bool GetKeyUp(KeyCode key) => Native.Flag(Native.Api.GetKeyUp, (int)key);

        // 0 = 左, 1 = 右, 2 = ホイール
        public static bool GetMouseButton(int button) => Native.Flag(Native.Api.GetMouseButton, button);
        public static bool GetMouseButtonDown(int button) => Native.Flag(Native.Api.GetMouseButtonDown, button);
        public static bool GetMouseButtonUp(int button) => Native.Flag(Native.Api.GetMouseButtonUp, button);

        public static bool gamePadConnected => Native.Ready && Native.Api.IsGamePadConnected() != 0;
        public static bool GetButton(GamePadButton button) => Native.Flag(Native.Api.GetGamePadButton, (int)button);
        public static bool GetButtonDown(GamePadButton button) => Native.Flag(Native.Api.GetGamePadButtonDown, (int)button);
        public static bool GetButtonUp(GamePadButton button) => Native.Flag(Native.Api.GetGamePadButtonUp, (int)button);

        private static float Axis(int index) => Native.Ready ? Native.Api.GetGamePadAxis(index) : 0.0f;
        public static Vector2 leftStick => new Vector2(Axis(0), Axis(1));
        public static Vector2 rightStick => new Vector2(Axis(2), Axis(3));
        public static float leftTrigger => Axis(4);
        public static float rightTrigger => Axis(5);

        // "Horizontal" / "Vertical" : 矢印キー・WASD・左スティックをまとめた -1〜1 の値
        public static float GetAxisRaw(string axisName)
        {
            float value = 0.0f;
            if (axisName == "Horizontal")
            {
                if (GetKey(KeyCode.LeftArrow) || GetKey(KeyCode.A)) value -= 1.0f;
                if (GetKey(KeyCode.RightArrow) || GetKey(KeyCode.D)) value += 1.0f;
                float stick = Axis(0);
                if (MathF.Abs(stick) > kDeadZone) value += stick;
            }
            else if (axisName == "Vertical")
            {
                if (GetKey(KeyCode.DownArrow) || GetKey(KeyCode.S)) value -= 1.0f;
                if (GetKey(KeyCode.UpArrow) || GetKey(KeyCode.W)) value += 1.0f;
                float stick = Axis(1);
                if (MathF.Abs(stick) > kDeadZone) value += stick;
            }
            return Mathf.Clamp(value, -1.0f, 1.0f);
        }
        public static float GetAxis(string axisName) => GetAxisRaw(axisName);
    }

    public static class Time
    {
        // 前のフレームからの経過秒(Update / LateUpdate の中で使う)
        public static float deltaTime { get; internal set; }
        // Play を始めてからの経過秒
        public static float time { get; internal set; }
        public static int frameCount { get; internal set; }
    }

    public static class Debug
    {
        public static void Log(object message) => Native.Log(0, message?.ToString() ?? "null");
        public static void LogWarning(object message) => Native.Log(1, message?.ToString() ?? "null");
        public static void LogError(object message) => Native.Log(2, message?.ToString() ?? "null");
        public static void LogException(Exception e) => Native.Log(2, e?.ToString() ?? "null");
    }

    public static unsafe class SceneManager
    {
        // シーンを名前で切り替える(コードのシーン名 / データシーン名)。次フレームの先頭で切り替わる
        public static void LoadScene(string sceneName)
        {
            if (!Native.Ready || string.IsNullOrEmpty(sceneName)) return;
            fixed (byte* p = Native.Utf8(sceneName)) Native.Api.LoadScene(p);
        }

        // シーン遷移を付けて切り替える(transition = エディタの Scene Transition で作った遷移の名前)
        public static void LoadScene(string sceneName, string transition)
        {
            if (string.IsNullOrEmpty(transition)) { LoadScene(sceneName); return; }
            LoadScene(sceneName + "|" + transition);
        }
    }
}
