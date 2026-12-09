#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneMath.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    // ============================================================
    // GameObject : シーン上の1オブジェクトへの「持ち手(ハンドル)」
    //   実体のデータは SceneData 内の SceneObjectData。
    //   vector が再確保されても壊れないよう、ポインタでなく id で持ち、
    //   アクセスのたびに Find する。
    // ============================================================
    class GameObject {
    public:
        GameObject() = default;
        GameObject(SceneData* data, uint32_t id) : data_(data), id_(id) {}

        bool IsValid() const { return Data() != nullptr; }   // 削除されたら false
        uint32_t GetId() const { return id_; }

        // 同じシーンの別オブジェクトへの持ち手を作る(ターゲット指定などに使う)
        GameObject WithId(uint32_t id) const { return GameObject(data_, id); }

        const std::string& GetName() const { static const std::string kEmpty; auto* d = Data(); return d ? d->name : kEmpty; }
        const std::string& GetTag() const { static const std::string kEmpty; auto* d = Data(); return d ? d->tag : kEmpty; }
        // 表示しているモデルのファイル ("resources/player.fbx" など。モデル無しなら空)
        const std::string& GetModelPath() const { static const std::string kEmpty; auto* d = Data(); return d ? d->modelPath : kEmpty; }
        // 表示するモデルを差し替える (次の描画の前に読み込む。同じパスの物は使い回す)
        //   "primitive:Ring?outerRadius=1&innerRadius=0.8" のように、プリミティブの設定も変えられる
        void SetModelPath(const std::string& path) { if (auto* d = Data()) d->modelPath = path; }
        // 当たり判定 (コライダー) の設定。center はオブジェクトのローカル座標
        const std::vector<ColliderData>& GetColliders() const { static const std::vector<ColliderData> kEmpty; auto* d = Data(); return d ? d->colliders : kEmpty; }

        // 有効フラグ。false の間は描画されず、(RunsWhenInactive でない)コンポーネントは動かず、トリガー判定も受けない
        void SetTag(const std::string& tag) { if (auto* d = Data()) d->tag = tag; }

        bool IsActive() const { auto* d = Data(); return d && d->active; }
        void SetActive(bool active) { if (auto* d = Data()) d->active = active; }
        // 自分と、親・その親… が全部有効か(Play 中に実際に動く / 見えるのはこれが true のとき)
        bool IsActiveInHierarchy() const { auto* d = Data(); return d && data_->IsActiveInHierarchy(*d); }

        // 自分と子孫(子・孫…)の有効フラグをまとめて切り替える
        void SetActiveRecursive(bool active);

        // 親(いなければ無効な持ち手)
        GameObject GetParent() const { auto* d = Data(); return (d && d->parentId != 0) ? GameObject(data_, d->parentId) : GameObject(); }

        // 直接の子 (ヒエラルキーの順)
        std::vector<GameObject> GetChildren() const {
            std::vector<GameObject> children;
            if (!data_ || id_ == 0) return children;
            for (const auto& o : data_->objects) if (o.parentId == id_ && o.id != id_) children.push_back(GameObject(data_, o.id));
            return children;
        }

        // 同じシーンから、タグが一致するオブジェクトを全部探す(ヒエラルキーの順)
        std::vector<GameObject> FindAllWithTag(const std::string& tag) const {
            std::vector<GameObject> found;
            if (data_ && !tag.empty()) {
                for (const auto& o : data_->objects) if (o.tag == tag) found.push_back(GameObject(data_, o.id));
            }
            return found;
        }

        // 同じシーンから、タグが一致する最初のオブジェクトを探す(無ければ無効な持ち手)
        GameObject FindWithTag(const std::string& tag) const;

        // 同じシーンから、名前が一致する最初のオブジェクトを探す(無ければ無効な持ち手)
        GameObject FindWithName(const std::string& name) const;

        // 自分の子孫 (子・孫…) から、名前が一致する最初のオブジェクトを探す(無ければ無効な持ち手)。
        // 同じ名前の部品を持つキャラクターが複数いても、自分の部品だけを探せる
        GameObject FindInChildren(const std::string& name) const;

        // ---- ローカル(親からの相対。親がいなければワールドと同じ) ----
        Vector3 GetPosition() const { auto* d = Data(); return d ? d->translate : Vector3{ 0.0f, 0.0f, 0.0f }; }
        Vector3 GetRotation() const { auto* d = Data(); return d ? d->GetEulerDegrees() : Vector3{ 0.0f, 0.0f, 0.0f }; }   // オイラー角 (度)
        Quaternion GetRotationQuaternion() const { auto* d = Data(); return d ? d->rotation : Quaternion::IdentityQuaternion(); }
        Vector3 GetScale()    const { auto* d = Data(); return d ? d->scale : Vector3{ 1.0f, 1.0f, 1.0f }; }

        void SetPosition(const Vector3& v) { if (auto* d = Data()) d->translate = v; }
        void SetRotation(const Vector3& v) { if (auto* d = Data()) d->SetEulerDegrees(v); }     // オイラー角 (度)
        void SetRotationQuaternion(const Quaternion& q) { if (auto* d = Data()) d->SetRotation(q); }
        // 自分の軸 (ローカル) で回す (オイラー角を足すのと違い、ジンバルロックしない)
        void Rotate(const Quaternion& delta) { if (auto* d = Data()) d->SetRotation(Quaternion::Multiply(d->rotation, delta)); }
        void SetScale(const Vector3& v) { if (auto* d = Data()) d->scale = v; }

        void Translate(const Vector3& delta) {
            if (auto* d = Data()) { d->translate.x += delta.x; d->translate.y += delta.y; d->translate.z += delta.z; }
        }

        // ---- ワールド(親を辿った結果) ----
        // 関節の姿勢 (JointComponent が書き込む)
        void SetJointState(const SceneObjectData::JointState& state) { if (auto* d = Data()) d->joint = state; }
        SceneObjectData::JointState GetJointState() const { auto* d = Data(); return d ? d->joint : SceneObjectData::JointState{}; }
        uint32_t GetParentId() const { auto* d = Data(); return d ? d->parentId : 0; }

        Matrix4x4 GetWorldMatrix() const;
        Vector3 GetWorldPosition() const {
            return Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, GetWorldMatrix());
        }
        // ワールド座標で位置を指定する(親がいれば、親からの相対位置に変換して保存する)
        void SetWorldPosition(const Vector3& worldPos);

        // このオブジェクトに付いている「動作コンポーネント(ActionComponent)」の名前一覧。
        // 同じ型が複数ある場合は 2つ目以降に "#2", "#3" が付く。 例: "MoveAction", "MoveAction#2"
        // KeyInput の target 選択肢に使う。(実装は ComponentRegistry の後ろ)
        std::vector<std::string> GetActionLabels() const;

    private:
        SceneObjectData* Data() const { return data_ ? data_->Find(id_) : nullptr; }

        SceneData* data_ = nullptr;
        uint32_t id_ = 0;
    };

    // ============================================================
    // IEventSink : シーンの機能への窓口(SceneObjectManager が実装する)
    //   コンポーネントは Play 中、これを通してイベント送信・カメラ切り替えを行う
    // ============================================================
    class Component;
    class SceneData;

    // カメラと追う相手の間をふさいでいる物 (IEventSink::QueryOccluders の結果)
    struct OccluderInfo {
        uint32_t id = 0;
        Matrix4x4 worldToBox{};     // ワールド座標 → モデルの外枠の箱の中の座標 (箱の中が -1〜1)
        float enter = 0.0f;         // カメラ → 相手の線の上で、箱に入る所 / 出る所 (0 = カメラ、1 = 相手)
        float exit = 0.0f;
        bool containsEye = false;   // カメラが箱の中にある
    };

    class IEventSink {
    public:
        virtual ~IEventSink() = default;
        // 名前つきの通知を、全コンポーネントとゲーム側コード(SetEventHandler)へ配る
        virtual void RaiseEvent(const std::string& name, GameObject sender) = 0;
        // ゲーム中に使うカメラを、カメラ番号(CameraComponent::cameraIndex)で切り替える
        virtual void SetActiveCamera(int cameraIndex) = 0;

        // ---- Play 中のオブジェクト生成 / 削除(プレハブ的な使い方) ----
        // sourceId のオブジェクト(と子孫)を、コライダー・コンポーネントごと複製して worldPosition に出す。
        // 複製は有効(active)になり、コンポーネントの Start はこの中で呼ばれる。失敗時は無効な持ち手を返す。
        virtual GameObject Instantiate(uint32_t /*sourceId*/, const Vector3& /*worldPosition*/) { return GameObject(); }
        // オブジェクト(と子孫)を消す。すぐ無効になり、実際の削除はフレームの区切りで行われる。
        virtual void Destroy(uint32_t /*objectId*/) {}
        // そのオブジェクトに付いている実行中コンポーネントの一覧(無ければ nullptr)
        virtual const std::vector<Component*>* GetComponents(uint32_t /*objectId*/) { return nullptr; }

        // ---- UI ----
        // rootId 以下(自分と子孫)のボタンだけを操作対象にする(オプション画面などを開いたとき用)。
        // rootId が無効(非表示)になると自動で解除され、選択は returnButtonId のボタンへ戻る。
        // rootId 以下にボタンが1つも無ければ何もしない。
        virtual void FocusUI(uint32_t /*rootId*/, uint32_t /*returnButtonId*/) {}

        // レイ (origin から direction へ maxDistance まで) と、シーンのコライダー (トリガー以外) の一番手前の交点。
        // ignoreTreeId のオブジェクトとその子孫には当てない (自分の体を除く用)
        virtual bool Raycast(const Vector3& /*origin*/, const Vector3& /*direction*/, float /*maxDistance*/,
            uint32_t /*ignoreTreeId*/, Vector3& /*outPoint*/, Vector3& /*outNormal*/) { return false; }

        // center を中心、halfExtents を半分の大きさとする箱が、シーンのコライダー (トリガー以外) に重なっているか。
        // ignoreTreeId のオブジェクトとその子孫は除く。Rigidbody を使わずに自前で動くキャラクターの「壁・床」判定用
        virtual bool OverlapSolid(const Vector3& /*center*/, const Vector3& /*halfExtents*/, uint32_t /*ignoreTreeId*/) { return false; }

        // オブジェクトのモデルの色 (テクスチャに掛ける。a = 濃さ) を変える。エフェクトを薄くして消すときなど。
        // ※モデルは modelPath ごとに 1 つなので、同じ modelPath のオブジェクトは全部同じ色になる
        virtual void SetModelColor(uint32_t /*objectId*/, const Vector4& /*color*/) {}

        // 今のゲーム用カメラ (CameraComponent) が付いているオブジェクトの id (無ければ 0)。画面の位置に直す演出に使う
        virtual uint32_t GetActiveCameraObject() { return 0; }

        // objectId のオブジェクト (か、その子・孫) のモデルが、前のフレームでカメラに映っていたか (視錐台カリングの結果)。
        //   画面の外の物の見た目の動き (アニメーション・揺れなど) を止めて軽くするのに使う
        virtual bool IsObjectVisible(uint32_t /*objectId*/) { return true; }

        // Play 中のシーンのデータ (環境・平行光源・ポストプロセスの設定をスクリプトから変える RenderSettings 用)。無ければ nullptr
        //   ここを書き換えると、次のフレームから描画に反映される (Play を止めると元に戻る)
        virtual SceneData* GetPlaySceneData() { return nullptr; }

        // eye (カメラ) から target (追う相手) への線をふさいでいる、モデルのある物 (モデルの外枠の箱で調べる)。
        //   ignoreTreeId とその子孫・相手を中に含む物 (床・部屋のような大きな物)・UI は除く。tag が空でなければ、そのタグの物だけ
        virtual void QueryOccluders(const Vector3& /*eye*/, const Vector3& /*target*/, uint32_t /*ignoreTreeId*/,
            const std::string& /*tag*/, std::vector<OccluderInfo>& /*out*/) {}
        // rootId とその子孫のモデルを全部囲む、ワールドの箱 (モデルが 1 つも無ければ false)
        virtual bool GetTreeBounds(uint32_t /*rootId*/, Vector3& /*outMin*/, Vector3& /*outMax*/) { return false; }

        // ---- 分割 (Fracture コンポーネント) ----
        // 名前とモデルのパスだけのオブジェクトを、Play 中に足す (親なし・コンポーネントなし・有効)。失敗時は無効な持ち手
        virtual GameObject CreateObject(const std::string& /*name*/, const std::string& /*modelPath*/) { return GameObject(); }
        // piecePath ("fracture:p0;...|元のパス") の切り方で元のモデルを切り分けて覚え、破片の数を返す。
        // 破片ごとの中心と、外枠の半分の大きさ (どちらもオブジェクトのローカル) を入れる。切れなければ 0
        virtual int PrepareFracture(const std::string& /*piecePath*/, std::vector<Vector3>& /*centers*/,
            std::vector<Vector3>& /*halfSizes*/) { return 0; }
    };

    // ============================================================
    // Component : 動きの部品。Unity の MonoBehaviour 相当
    // ============================================================
    class Component {
    public:
        virtual ~Component() = default;

        virtual void Start() {}                     // Play 開始時に1回(siblings はこの時点で使える)
        virtual void Update(float /*dt*/) {}        // Play 中、毎フレーム(dt は秒)
        virtual void LateUpdate(float /*dt*/) {}    // 全コンポーネントの Update が終わった後(追従カメラなど)

        // パラメータ一覧の公開(保存・読み込み・Inspector 表示に使われる)
        virtual void Reflect(PropertyVisitor& v) = 0;

        // ---- トリガー / イベントのフック(必要なものだけ override する) ----
        virtual void OnTriggerEnter(GameObject /*other*/) {}    // トリガーコライダーに重なった瞬間
        virtual void OnTriggerExit(GameObject /*other*/) {}     // 重なりが解けた瞬間
        virtual void OnCollisionEnter(GameObject /*other*/) {}  // 非トリガーコライダー同士が接触した瞬間
        virtual void OnCollisionExit(GameObject /*other*/) {}   // 非トリガーコライダー同士の接触が解けた瞬間
        virtual void OnEvent(const std::string& /*name*/, GameObject /*sender*/) {}   // 誰かが Raise したイベント
        virtual bool RunsWhenInactive() const { return false; } // true: 無効(非表示)中も Update / イベント受信を続ける
        virtual bool RunsWhenPaused() const { return false; }   // true: ポーズ中も Update を続ける(UI のボタンなど)

        void Raise(const std::string& name) { if (events && !name.empty()) events->RaiseEvent(name, owner); }
        IEventSink* events = nullptr;           // Play 中に SceneObjectManager が設定する

        // ---- Play 中のオブジェクト生成 / 削除 / 他オブジェクトのコンポーネント取得 ----
        GameObject Instantiate(uint32_t sourceId, const Vector3& worldPosition) {
            return events ? events->Instantiate(sourceId, worldPosition) : GameObject();
        }
        void Destroy(GameObject target) { if (events) events->Destroy(target.GetId()); }
        template <class T>
        T* FindComponent(GameObject target) const {
            const std::vector<Component*>* list = events ? events->GetComponents(target.GetId()) : nullptr;
            if (!list) return nullptr;
            for (Component* c : *list) {
                if (auto* typed = dynamic_cast<T*>(c)) return typed;
            }
            return nullptr;
        }

        GameObject owner;                       // このコンポーネントが付いているオブジェクト
        std::string typeName;                   // 登録名("MoveAction" など)
        std::vector<Component*> siblings;       // 同じオブジェクトに付いている全コンポーネント(Play 中のみ)
    };

    // ============================================================
    // ActionComponent : 「値(-1〜+1)を受け取って何かをする」部品の基底
    //   入力(KeyInput など)から Execute が呼ばれる。自分では入力を読まない。
    //   → 移動・回転・ジャンプ…の「何をするか」だけをここに書く
    // ============================================================
    class ActionComponent : public Component {
    public:
        // value : 入力の強さ(キーなら -1 / 0 / +1、スティックなら連続値)
        // dt    : 秒。毎フレーム呼ばれる動作は value * speed * dt のように使う
        virtual void Execute(float value, float dt) = 0;
    };

    // ============================================================
    // ComponentRegistry : 「名前 → 生成関数」の登録簿
    // ============================================================
    class ComponentRegistry {
    public:
        static ComponentRegistry& Get() { static ComponentRegistry r; return r; }

        template <class T>
        void Register(const std::string& type) {
            if (factories_.count(type)) return;   // 二重登録は無視
            factories_[type] = []() -> std::unique_ptr<Component> { return std::make_unique<T>(); };
            isAction_[type] = std::is_base_of_v<ActionComponent, T>;
            order_.push_back(type);
        }

        // 型を使わずに生成関数で登録する(C# スクリプトのように、実行中に増減するもの用)。登録できたら true
        bool RegisterFactory(const std::string& type, std::function<std::unique_ptr<Component>()> factory, bool isAction = false);

        // 登録を外す(C# スクリプトの読み込み直し用)
        void Unregister(const std::string& type);

        std::unique_ptr<Component> Create(const std::string& type) const;

        bool IsRegistered(const std::string& type) const { return factories_.count(type) != 0; }

        bool IsAction(const std::string& type) const;

        const std::vector<std::string>& Types() const { return order_; }

        // Add Component の見出し ("カメラ" "UI" など)。決めていなければ空
        void SetCategory(const std::string& type, const std::string& category) { categories_[type] = category; }
        std::string CategoryOf(const std::string& type) const {
            auto it = categories_.find(type);
            return it != categories_.end() ? it->second : std::string();
        }

    private:
        std::map<std::string, std::function<std::unique_ptr<Component>()>> factories_;
        std::map<std::string, bool> isAction_;
        std::vector<std::string> order_;
        std::map<std::string, std::string> categories_;
    };


} // namespace EGGEngine
