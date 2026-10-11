// ============================================================
// Native.cs
//   C++ 側の関数表(NativeApi)を、C# から呼びやすい形に包む内部ヘルパー。
//   スクリプトを書く人がこのクラスを直接使う必要はない。
// ============================================================
using System;
using System.Text;
using EGGEngine.Interop;

namespace EGGEngine
{
    internal static unsafe class Native
    {
        internal static NativeApi Api;
        internal static bool Ready;

        // C# の文字列 → NUL 終端の UTF-8
        internal static byte[] Utf8(string s)
        {
            s ??= string.Empty;
            byte[] bytes = new byte[Encoding.UTF8.GetByteCount(s) + 1];
            Encoding.UTF8.GetBytes(s, 0, s.Length, bytes, 0);
            return bytes;
        }

        // NUL 終端の UTF-8 → C# の文字列
        internal static string FromUtf8(byte* p)
        {
            if (p == null) return string.Empty;
            return System.Runtime.InteropServices.Marshal.PtrToStringUTF8((IntPtr)p) ?? string.Empty;
        }

        internal static void Log(int level, string message)
        {
            if (!Ready || Api.Log == null)
            {
                Console.WriteLine(message);
                return;
            }
            fixed (byte* p = Utf8(message)) Api.Log(level, p);
        }

        // GetName / GetTag のような「バッファに書いて長さを返す」関数から文字列を取り出す
        internal static string ReadString(delegate* unmanaged[Cdecl]<uint, byte*, int, int> fn, uint id)
        {
            if (!Ready || fn == null) return string.Empty;
            byte* small = stackalloc byte[256];
            int length = fn(id, small, 256);
            if (length <= 0) return string.Empty;
            if (length < 256) return Encoding.UTF8.GetString(small, length);
            byte[] large = new byte[length + 1];
            fixed (byte* p = large)
            {
                int written = fn(id, p, large.Length);
                return Encoding.UTF8.GetString(p, Math.Min(written, large.Length - 1));
            }
        }

        internal static Vector3 GetVector(delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> fn, uint id, Vector3 fallback)
        {
            if (!Ready || fn == null) return fallback;
            NativeVector3 v = new NativeVector3(fallback);
            fn(id, &v);
            return v.ToVector3();
        }

        internal static void SetVector(delegate* unmanaged[Cdecl]<uint, NativeVector3*, void> fn, uint id, Vector3 value)
        {
            if (!Ready || fn == null) return;
            NativeVector3 v = new NativeVector3(value);
            fn(id, &v);
        }

        internal static uint FindBy(delegate* unmanaged[Cdecl]<byte*, uint> fn, string text)
        {
            if (!Ready || fn == null || string.IsNullOrEmpty(text)) return 0;
            fixed (byte* p = Utf8(text)) return fn(p);
        }

        internal static bool Flag(delegate* unmanaged[Cdecl]<int, int> fn, int value)
        {
            return Ready && fn != null && fn(value) != 0;
        }
    }
}
