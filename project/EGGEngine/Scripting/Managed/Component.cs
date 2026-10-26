// ============================================================
// Component.cs
//   C# で書くコンポーネントの基底クラス(Unity の MonoBehaviour 相当)。
//
//   public class Player : Component
//   {
//       public float speed = 5.0f;          // public なフィールドは Inspector に出る
//
//       void Start()  { }                   // Play 開始時に1回
//       void Update() { }                   // 毎フレーム(経過秒は Time.deltaTime)
//   }
//
//   呼ばれるメソッド(必要なものだけ書けばよい。private でもよい):
//     Start() / Update() / LateUpdate() / OnDestroy()
//     OnTriggerEnter(GameObject other) / OnTriggerExit(GameObject other)
//     OnCollisionEnter(GameObject other) / OnCollisionExit(GameObject other)
//     OnEvent(string name, GameObject sender)
// ============================================================
using System;
using System.Collections.Generic;

namespace EGGEngine
{
    public class Component
    {
        internal uint ownerId;
        internal int handle;
        private GameObject gameObject_;

        public GameObject gameObject => gameObject_ ??= new GameObject(ownerId);
        public Transform transform => gameObject.transform;
        public string name => gameObject.name;
        public string tag => gameObject.tag;
        public bool CompareTag(string t) => gameObject.CompareTag(t);

        // 同じオブジェクトに付いている C# コンポーネントを探す(無ければ null)
        public T GetComponent<T>() where T : Component => Bridge.FindComponent<T>(ownerId);

        // シーン中の T 型の C# コンポーネントを全部集める(Unity の FindObjectsOfType と同じ)。
        // 削除待ち / 非アクティブのオブジェクトのものも入るので、必要なら gameObject.activeInHierarchy で絞る
        public static List<T> FindObjectsOfType<T>() where T : Component => Bridge.FindAllComponents<T>();

        // 同じオブジェクトの C++ 動作コンポーネント(MoveAction / TransformAnimation など)を動かす。詳しくは GameObject.ExecuteAction
        public bool ExecuteAction(string label, float value = 1.0f) => gameObject.ExecuteAction(label, value);
        public bool PlayAnimation(string label = "TransformAnimation") => gameObject.PlayAnimation(label);
        public bool StopAnimation(string label = "TransformAnimation") => gameObject.StopAnimation(label);
        // 同じオブジェクトのサウンドのコンポーネントを 1 回動かす。音を直接鳴らすときは Audio.Play
        public bool PlaySound(string label = "PlaySound") => gameObject.PlaySound(label);
        public bool StopSound(string label = "StopSound") => gameObject.StopSound(label);
        public bool SetSoundVolume(string label = "SoundVolume") => gameObject.SetSoundVolume(label);

        // 名前つきのイベントを送る(全コンポーネントの OnEvent と、エンジン側の TriggerEvent などに届く)
        public unsafe void RaiseEvent(string eventName)
        {
            if (!Native.Ready || string.IsNullOrEmpty(eventName)) return;
            fixed (byte* p = Native.Utf8(eventName)) Native.Api.RaiseEvent(p, ownerId);
        }

        // original(と子孫)を複製して position に出す。複製のコンポーネントの Start はこの中で呼ばれる
        public static unsafe GameObject Instantiate(GameObject original, Vector3 position)
        {
            if (!Native.Ready || original is null) return null;
            Interop.NativeVector3 v = new Interop.NativeVector3(position);
            return GameObject.FromId(Native.Api.Instantiate(original.id, &v));
        }

        // オブジェクト(と子孫)を消す。実際の削除はフレームの区切りで行われる
        public static unsafe void Destroy(GameObject target)
        {
            if (!Native.Ready || target is null) return;
            Native.Api.Destroy(target.id);
        }

        // ゲーム中に使うカメラを、カメラ番号(CameraComponent の cameraIndex)で切り替える
        public static unsafe void SetActiveCamera(int cameraIndex)
        {
            if (Native.Ready) Native.Api.SetActiveCamera(cameraIndex);
        }

        public override string ToString() => $"{GetType().Name} on {gameObject}";
    }

    // private / protected のフィールドを Inspector に出したいときに付ける
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class SerializeField : Attribute { }

    // public でも Inspector に出したくないフィールドに付ける
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class HideInInspector : Attribute { }
}
