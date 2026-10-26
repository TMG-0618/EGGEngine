// ============================================================
// GameObject.cs / Transform
//   シーン上のオブジェクトへの「持ち手」。実体のデータは C++ 側(SceneData)にあり、
//   ここではオブジェクト id だけを持って、アクセスのたびに C++ に問い合わせる。
// ============================================================
using System;

namespace EGGEngine
{
    public sealed unsafe class GameObject : IEquatable<GameObject>
    {
        internal readonly uint id;
        private Transform transform_;

        internal GameObject(uint id) { this.id = id; }

        // id 0 は「存在しない」。null として扱えるように null を返す
        internal static GameObject FromId(uint id) => id == 0 ? null : new GameObject(id);

        public uint instanceId => id;

        // 削除されていない(シーンに存在する)か。 if (target) と書いても同じ
        public bool isValid => Native.Ready && id != 0 && Native.Api.IsValid(id) != 0;
        public static implicit operator bool(GameObject go) => go is not null && go.isValid;

        public string name => Native.ReadString(Native.Api.GetName, id);
        public string tag => Native.ReadString(Native.Api.GetTag, id);
        public bool CompareTag(string t) => tag == t;

        // 自分の有効フラグ / 親を含めて有効か
        public bool activeSelf => Native.Ready && Native.Api.IsActive(id) != 0;
        public bool activeInHierarchy => Native.Ready && Native.Api.IsActiveInHierarchy(id) != 0;
        public unsafe void SetActive(bool value)
        {
            if (Native.Ready) Native.Api.SetActive(id, value ? 1 : 0);
        }

        public Transform transform => transform_ ??= new Transform(this);

        // このオブジェクトに付いている C# コンポーネントを探す(無ければ null)
        public T GetComponent<T>() where T : Component => Bridge.FindComponent<T>(id);

        // このオブジェクトに付いている C++ の動作コンポーネント(MoveAction / RotateAction /
        // TransformAnimation / SwitchCamera など)を動かす。KeyInput がやっていることをコードから行う。
        //   label : コンポーネント名。同じものが2つ以上あるときは "MoveAction#2" のように番号を付ける
        //   value : 強さ(-1〜1)。TransformAnimation は 1 で再生、-1 で停止
        // 見つかって実行できたら true
        public bool ExecuteAction(string label, float value = 1.0f)
        {
            if (!Native.Ready || string.IsNullOrEmpty(label)) return false;
            fixed (byte* p = Native.Utf8(label)) return Native.Api.ExecuteAction(id, p, value, Time.deltaTime) != 0;
        }

        // TransformAnimation(Animation ウィンドウで作ったキーフレーム)を再生 / 停止する
        public bool PlayAnimation(string label = "TransformAnimation") => ExecuteAction(label, 1.0f);
        public bool StopAnimation(string label = "TransformAnimation") => ExecuteAction(label, -1.0f);

        // サウンドのコンポーネント (PlaySound / StopSound / SoundVolume) を 1 回動かす (Inspector の when に関係なく。delay は効く)。
        // 同じものが 2 つ以上あるときは "PlaySound#2" のように番号を付ける。毎フレーム呼んでも毎回動く
        public bool PlaySound(string label = "PlaySound") => TriggerSound(label);
        public bool StopSound(string label = "StopSound") => TriggerSound(label);
        public bool SetSoundVolume(string label = "SoundVolume") => TriggerSound(label);
        private bool TriggerSound(string label)
        {
            bool found = ExecuteAction(label, 1.0f);
            if (found) ExecuteAction(label, 0.0f);      // すぐ離す (次に呼んだときもまた動くように)
            return found;
        }

        // 名前 / タグでシーンからオブジェクトを探す(見つからなければ null)
        public static unsafe GameObject Find(string name) => FromId(Native.FindBy(Native.Api.FindByName, name));
        public static unsafe GameObject FindWithTag(string tag) => FromId(Native.FindBy(Native.Api.FindWithTag, tag));

        public bool Equals(GameObject other) => other is not null && other.id == id;
        public override bool Equals(object obj) => obj is GameObject g && Equals(g);
        public override int GetHashCode() => (int)id;
        public static bool operator ==(GameObject a, GameObject b)
        {
            if (a is null) return b is null;
            return a.Equals(b);
        }
        public static bool operator !=(GameObject a, GameObject b) => !(a == b);
        public override string ToString() => $"{name} (#{id})";
    }

    public sealed unsafe class Transform
    {
        private readonly GameObject gameObject_;
        internal Transform(GameObject owner) { gameObject_ = owner; }

        private uint Id => gameObject_.id;

        public GameObject gameObject => gameObject_;

        // ワールド座標(親がいれば、親を辿った結果)
        public unsafe Vector3 position
        {
            get => Native.GetVector(Native.Api.GetWorldPosition, Id, Vector3.zero);
            set => Native.SetVector(Native.Api.SetWorldPosition, Id, value);
        }

        // 親からの相対座標(親がいなければ position と同じ)
        public unsafe Vector3 localPosition
        {
            get => Native.GetVector(Native.Api.GetLocalPosition, Id, Vector3.zero);
            set => Native.SetVector(Native.Api.SetLocalPosition, Id, value);
        }

        // 回転(度)。このエンジンはオイラー角で持っているので、そのまま読み書きする。
        // 親の回転は含まない(localEulerAngles と同じ値)
        public unsafe Vector3 eulerAngles
        {
            get => Native.GetVector(Native.Api.GetRotation, Id, Vector3.zero);
            set => Native.SetVector(Native.Api.SetRotation, Id, value);
        }
        public Vector3 localEulerAngles { get => eulerAngles; set => eulerAngles = value; }

        public unsafe Vector3 localScale
        {
            get => Native.GetVector(Native.Api.GetScale, Id, Vector3.one);
            set => Native.SetVector(Native.Api.SetScale, Id, value);
        }

        // 親からの相対座標で動かす
        public void Translate(Vector3 delta) => localPosition = localPosition + delta;
        public void Translate(float x, float y, float z) => Translate(new Vector3(x, y, z));

        // 度で回す
        public void Rotate(Vector3 eulerDelta) => eulerAngles = eulerAngles + eulerDelta;
        public void Rotate(float x, float y, float z) => Rotate(new Vector3(x, y, z));
    }
}
