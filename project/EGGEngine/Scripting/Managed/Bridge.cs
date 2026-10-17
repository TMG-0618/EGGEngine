// ============================================================
// Bridge.cs
//   C++ エンジンから呼ばれる入口。
//   ・ゲームスクリプト(GameScripts.dll)を「破棄できる読み込み口」に読み込む / 破棄する(再コンパイル時の差し替え)
//   ・Component の派生クラスを探して、型名とフィールド一覧を C++ に渡す
//   ・C++ の ScriptComponent 1つにつき、C# のインスタンスを1つ作って Start / Update などを呼ぶ
//   スクリプトの例外はここで全部受け止めてログに出す(C++ 側へは絶対に投げない)。
// ============================================================
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.Loader;
using System.Text;
using System.Text.Json;
using EGGEngine.Interop;

namespace EGGEngine
{
    public static unsafe class Bridge
    {
        // ---------------- 読み込み口 ----------------
        private sealed class GameLoadContext : AssemblyLoadContext
        {
            public GameLoadContext() : base("GameScripts", isCollectible: true) { }

            protected override Assembly Load(AssemblyName name)
            {
                // スクリプトが参照する EGGEngine.ScriptCore は、今動いているこのアセンブリを共有する
                Assembly core = typeof(Bridge).Assembly;
                if (name.Name == core.GetName().Name) return core;
                return null;   // それ以外(System.* など)は既定の読み込み口に任せる
            }
        }

        // ---------------- 型ごとの情報 ----------------
        private enum FieldKind { Float, Int, Bool, String, Vector3, GameObject, KeyCode, Color }

        private sealed class FieldEntry
        {
            public FieldInfo Info;
            public FieldKind Kind;
        }

        private sealed class TypeEntry
        {
            public Type Type;
            public List<FieldEntry> Fields = new List<FieldEntry>();
            public Dictionary<string, FieldEntry> FieldMap = new Dictionary<string, FieldEntry>();
            public MethodInfo Start, Update, LateUpdate, OnDestroy;
            public MethodInfo OnTriggerEnter, OnTriggerExit, OnCollisionEnter, OnCollisionExit, OnEvent;
        }

        private sealed class Instance
        {
            public Component Target;
            public TypeEntry Entry;
            public Action Start, Update, LateUpdate, OnDestroy;
            public Action<GameObject> OnTriggerEnter, OnTriggerExit, OnCollisionEnter, OnCollisionExit;
            public Action<string, GameObject> OnEvent;
            public bool Started;
        }

        private static GameLoadContext s_context;
        private static readonly Dictionary<string, TypeEntry> s_types = new Dictionary<string, TypeEntry>();
        private static readonly Dictionary<int, Instance> s_instances = new Dictionary<int, Instance>();
        private static byte[] s_typesJson = Encoding.UTF8.GetBytes("[]");
        private static int s_nextHandle = 1;

        // ============================================================
        // C++ から最初に1回だけ呼ばれる
        // ============================================================
        [UnmanagedCallersOnly]
        public static int Initialize(NativeApi* native, ManagedApi* managed)
        {
            try
            {
                if (native == null || managed == null) return -1;
                if (native->version != InteropVersion.Value || managed->version != InteropVersion.Value) return -2;
                if (native->size != sizeof(NativeApi) || managed->size != sizeof(ManagedApi)) return -3;

                Native.Api = *native;
                Native.Ready = true;

                managed->LoadGameAssembly = &LoadGameAssembly;
                managed->UnloadGameAssembly = &UnloadGameAssembly;
                managed->GetTypesJson = &GetTypesJson;
                managed->CreateInstance = &CreateInstance;
                managed->DestroyInstance = &DestroyInstance;
                managed->SetFields = &SetFields;
                managed->InvokeStart = &InvokeStart;
                managed->InvokeUpdate = &InvokeUpdate;
                managed->InvokeLateUpdate = &InvokeLateUpdate;
                managed->InvokeContact = &InvokeContact;
                managed->InvokeEvent = &InvokeEvent;
                managed->BeginFrame = &BeginFrame;
                return 0;
            }
            catch (Exception e)
            {
                Console.WriteLine(e);
                return -4;
            }
        }

        // ============================================================
        // アセンブリの読み込み / 破棄
        // ============================================================
        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static int LoadGameAssembly(byte* pathUtf8)
        {
            try
            {
                Unload();
                string path = Native.FromUtf8(pathUtf8);
                if (!File.Exists(path))
                {
                    Debug.LogError($"[Script] assembly not found: {path}");
                    return -1;
                }

                // ファイルを掴みっぱなしにしない(再コンパイルで上書きできるように)よう、メモリから読む
                byte[] image = File.ReadAllBytes(path);
                string pdbPath = Path.ChangeExtension(path, ".pdb");
                byte[] symbols = File.Exists(pdbPath) ? File.ReadAllBytes(pdbPath) : null;

                s_context = new GameLoadContext();
                Assembly assembly = symbols != null
                    ? s_context.LoadFromStream(new MemoryStream(image), new MemoryStream(symbols))
                    : s_context.LoadFromStream(new MemoryStream(image));

                Type[] types;
                try
                {
                    types = assembly.GetTypes();
                }
                catch (ReflectionTypeLoadException e)
                {
                    types = e.Types;
                    foreach (Exception le in e.LoaderExceptions) if (le != null) Debug.LogError($"[Script] {le.Message}");
                }

                foreach (Type type in types)
                {
                    if (type == null || !type.IsClass || type.IsAbstract || type.ContainsGenericParameters) continue;
                    if (!typeof(Component).IsAssignableFrom(type)) continue;
                    if (type.GetConstructor(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic, null, Type.EmptyTypes, null) == null)
                    {
                        Debug.LogWarning($"[Script] {type.Name}: 引数なしのコンストラクタが無いので使えません");
                        continue;
                    }
                    if (s_types.ContainsKey(type.Name))
                    {
                        Debug.LogWarning($"[Script] 同じ名前のコンポーネントが複数あります: {type.Name}({type.FullName} は無視します)");
                        continue;
                    }
                    s_types[type.Name] = BuildTypeEntry(type);
                }

                s_typesJson = BuildTypesJson();
                return 0;
            }
            catch (Exception e)
            {
                Debug.LogException(e);
                return -2;
            }
        }

        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void UnloadGameAssembly()
        {
            try { Unload(); }
            catch (Exception e) { Debug.LogException(e); }
        }

        private static void Unload()
        {
            s_instances.Clear();
            s_types.Clear();
            s_typesJson = Encoding.UTF8.GetBytes("[]");
            Time.time = 0.0f;
            Time.frameCount = 0;
            if (s_context == null) return;

            WeakReference alive = UnloadContext();
            for (int i = 0; i < 10 && alive.IsAlive; ++i)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference UnloadContext()
        {
            WeakReference reference = new WeakReference(s_context);
            s_context.Unload();
            s_context = null;
            return reference;
        }

        // ============================================================
        // 型情報
        // ============================================================
        private static TypeEntry BuildTypeEntry(Type type)
        {
            TypeEntry entry = new TypeEntry { Type = type };

            // フィールド: 基底(Component)より下で宣言されたものを、基底側から順に
            List<Type> chain = new List<Type>();
            for (Type t = type; t != null && t != typeof(Component); t = t.BaseType) chain.Insert(0, t);
            foreach (Type t in chain)
            {
                foreach (FieldInfo f in t.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                {
                    if (f.IsInitOnly || f.IsLiteral || f.IsDefined(typeof(NonSerializedAttribute), false)) continue;
                    if (f.IsDefined(typeof(HideInInspector), true)) continue;
                    if (f.IsDefined(typeof(CompilerGeneratedAttribute), true)) continue;   // 自動プロパティの裏フィールド
                    bool visible = f.IsPublic || f.IsDefined(typeof(SerializeField), true);
                    if (!visible) continue;
                    if (!TryGetKind(f.FieldType, out FieldKind kind)) continue;
                    if (entry.FieldMap.ContainsKey(f.Name)) continue;
                    FieldEntry fe = new FieldEntry { Info = f, Kind = kind };
                    entry.Fields.Add(fe);
                    entry.FieldMap[f.Name] = fe;
                }
            }

            entry.Start = FindMessage(type, "Start");
            entry.Update = FindMessage(type, "Update");
            entry.LateUpdate = FindMessage(type, "LateUpdate");
            entry.OnDestroy = FindMessage(type, "OnDestroy");
            entry.OnTriggerEnter = FindMessage(type, "OnTriggerEnter", typeof(GameObject));
            entry.OnTriggerExit = FindMessage(type, "OnTriggerExit", typeof(GameObject));
            entry.OnCollisionEnter = FindMessage(type, "OnCollisionEnter", typeof(GameObject));
            entry.OnCollisionExit = FindMessage(type, "OnCollisionExit", typeof(GameObject));
            entry.OnEvent = FindMessage(type, "OnEvent", typeof(string), typeof(GameObject));
            return entry;
        }

        // 名前と引数が一致するメソッドを、派生側から基底側へ探す(private でもよい)
        private static MethodInfo FindMessage(Type type, string name, params Type[] parameters)
        {
            for (Type t = type; t != null && t != typeof(Component); t = t.BaseType)
            {
                MethodInfo m = t.GetMethod(name,
                    BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly,
                    null, parameters, null);
                if (m != null && m.ReturnType == typeof(void) && !m.ContainsGenericParameters) return m;
            }
            return null;
        }

        private static bool TryGetKind(Type t, out FieldKind kind)
        {
            if (t == typeof(float)) { kind = FieldKind.Float; return true; }
            if (t == typeof(int)) { kind = FieldKind.Int; return true; }
            if (t == typeof(bool)) { kind = FieldKind.Bool; return true; }
            if (t == typeof(string)) { kind = FieldKind.String; return true; }
            if (t == typeof(Vector3)) { kind = FieldKind.Vector3; return true; }
            if (t == typeof(GameObject)) { kind = FieldKind.GameObject; return true; }
            if (t == typeof(KeyCode)) { kind = FieldKind.KeyCode; return true; }
            if (t == typeof(Color)) { kind = FieldKind.Color; return true; }
            kind = FieldKind.Float;
            return false;
        }

        private static string KindName(FieldKind kind) => kind switch
        {
            FieldKind.Float => "float",
            FieldKind.Int => "int",
            FieldKind.Bool => "bool",
            FieldKind.String => "string",
            FieldKind.Vector3 => "Vector3",
            FieldKind.GameObject => "GameObject",
            FieldKind.KeyCode => "KeyCode",
            FieldKind.Color => "Color",
            _ => "float",
        };

        // [{"name":"Player","fields":[{"name":"speed","type":"float","default":5}, ...]}, ...]
        private static byte[] BuildTypesJson()
        {
            using MemoryStream stream = new MemoryStream();
            using (Utf8JsonWriter w = new Utf8JsonWriter(stream))
            {
                w.WriteStartArray();
                foreach (TypeEntry entry in s_types.Values)
                {
                    object defaults = null;
                    try
                    {
                        defaults = Activator.CreateInstance(entry.Type, nonPublic: true);   // フィールドの初期値を読むための仮インスタンス
                    }
                    catch (Exception e)
                    {
                        Debug.LogError($"[Script] {entry.Type.Name} のコンストラクタで例外: {e.InnerException?.Message ?? e.Message}");
                    }

                    w.WriteStartObject();
                    w.WriteString("name", entry.Type.Name);
                    w.WriteStartArray("fields");
                    foreach (FieldEntry f in entry.Fields)
                    {
                        w.WriteStartObject();
                        w.WriteString("name", f.Info.Name);
                        w.WriteString("type", KindName(f.Kind));
                        w.WritePropertyName("default");
                        WriteValue(w, f.Kind, defaults != null ? f.Info.GetValue(defaults) : null);
                        w.WriteEndObject();
                    }
                    w.WriteEndArray();
                    w.WriteEndObject();
                }
                w.WriteEndArray();
            }
            return stream.ToArray();
        }

        private static void WriteValue(Utf8JsonWriter w, FieldKind kind, object value)
        {
            switch (kind)
            {
                case FieldKind.Float: w.WriteNumberValue(value is float f ? f : 0.0f); break;
                case FieldKind.Int: w.WriteNumberValue(value is int i ? i : 0); break;
                case FieldKind.Bool: w.WriteBooleanValue(value is bool b && b); break;
                case FieldKind.String: w.WriteStringValue(value as string ?? string.Empty); break;
                case FieldKind.Vector3:
                    {
                        Vector3 v = value is Vector3 vv ? vv : Vector3.zero;
                        w.WriteStartArray(); w.WriteNumberValue(v.x); w.WriteNumberValue(v.y); w.WriteNumberValue(v.z); w.WriteEndArray();
                        break;
                    }
                case FieldKind.GameObject: w.WriteNumberValue(value is GameObject g ? g.id : 0u); break;
                case FieldKind.KeyCode: w.WriteNumberValue(value is KeyCode k ? (int)k : 0); break;
                case FieldKind.Color:
                    {
                        Color c = value is Color cc ? cc : Color.white;
                        w.WriteStartArray(); w.WriteNumberValue(c.r); w.WriteNumberValue(c.g); w.WriteNumberValue(c.b); w.WriteNumberValue(c.a); w.WriteEndArray();
                        break;
                    }
            }
        }

        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static int GetTypesJson(byte* buffer, int capacity)
        {
            try
            {
                byte[] json = s_typesJson;
                if (buffer != null && capacity > 0)
                {
                    int count = Math.Min(json.Length, capacity - 1);
                    Marshal.Copy(json, 0, (IntPtr)buffer, count);
                    buffer[count] = 0;
                }
                return json.Length;
            }
            catch (Exception e)
            {
                Debug.LogException(e);
                return 0;
            }
        }

        // ============================================================
        // インスタンス
        // ============================================================
        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static int CreateInstance(byte* typeNameUtf8, uint ownerId)
        {
            string typeName = string.Empty;
            try
            {
                typeName = Native.FromUtf8(typeNameUtf8);
                if (!s_types.TryGetValue(typeName, out TypeEntry entry)) return 0;

                Component target = (Component)Activator.CreateInstance(entry.Type, nonPublic: true);
                int handle = s_nextHandle++;
                if (s_nextHandle <= 0) s_nextHandle = 1;
                target.ownerId = ownerId;
                target.handle = handle;

                Instance inst = new Instance
                {
                    Target = target,
                    Entry = entry,
                    Start = Bind<Action>(entry.Start, target),
                    Update = Bind<Action>(entry.Update, target),
                    LateUpdate = Bind<Action>(entry.LateUpdate, target),
                    OnDestroy = Bind<Action>(entry.OnDestroy, target),
                    OnTriggerEnter = Bind<Action<GameObject>>(entry.OnTriggerEnter, target),
                    OnTriggerExit = Bind<Action<GameObject>>(entry.OnTriggerExit, target),
                    OnCollisionEnter = Bind<Action<GameObject>>(entry.OnCollisionEnter, target),
                    OnCollisionExit = Bind<Action<GameObject>>(entry.OnCollisionExit, target),
                    OnEvent = Bind<Action<string, GameObject>>(entry.OnEvent, target),
                };
                s_instances[handle] = inst;
                return handle;
            }
            catch (Exception e)
            {
                Debug.LogError($"[Script] {typeName} を作れませんでした: {(e.InnerException ?? e)}");
                return 0;
            }
        }

        private static T Bind<T>(MethodInfo method, object target) where T : Delegate
        {
            if (method == null) return null;
            return (T)Delegate.CreateDelegate(typeof(T), target, method);
        }

        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void DestroyInstance(int handle)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst)) return;
            try
            {
                if (inst.Started) inst.OnDestroy?.Invoke();
            }
            catch (Exception e) { Report(inst, "OnDestroy", e); }
            s_instances.Remove(handle);
            if (s_instances.Count == 0)
            {
                Time.time = 0.0f;   // Play が終わった(全部消えた)ら時間を戻す
                Time.frameCount = 0;
            }
        }

        // C++ 側(Inspector / シーンファイル)の値をフィールドへ入れる
        //   {"speed":5,"offset":[0,1,0],"target":12,"jumpKey":57,"tint":[1,1,1,1]}
        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void SetFields(int handle, byte* jsonUtf8)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst)) return;
            try
            {
                using JsonDocument doc = JsonDocument.Parse(Native.FromUtf8(jsonUtf8));
                if (doc.RootElement.ValueKind != JsonValueKind.Object) return;
                foreach (JsonProperty p in doc.RootElement.EnumerateObject())
                {
                    if (!inst.Entry.FieldMap.TryGetValue(p.Name, out FieldEntry f)) continue;
                    try
                    {
                        if (TryConvert(f.Kind, p.Value, out object value)) f.Info.SetValue(inst.Target, value);
                    }
                    catch (Exception e)
                    {
                        Debug.LogWarning($"[Script] {inst.Entry.Type.Name}.{p.Name} に値を入れられませんでした: {e.Message}");
                    }
                }
            }
            catch (Exception e) { Report(inst, "SetFields", e); }
        }

        private static bool TryConvert(FieldKind kind, JsonElement e, out object value)
        {
            value = null;
            switch (kind)
            {
                case FieldKind.Float:
                    if (e.ValueKind != JsonValueKind.Number) return false;
                    value = e.GetSingle(); return true;
                case FieldKind.Int:
                    if (e.ValueKind != JsonValueKind.Number) return false;
                    value = e.TryGetInt32(out int i) ? i : (int)e.GetDouble(); return true;
                case FieldKind.Bool:
                    if (e.ValueKind != JsonValueKind.True && e.ValueKind != JsonValueKind.False) return false;
                    value = e.GetBoolean(); return true;
                case FieldKind.String:
                    if (e.ValueKind != JsonValueKind.String) return false;
                    value = e.GetString() ?? string.Empty; return true;
                case FieldKind.Vector3:
                    if (e.ValueKind != JsonValueKind.Array || e.GetArrayLength() != 3) return false;
                    value = new Vector3(e[0].GetSingle(), e[1].GetSingle(), e[2].GetSingle()); return true;
                case FieldKind.GameObject:
                    if (e.ValueKind != JsonValueKind.Number) return false;
                    value = GameObject.FromId(e.GetUInt32()); return true;
                case FieldKind.KeyCode:
                    if (e.ValueKind != JsonValueKind.Number) return false;
                    value = (KeyCode)e.GetInt32(); return true;
                case FieldKind.Color:
                    if (e.ValueKind != JsonValueKind.Array || e.GetArrayLength() != 4) return false;
                    value = new Color(e[0].GetSingle(), e[1].GetSingle(), e[2].GetSingle(), e[3].GetSingle()); return true;
            }
            return false;
        }

        // ============================================================
        // メッセージ呼び出し
        // ============================================================
        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void InvokeStart(int handle)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst) || inst.Started) return;
            inst.Started = true;
            try { inst.Start?.Invoke(); }
            catch (Exception e) { Report(inst, "Start", e); }
        }

        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void InvokeUpdate(int handle, float dt)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst) || inst.Update == null) return;
            Time.deltaTime = dt;
            try { inst.Update(); }
            catch (Exception e) { Report(inst, "Update", e); }
        }

        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void InvokeLateUpdate(int handle, float dt)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst) || inst.LateUpdate == null) return;
            Time.deltaTime = dt;
            try { inst.LateUpdate(); }
            catch (Exception e) { Report(inst, "LateUpdate", e); }
        }

        // kind: 0 = TriggerEnter, 1 = TriggerExit, 2 = CollisionEnter, 3 = CollisionExit
        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void InvokeContact(int handle, int kind, uint otherId)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst)) return;
            Action<GameObject> target = kind switch
            {
                0 => inst.OnTriggerEnter,
                1 => inst.OnTriggerExit,
                2 => inst.OnCollisionEnter,
                3 => inst.OnCollisionExit,
                _ => null,
            };
            if (target == null) return;
            try { target(GameObject.FromId(otherId)); }
            catch (Exception e) { Report(inst, "OnTrigger/OnCollision", e); }
        }

        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void InvokeEvent(int handle, byte* nameUtf8, uint senderId)
        {
            if (!s_instances.TryGetValue(handle, out Instance inst) || inst.OnEvent == null) return;
            try { inst.OnEvent(Native.FromUtf8(nameUtf8), GameObject.FromId(senderId)); }
            catch (Exception e) { Report(inst, "OnEvent", e); }
        }

        // 1フレームに1回、最初のコンポーネントを動かす前に呼ばれる
        [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
        private static void BeginFrame(float dt)
        {
            Time.deltaTime = dt;
            Time.time += dt;
            Time.frameCount++;
        }

        private static void Report(Instance inst, string where, Exception e)
        {
            Debug.LogError($"[Script] {inst.Entry.Type.Name}.{where} で例外: {e}");
        }

        // ============================================================
        // スクリプトから使う補助
        // ============================================================
        internal static T FindComponent<T>(uint ownerId) where T : Component
        {
            foreach (Instance inst in s_instances.Values)
            {
                if (inst.Target.ownerId == ownerId && inst.Target is T typed) return typed;
            }
            return null;
        }

        internal static List<T> FindAllComponents<T>() where T : Component
        {
            List<T> result = new List<T>();
            foreach (Instance inst in s_instances.Values)
            {
                if (inst.Target is T typed) result.Add(typed);
            }
            return result;
        }

        // テスト・デバッグ用: 今いくつインスタンスがあるか
        internal static int InstanceCount => s_instances.Count;
    }
}
