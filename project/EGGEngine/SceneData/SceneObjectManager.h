#pragma once
// ============================================================
// SceneObjectManager : SceneData(データ) → Model + WorldTransform(実体) の同期役
//   Sync() を毎フレーム呼ぶだけで、追加/削除/移動が全部反映される。
//   → エディタは SceneData を書き換えるだけでよい。
//
//   Play 中はさらに:
//     ・コンポーネントの実行(UpdateComponents)
//     ・トリガーコライダーの重なり判定(OnTriggerEnter / Exit)
//     ・イベントの配信(RaiseEvent / SetEventHandler)
//     ・ゲーム用カメラの選択と適用(ApplyActiveCamera)
//
//   UI(UIComponents.h の UIImage / UIText / UIButton):
//     ・Sync で、画面に出す部品の位置・大きさ・画像を求める(編集中も Play 中も)
//     ・Draw で描画を予約し、シーンの描画が全部終わった後に一番手前へ描かれる
//     ・Play 中は、マウス / 矢印キーによるボタンの選択と決定を行う
//
//   PBR(MaterialComponent.h の Material):
//     ・Material を付けた物は、Sync でマテリアルの定数とテクスチャを用意し、Draw で PBR で描く
//     ・環境 (映り込み・環境光)・背景 (Skybox)・露出 / トーンマップは SceneData::environment (Environment が GPU 側)
// ============================================================
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "SceneData.h"
#include "EGGEngine/Model/Model.h"                  // ★パスは環境に合わせて
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/SceneData/SceneMath.h"
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/CameraComponents.h"
#include "EGGEngine/Particle/ParticleSystem.h"
#include "EGGEngine/Component/RigidbodyComponent.h"
#include "EGGEngine/Renderer/PBR/PBRTypes.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Collision/Collision.h"
#include "EGGEngine/Math/Frustum/Frustum.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Sprite/Sprite.h"
#include "EGGEngine/UI/UIPlatform.h"
#include "EGGEngine/UI/UINeonLine.h"
#include "EGGEngine/Component/UINeonLineComponent.h"
#include "EGGEngine/Component/PostEffectComponent.h"
#include "EGGEngine/Component/WeatherComponents.h"
#include "EGGEngine/Renderer/Weather/RainRenderer.h"
#include "EGGEngine/Component/WaterComponents.h"
#include "EGGEngine/Renderer/Water/WaterRenderer.h"
#include "EGGEngine/Renderer/Water/WaterSplash.h"
#include "EGGEngine/Component/CameraRigComponents.h"
#include "EGGEngine/Model/Fracture.h"

namespace EGGEngine {
    class PostEffectAsset;
}

namespace EGGEngine {

    class SceneObjectManager : public IEventSink {
    public:
        void Sync(const SceneData& data);

        void Draw(const Camera& camera, Light& light);

        // ============================================================
        // UI
        // ============================================================

        // 画面上の UI 部品1つ分の範囲(基準解像度 1280 x 720 のピクセル)
        struct UIRect {
            Vector2 center{ 0.0f, 0.0f };
            Vector2 halfSize{ 0.0f, 0.0f };         // 拡大率を掛けた後の半分の大きさ
            float rotation = 0.0f;                  // ラジアン(画面上で時計回りが正)
            Vector2 scale{ 1.0f, 1.0f };            // 親を含めた拡大率
            bool isText = false;
        };

        // id のオブジェクトの表示範囲(UIImage があればその範囲、無ければ UIText の範囲)。表示されていなければ false
        bool GetUIRect(uint32_t id, UIRect& out) const;
        // 文字表示アニメーションを先頭から再生する (旧シーンAPIとの互換)
        void RestartTextAppear(uint32_t objectId);

        // UIButton の移る先: fromId のボタンから (moveX, moveY) の方向(上 = (0,-1)、右 = (1,0) …)へ移るボタン。無ければ 0。
        //   outExplicit : navUp などで指定された先なら true(自動で選んだなら false)
        //   Play 中でなくても使える(エディタの矢印表示用)。同じ画面(UIScreen)の中のボタンから探す
        uint32_t FindUINavigation(uint32_t fromId, int moveX, int moveY, bool* outExplicit = nullptr);

        // point(基準解像度のピクセル)にある、一番手前の UI 部品の id(無ければ 0)
        uint32_t PickUI(const Vector2& point) const;

        bool HasUI() const { return !uiElements_.empty(); }

        // エディタで選択中のオブジェクト。編集中、無効(Active オフ)の UI は邪魔にならないよう隠すが、
        // 選択中のオブジェクトを含む無効な UI だけは表示する(非表示の画面を選んで編集できるように)
        void SetEditorFocus(uint32_t id) { editorFocus_ = id; }
        // エディタで表示する画面(UIScreen)。startOpen がオフの画面は、ここに入っているか選択中のときだけ見える
        void SetEditorScreenPreview(const std::vector<uint32_t>& ids) { editorScreenPreview_ = ids; }

        // ============================================================
        // 当たり判定 (コライダー) の表示
        //   Draw のたびに LineRenderer へ線を積み、ゲーム画面に直接描く (エディタの Gizmos メニューで切り替え)
        // ============================================================
        enum class ColliderGizmoMode {
            Off,                // 表示しない (Release の既定)
            AttackAndSelected,  // 攻撃 (タグ PlayerAttack / BossAttack) と、エディタで選択中のオブジェクトだけ (Debug の既定)
            All,                // すべてのコライダー
        };
        static void SetColliderGizmoMode(ColliderGizmoMode mode);
        static ColliderGizmoMode GetColliderGizmoMode();

        // ============================================================
        // 視錐台カリング : カメラに映らない物 (モデルの外枠が視錐台の完全に外) を描かない。
        //   影は、影の範囲 (光から見た正射影の箱) の外の物を描かない。既定でオン
        // ============================================================
        struct CullingStats {
            int drawn = 0, culled = 0;              // 本体 (前のフレーム)
            int shadowDrawn = 0, shadowCulled = 0;  // 平行光源の影
        };
        static void SetFrustumCulling(bool enabled);
        static bool GetFrustumCulling();
        static const CullingStats& GetCullingStats();

        // ---------------- 天気 (Rain コンポーネント) ----------------
        // 濡れた見た目の値 (シーンのカメラの定数で送る。DataScene::Update がカメラに入れる)
        const WeatherGpu& GetWeatherGpu() const { return weatherGpu_; }
        // 水たまり (Puddle コンポーネント。カメラに近い順に PuddleSetGpu::kMaxPuddles 個まで)
        const PuddleSetGpu& GetPuddleSetGpu() const { return puddleSet_; }

        // レイとモデルの面の一番手前の交点 (水たまりを地形に合わせるときなどに使う)
        //   onlyTreeId が 0 でなければ、そのオブジェクトと子孫のモデルだけ。ignoreTreeId のオブジェクトと子孫は除く
        bool RaycastModels(const Vector3& origin, const Vector3& direction, float maxDistance,
            uint32_t onlyTreeId, uint32_t ignoreTreeId, Vector3& outPoint, Vector3& outNormal);
        /// <summary>線の太さ (ピクセル)。選択中のオブジェクトはこれより少し太く描く</summary>
        static void SetColliderGizmoThickness(float thickness);
        static float GetColliderGizmoThickness();
        /// <summary>
        /// エディタで UI (Canvas の中身) を表示するか。3D のオブジェクトを触るときに UI が邪魔なら隠す (Ctrl + U)。
        /// エディタだけの設定 (ゲームには関係ない。Release では常に表示)
        /// </summary>
        static void SetUIVisible(bool visible);
        static bool IsUIVisible();

        // UI を描く(通常は Draw が予約するので、直接呼ぶ必要はない)
        void DrawUI();

        // ============================================================
        // Play(コンポーネント実行)
        // ============================================================

        // SceneData の components から実体を作って Start。以後 UpdateComponents で毎フレーム動く。
        void StartPlay(SceneData& data);

        void StopPlay();

        bool IsPlaying() const { return playing_; }

        template <class T>
        T* GetComponent(uint32_t ownerId) {
            auto it = groups_.find(ownerId);
            if (it == groups_.end()) return nullptr;
            for (Component* component : it->second) {
                if (auto* typed = dynamic_cast<T*>(component)) return typed;
            }
            return nullptr;
        }

        // ============================================================
        // Play 中のオブジェクト生成 / 削除
        // ============================================================

        // sourceId のオブジェクト(と子孫)を複製して worldPosition に出す。複製は有効(active)になる。
        // コンポーネントはこの場で作って Start まで済ませるので、戻り値に対してすぐ FindComponent できる。
        // (Update / イベントを受け取り始めるのは、次のフレームの区切りから)
        GameObject Instantiate(uint32_t sourceId, const Vector3& worldPosition) override;

        // オブジェクト(と子孫)を消す。すぐ無効(非表示・停止)になり、実体の削除はフレームの区切りで行う。
        // (コンポーネントの Update / OnEvent の途中から呼んでも安全)
        void Destroy(uint32_t objectId) override;

        const std::vector<Component*>* GetComponents(uint32_t objectId) override;
        bool Raycast(const Vector3& origin, const Vector3& direction, float maxDistance,
            uint32_t ignoreTreeId, Vector3& outPoint, Vector3& outNormal) override;
        bool OverlapSolid(const Vector3& center, const Vector3& halfExtents, uint32_t ignoreTreeId) override;
        void SetModelColor(uint32_t objectId, const Vector4& color) override;

        // ============================================================
        // モデルのアニメーション (ModelAnimator コンポーネント)
        //   編集中は、ModelAnimator の設定 (previewInEditor) でプレビュー再生する。Play 中は実行中のコンポーネントの時間で動く
        // ============================================================
        struct AnimationPreviewInfo {
            std::string clip;           // 再生中のアニメーションの名前
            float time = 0.0f;          // 今の時間 (秒)
            float duration = 0.0f;      // 長さ (秒)
            float sampleRate = 0.0f;    // 1 秒のフレーム数 (FBX のフレームレート)
            uint32_t frameCount = 0;
            bool playing = false;
            bool runtime = false;       // true = Play 中のコンポーネントの状態
        };
        // id のオブジェクトのアニメーションの状態。ボーン付きのモデル + アニメーションが無ければ false
        bool GetAnimationPreview(uint32_t id, AnimationPreviewInfo& out);
        // 時間を指定する (編集中のプレビュー / Play 中のコンポーネント)。止めてから動かす
        void SetAnimationPreviewTime(uint32_t id, float time);
        // 再生 / 一時停止 (終わっていたら最初から)
        void SetAnimationPreviewPlaying(uint32_t id, bool playing);

        // パーティクル (ParticleEmitter / ParticleField)。編集中も動く (プレビューは「Particles」ウィンドウで操作)
        ParticleSystem& GetParticleSystem() { return particles_; }

        // rootId 以下のボタンだけを操作対象にする(UIButton の Show が呼ぶ)。
        // rootId が非表示になると自動で解除され、選択は returnButtonId へ戻る。
        void FocusUI(uint32_t rootId, uint32_t returnButtonId) override;

        // Play 中に Inspector で変えたパラメータを、実行中のコンポーネントへ反映する。
        //   componentIndex : SceneObjectData::components 内の番号
        // (位置や速度などの実行時の状態はそのまま。Reflect で公開している値だけが上書きされる)
        void ReloadComponentParams(uint32_t ownerId, size_t componentIndex, const nlohmann::json& params);

        // Sync より前に呼ぶ(動かした結果を同じフレームで描画に反映するため)
        //   Update → トリガー判定 → LateUpdate の順
        void UpdateComponents(float dt);

        // ============================================================
        // イベント
        // ============================================================

        // ゲーム側のコード(コンポーネントではないクラス)がイベントを受け取る窓口
        //   例: handler = [](const std::string& name, GameObject sender) { if (name == "Goal") ...; };
        void SetEventHandler(std::function<void(const std::string&, GameObject)> handler) {
            eventHandler_ = std::move(handler);
        }

        void RaiseEvent(const std::string& name, GameObject sender) override;

        // ============================================================
        // ゲーム用カメラ
        // ============================================================

        // カメラ番号で切り替える(その番号の CameraComponent が無ければ何もしない)
        void SetActiveCamera(int cameraIndex) override;

        int GetActiveCameraIndex() const { return activeCamera_ ? activeCamera_->GetCameraIndex() : -1; }
        // 今のゲーム用カメラのオブジェクト (IEventSink。DamagePopup / HitEffect が画面の位置に直すのに使う)
        uint32_t GetActiveCameraObject() override { return activeCamera_ ? activeCamera_->owner.GetId() : 0u; }
        // 前のフレームでカメラに映っていたか (そのオブジェクトか、子・孫のモデルのどれか)。スクリプトの GameObject.isVisible
        bool IsObjectVisible(uint32_t objectId) override;
        // Play 中のシーンのデータ (スクリプトの RenderSettings が環境・光・ポストプロセスを変える)
        SceneData* GetPlaySceneData() override { return playData_; }
        // カメラ → 相手の線をふさいでいる物 (モデルの外枠の箱。CameraRig の透かす・粒子化・内側へ入る用)
        void QueryOccluders(const Vector3& eye, const Vector3& target, uint32_t ignoreTreeId,
            const std::string& tag, std::vector<OccluderInfo>& out) override;
        bool GetTreeBounds(uint32_t rootId, Vector3& outMin, Vector3& outMax) override;
        // 分割 (Fracture) : 破片のオブジェクトを足す / 元のモデルを切り分けて覚える
        GameObject CreateObject(const std::string& name, const std::string& modelPath) override;
        int PrepareFracture(const std::string& piecePath, std::vector<Vector3>& centers, std::vector<Vector3>& halfSizes) override;

        // Play 中、アクティブな CameraComponent の姿勢・画角を camera に反映して true を返す。
        // カメラが無い / Play 中でない場合は何もせず false(呼び出し側は従来のカメラ処理を続ける)
        // ★デバッグカメラ使用中はこれを呼ばない(デバッグカメラが優先で、ゲーム用カメラには干渉しない)
        bool ApplyActiveCamera(Camera& camera);

        // ---- エディタの Camera View ウィンドウ (別のカメラでシーンを見る) ----
        struct ViewCameraInfo {
            uint32_t id = 0;
            std::string name;
            bool starting = false;      // 最初に使うカメラ (isStarting)
        };
        // CameraComponent を持つオブジェクトの一覧 (Play 中は Play 中のシーン)
        std::vector<ViewCameraInfo> ListViewCameras() const;
        // 最初に使うカメラのオブジェクト (isStarting の物。無ければ一覧の最初。無ければ 0)
        uint32_t FindStartingCameraObject() const;
        // objectId のカメラの位置・向き・画角を camera に入れる (camera.aspectRatio はそのまま使う)。TransferMatrix はしない
        bool ComputeViewCamera(uint32_t objectId, Camera& camera) const;
        // camera でシーンをもう一度描く (モデル・スカイボックスだけ。影はゲームの画面と同じ物を使う)。
        //   UI・ポストエフェクト・パーティクル・水・雨・線は描かない。Draw の後 (同じフレーム) に呼ぶ
        void DrawView(const Camera& camera, Light& light);

        // ============================================================

        // シーン終了時。GPU が止まっている(または十分待った)状態で呼ぶ
        void Clear();

        // モデルのローカルAABB(ピック・コライダー自動フィット用)
        bool GetLocalBounds(const std::string& modelPath, Vector3& outMin, Vector3& outMax) const;
        // そのオブジェクトが今描いているモデル (Voxelize で作り直した物も) の外枠。モデルが無ければ false
        bool GetInstanceBounds(uint32_t id, Vector3& outMin, Vector3& outMax) const;

        // モデルのローカル座標のレイで、モデルの面の上の点を求める (ジョイントのアンカーをエディタで動かす用)。
        // 面に当たればその点、当たらなければ (nearestIfMiss のとき) レイに一番近い面の上の点
        bool PickModelSurface(const std::string& modelPath, const Vector3& localOrigin, const Vector3& localDirection,
            bool nearestIfMiss, Vector3& outPoint, Vector3& outNormal) const;

    private:
        struct Instance {
            Model* model = nullptr;
            std::unique_ptr<WorldTransform> wt;
            std::string loadedPath;
            std::string pendingPath;                  // Voxelize の設定をいじっている途中 : 手が止まるまで作り直さない
            double pendingSince = 0.0;
            SceneObjectData last;
            bool applied = false;
            WorldTransform* parentWt = nullptr;   // 現在設定している親
            bool active = true;                   // SceneObjectData::active の反映(Play 中は非表示にする)
            bool moved = false;                   // 今回の Sync で行列を更新したか(子の再計算判定用)
            bool visible = true;                  // 前の Draw でカメラの視錐台に入っていたか (視錐台カリング)
            // ---- ボーン付きモデルのアニメーション ----
            std::unique_ptr<SkinnedModelInstance> skin;   // 動かした頂点 (このオブジェクト専用)
            AnimationPlayer preview;                      // 編集中のプレビューの再生状態
            const Model* previewModel = nullptr;          // preview を作ったときのモデル (差し替えたら作り直す)
            bool previewStarted = false;
            bool previewAuto = false;                     // previewInEditor の前回の値 (切り替えたときだけ再生 / 停止する)
            // ---- PBR (Material コンポーネントを付けているときだけ) ----
            struct PBRState {
                Microsoft::WRL::ComPtr<ID3D12Resource> resource;    // PBR::MaterialConstants の定数バッファ
                PBR::MaterialConstants* mapped = nullptr;
                std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> meshResources;
                std::vector<PBR::MaterialConstants*> meshMapped;
                PBR::DrawParams params;
                std::string loadedMaps[5] = { "\x01", "\x01", "\x01", "\x01", "\x01" };   // 読み込んだマップのパス (変わったら読み直す)
                ~PBRState();    // 定数バッファを DirectXCommon に返して使い直す
            };
            std::unique_ptr<PBRState> pbr;
            // ---- 影 (SceneObjectData の castShadows / receiveShadows を Sync で写す) ----
            bool castShadows = true;
            bool receiveShadows = true;
            // ---- UI の中の 3D (親のどこかに UI があるモデル。SyncUI で毎フレーム決める) ----
            bool inUI = false;                    // true = 3D のシーンには描かず、UI の順番で UI カメラから描く
            std::unique_ptr<WorldTransform> uiWt; // UI 空間 (1 = 1 ピクセル、y は上向き) での姿勢
        };
        // 半透明で描くか (モデルのブレンドモード・色の α か、Material の baseColor の α)
        static bool IsInstanceTransparent(const Instance& inst);
        struct Grave { int framesLeft; std::unique_ptr<Instance> inst; };

        static constexpr int kGraveFrames = 4;   // フレーム数バッファ(2〜3 in flight + 余裕)

        static bool Differs(const SceneObjectData& a, const SceneObjectData& b);

        // ★WorldTransform の API に合わせて調整する場所
        static void ApplyTransform(WorldTransform& wt, const SceneObjectData& o);

        Model* GetOrLoadModel(const std::string& path);

        // objectId のオブジェクトの components から実体を作り、out に積む(Start はまだ呼ばない)
        std::vector<Component*> CreateComponents(uint32_t objectId, std::vector<std::unique_ptr<Component>>& out);

        // 予約されていた削除と、生成されたコンポーネントの合流をまとめて行う。
        // runtime_ を走査していない「フレームの区切り」でだけ呼ぶこと。
        void FlushPending();

        // 削除済み / 無効(RunsWhenInactive でない)なコンポーネントは動かさない
        static bool CanRun(const Component& c);

        // 開始カメラ(isStarting)があればそれ。無ければカメラ番号が一番小さいもの
        void ChooseStartingCamera();

        // ---------------- シーンコライダー判定 ----------------
        // Inspector の AABB / Sphere 設定をワールド形状に変換し、移植済み
        // Collision クラスで全ペア判定する。回転AABBは外接AABBとして扱う。
        struct WorldCollider {
            bool trigger = false;
            bool sphere = false;
            bool capsule = false;
            CollisionShapes::AABB aabb{};
            CollisionShapes::Sphere ball{};
            // Capsule : 芯の線分 (ワールド) と半径。線分から半径以内が当たりの範囲
            Vector3 segmentStart{ 0.0f, 0.0f, 0.0f };
            Vector3 segmentEnd{ 0.0f, 0.0f, 0.0f };
            float capsuleRadius = 0.0f;
            // Cylinder : 縦向き (ワールド Y) の円柱。真ん中の位置・半径・高さの半分。
            //            (円柱を知らない処理のために、aabb にも外接する箱を入れておく)
            bool cylinder = false;
            Vector3 cylinderCenter{ 0.0f, 0.0f, 0.0f };
            float cylinderRadius = 0.0f;
            float cylinderHalfHeight = 0.0f;
        };
        struct ColliderEntry {
            uint32_t id = 0;
            std::vector<WorldCollider> colliders;
            CollisionShapes::AABB bounds{};     // 全部のコライダーを囲む箱 (離れている組を先に外す)
        };

        static WorldCollider MakeWorldCollider(const ColliderData& c, const Matrix4x4& world);

        // id のオブジェクトを動かす Rigidbody の持ち主 (自分か、一番近い祖先)。無ければ 0。
        // 関節でつないだ足などのコライダーは、この持ち主の体の一部として押し出す
        uint32_t RigidbodyOwner(uint32_t id);

        // 編集中: Joint コンポーネントの設定値から、関節の姿勢 (SceneObjectData::joint) を作る
        void RefreshJointStates(const SceneData& data);

        // ---- カプセル用 ----
        // カプセル同士 / カプセルと他の形の判定は、「カプセルの芯の上で相手に一番近い点」に
        // 同じ半径の球を置いて、球の判定に置き換える (押し出しも球の処理をそのまま使える)
        static Vector3 ClosestPointOnSegment(const Vector3& point, const Vector3& a, const Vector3& b);
        static void ClosestPointsOnSegments(const Vector3& a0, const Vector3& a1, const Vector3& b0, const Vector3& b1,
            Vector3& outA, Vector3& outB);
        static Vector3 ClosestPointOnSegmentToBox(const Vector3& a, const Vector3& b, const CollisionShapes::AABB& box);
        // a / b のうちカプセルのものを、相手に一番近い位置の球に置き換えたコピーを作る
        static void ReduceCapsules(const WorldCollider& a, const WorldCollider& b, WorldCollider& outA, WorldCollider& outB);

        // ---- 円柱用 ----
        // other を円柱 cylinder の外へ押し出す向きと量 (normal は 円柱 → other の向き)。重なっていなければ false。
        // 上下 (上面に乗る / 下面から押し返す) と横 (円の外へ) のうち、押し出す量が少ない方を選ぶ
        static bool SeparateFromCylinder(const WorldCollider& other, const WorldCollider& cylinder, Vector3& normal, float& depth);

        // 1 つのオブジェクトのモデルを描く (アニメーションがあればそのポーズで)
        // worldOverride : 指定すれば inst.wt の代わりにこの姿勢で描く (UI の中の 3D)
        void DrawInstance(uint32_t id, Instance& inst, const Camera& camera, const Light& light,
            const WorldTransform* worldOverride = nullptr);
        // 編集中 : ModelAnimator の設定で、アニメーションのプレビューを進める
        void UpdateAnimationPreviews(float dt);
        // inst を描くときのアニメーション (clip 番号と時間)。アニメーションさせないなら false
        bool GetAnimationPose(uint32_t id, const Instance& inst, int& clip, float& time);

        // 当たり判定の表示 (Draw から呼ぶ)
        void DrawColliderGizmos();
        void DrawCameraAreaGizmos();        // CameraArea の範囲・カメラの位置・レール (編集中のみ)
        void DrawCameraFrustums(float aspect);  // CameraComponent の画角 (見える範囲の四角すい。編集中のみ)
        void DrawEmptyMarkers();            // モデルの無い物 (エンプティ・ライト・カメラ) の印 (編集中のみ。クリックで選べる所)
        void DrawCameraSilhouette(const Camera& camera);   // CameraRig の silhouette : 追う相手の隠れた所
        bool IsInTree(uint32_t id, uint32_t rootId) const;
        // シーンの PointLight コンポーネントを集めて、ライトのポイントライトに入れる (最大 Light::kMaxPointLights 個)
        void ApplyPointLights(Light& light);
        // 編集中 : ポイントライトの位置の印と、届く範囲 (radius) の球を出す
        void DrawPointLightGizmos();
        // シーンの SpotLight コンポーネントを集めて、ライトのスポットライトに入れる (最大 Light::kMaxSpotLights 個)
        void ApplySpotLights(Light& light);
        // 編集中 : スポットライトの光の円錐を出す
        void DrawSpotLightGizmos();

        static bool Overlap(const WorldCollider& a, const WorldCollider& b);

        static CollisionShapes::AABB GetBounds(const WorldCollider& collider);

        // 球を箱の外へ押し出す向きと量(normal は箱 → 球の向き)。
        //   中心が箱の外 : 箱の最も近い点から中心へ向かう方向(球の丸さに沿う)
        //   中心が箱の中 : 一番近い面から外へ。ただし横と縦が同じくらいなら横を優先する
        //                  (横から深くめり込んだだけで、相手の頭の上や足の下へ飛ばないように)
        static void SeparateSphereFromBox(const CollisionShapes::Sphere& ball, const CollisionShapes::AABB& box, Vector3& normal, float& depth);

        // a を normal * depth だけ動かすと重なりが解ける、という向きと量を求める(normal は b → a の向き)
        static bool GetSeparation(const WorldCollider& a, const WorldCollider& b, Vector3& normal, float& depth);

        // 衝突解決用: 押し出し対象になる(トリガーでない)コライダーを持つオブジェクト1つ分
        struct SolidBody {
            uint32_t id = 0;
            RigidbodyComponent* body = nullptr;         // nullptr = 地形(動かない)
            std::vector<WorldCollider> colliders;       // ワールド形状。押し出したら一緒にずらす
            CollisionShapes::AABB bounds{};             // 全コライダーを囲む箱(大まかな判定用)
        };

        // 押し出しの受け持ち(0 = 動かない)
        //   Rigidbody なし  : 動かない(地形)
        //   通常            : 1 / mass(重いほど動かない)
        //   キネマティック  : 地形からは押し出されるが、他の Rigidbody には押されない
        //                     → キネマティックな床は、上に乗った物に押されて沈まない
        static float PushShare(const RigidbodyComponent* self, const RigidbodyComponent* other);

        void MoveSolid(SolidBody& solid, const Vector3& delta);

        // Rigidbody を持つオブジェクトを、コンポーネントの移動 / 重力の後で、他のコライダーの外へ押し出す。
        // Rigidbody の無いコライダーは地形として動かない。
        void ResolveRigidbodyCollisions();

        void UpdateTriggers();

        // 組の両方のオブジェクトのコンポーネントに通知する
        void DispatchTrigger(uint32_t idA, uint32_t idB, bool enter);

        void DispatchCollision(uint32_t idA, uint32_t idB, bool enter);

        // ============================================================
        // UI の内部処理
        // ============================================================

        // 画面に出す部品1つ分(Sync のたびに作り直す。並び順 = 描画順 = 後ろほど手前)
        struct UIElement {
            uint32_t id = 0;
            bool isText = false;
            Vector2 center{ 0.0f, 0.0f };           // 基準解像度のピクセル
            Vector2 size{ 0.0f, 0.0f };             // 拡大率を掛けた後の大きさ
            Vector2 scale{ 1.0f, 1.0f };
            float rotation = 0.0f;                  // ラジアン
            Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
            uint32_t texture = UIPlatform::kInvalidTexture;
            // 文字を 1 文字ずつ描くとき: uiGlyphDraws_ の [glyphStart, glyphStart + glyphCount) を描く (0 個なら丸ごと 1 枚)
            size_t glyphStart = 0;
            size_t glyphCount = 0;
            // UIGauge: 表示する割合(1 = 全部)と、減っていく向き(0 = Left, 1 = Right, 2 = Up, 3 = Down)
            float fill = 1.0f;
            int fillDirection = 0;
            // UIScreen の backdrop(画面全体に重ねる色)。スプライトは UIKey の 2 番を使う
            bool isBackdrop = false;
            int VisualKind() const { return isBackdrop ? 2 : (isText ? 1 : 0); }
            // UIText の縁取り / 影 (縁取りのスプライトは UIKey の 3 番、影は 4 番)
            uint32_t outlineTexture = UIPlatform::kInvalidTexture;
            Vector4 outlineColor{ 0.0f, 0.0f, 0.0f, 1.0f };
            bool shadow = false;
            Vector4 shadowColor{ 0.0f, 0.0f, 0.0f, 0.5f };
            Vector2 shadowOffset{ 0.0f, 0.0f };     // 基準解像度のピクセル (拡大率を掛けた後)
            // UINeonLine (光る線) : uiNeonDraws_ の何番目を描くか (-1 = 光る線ではない)
            int neonIndex = -1;
            // UI の中の 3D モデル (instances_[id] を uiWt と UI カメラで描く)。center / size は画面に映った範囲 (選択用)
            bool model3D = false;
            // マウスの当たり判定に使うか (UIImage の raycastTarget。false なら後ろのボタンを隠さない)
            bool raycastTarget = true;
        };
        // 1 文字ぶんの描画 (位置・大きさは基準解像度のピクセル。動きを足した後の値)
        struct UIGlyphDraw {
            Vector2 center{ 0.0f, 0.0f };
            Vector2 size{ 0.0f, 0.0f };
            float rotation = 0.0f;
            Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
            Vector2 cellPos{ 0.0f, 0.0f };          // テクスチャ上の切り取り範囲
            Vector2 cellSize{ 0.0f, 0.0f };
            uint32_t texture = UIPlatform::kInvalidTexture;
            float fade = 1.0f;                      // 出方 (appear) による透明度 (縁取り・影にも掛ける)
        };
        // (オブジェクト id, 0 = UIImage / 1 = UIText / 2 = UIScreen の backdrop / 3 = UIText の縁取り / 4 = UIText の影)
        using UIKey = std::pair<uint32_t, int>;

        // UIText の文字を描いたテクスチャ(内容が変わったら作り直す)
        struct UITextTexture {
            bool attempted = false;
            std::string text, font;
            int pixelSize = 0;
            bool bold = false;
            int align = 0;
            bool perGlyph = false;                      // true: 文字アトラス (1 文字ずつ動かす用)
            int outline = 0;                            // 縁取りの太さ (ピクセル)
            float letterSpacing = 0.0f, lineSpacing = 0.0f;
            uint32_t handle = UIPlatform::kInvalidTexture;
            uint32_t outlineHandle = UIPlatform::kInvalidTexture;   // 縁取り用 (文字の形を太らせたもの)
            float width = 0.0f, height = 0.0f;
            std::vector<UIPlatform::TextGlyph> glyphs;  // perGlyph のときの文字ごとの位置
            double startTime = 0.0;                     // 出方 (appear) のアニメーションを始めた時刻
        };
        // 使い終わったスプライト / 文字テクスチャ。GPU が使い終わるまで数フレーム待ってから解放する
        struct UIGrave {
            int framesLeft = 0;
            std::unique_ptr<Sprite> sprite;
            uint32_t texture = UIPlatform::kInvalidTexture;
        };
        struct UIFocus { uint32_t rootId = 0; uint32_t returnButtonId = 0; };

        static bool UIContains(const UIElement& e, const Vector2& point);

        // SceneData から、画面に出す UI 部品の一覧(uiElements_)を作る。
        // 画像の読み込み・文字テクスチャの作成もここで行う(描画コマンドを積む前に済ませる必要があるため)
        void SyncUI(const SceneData& data);

        // ---------------- PBR ----------------
        // Material コンポーネントの値から、オブジェクトごとのマテリアル (定数・テクスチャ) を用意する。
        // 使う物があれば環境 (Environment) も更新する。Sync の中 (描画コマンドを積む前) で呼ぶ
        void SyncMaterials(const SceneData& data);

        // ---------------- ポストエフェクト ----------------
        // PostEffect コンポーネントを集めて (順番に並べて)、グラフを読み込む。Sync の中 (描画コマンドを積む前) で呼ぶ
        void SyncPostEffects(const SceneData& data);
        // 集めたエフェクトを、シーンの画面に掛ける (半透明の物の後、UI の前に予約して呼ぶ)
        void RenderPostEffects(const Camera& camera);

        // ---------------- 天気 ----------------
        // Rain コンポーネントを集めて、降らせる雨粒 (rains_) と濡れ具合 (weatherGpu_) を決める。Sync の中で呼ぶ
        void SyncWeather(const SceneData& data);
        // Puddle コンポーネントを集めて、カメラに近い順に puddleSet_ に入れる (SyncWeather から呼ぶ)
        void SyncPuddles(const SceneData& data);
        // 水たまりの形 (編集中のみ、線で)
        void DrawPuddleGizmos();

        // ---------------- 水 (WaterVolume) ----------------
        // WaterVolume を集めて、描く値を作る。歩いた跡の波を進めて GPU に送る。Sync の中で呼ぶ
        void SyncWater(const SceneData& data);
        // 水の箱 (編集中のみ、線で)
        void DrawWaterGizmos();
        // Object の PostEffect のマスク : id のオブジェクト (と子孫) の形を描く
        void DrawPostEffectMask(uint32_t id, bool includeChildren, D3D12_GPU_VIRTUAL_ADDRESS viewProjection, ID3D12PipelineState* pipeline);

        // ---------------- 影 ----------------
        // アニメーション中なら、そのポーズに頂点を動かして返す (アニメーションしていなければ nullptr)
        const SkinnedModelInstance* PrepareSkin(uint32_t id, Instance& inst);
        std::vector<Matrix4x4> fightBoneScratch_;      // FightCharacter のボーンの作業用
        // 影を落とす物を、光から見た奥行きとして描く (Draw の最初)
        void DrawShadowCasters(const Camera& camera, const Vector3& lightDirection);
        // 影を落とす物を、今の描画先 (シャドウマップの 1 面) に描く。lightPosition があれば、range より遠い物は描かない
        void DrawCasterObjects(D3D12_GPU_VIRTUAL_ADDRESS viewProjection, const Vector3* lightPosition = nullptr, float range = 0.0f,
            const Frustum* cull = nullptr);
        // inst のモデルの外枠が、frustum に少しでも入っているか (ボーン付きは動いてはみ出す分を広めに見る)
        static bool InFrustum(const Instance& inst, const Frustum& frustum);
        // 影を落とすポイントライト・スポットライトのシャドウマップを描く
        void DrawLocalShadowCasters();
        // 影を落とすスポットライト / ポイントライトがあるか (シャドウマップを用意するか)
        void GetLocalShadowRequests(const SceneData& data, bool& spot, bool& point);

        static int CanvasOrder(const SceneObjectData& o);

        void RetireUI(std::unique_ptr<Sprite> sprite, uint32_t texture);

        // o に付いている type のコンポーネントの設定値を out に読む。
        // Play 中は実行中のコンポーネント(コードから変えた値を含む)、編集中は保存されている値を使う
        template <class T>
        bool ReadUIComponent(const SceneObjectData& o, const char* type, T& out) {
            for (const auto& cd : o.components) {
                if (cd.type != type) continue;
                if (playing_) {
                    if (T* live = GetComponent<T>(o.id)) { out = *live; return true; }
                }
                JsonReadVisitor reader(cd.params);
                out.Reflect(reader);
                return true;
            }
            return false;
        }

        void PushUIElement(const UIElement& element);
        // ポーズ中か(mode = Pause の UIScreen が開いているか)を調べて GamePause に書く
        void UpdatePauseState();

        // UIText の文字ごとの描画 (位置 + 出方 + 動き) を uiGlyphDraws_ に積む
        void PushTextGlyphs(UIElement& element, const UITextComponent& text, const UITextTexture& cache);

        // UI のアニメーション用の時計 (秒)。エディタで止まっていても進む
        static double UITime();

        void VisitUI(const SceneData& data, const SceneObjectData& o, const Matrix4x4& parentWorld,
            float parentRotation, const Vector2& parentScale, bool hidden,
            const std::unordered_map<uint32_t, std::vector<const SceneObjectData*>>& children,
            std::set<UIKey>& alive, int depth, bool underUI = false, const Matrix4x4* parent3D = nullptr);

        // ---------------- UI の中の 3D ----------------
        //   UI 空間 : x は右、y は上 (UI のピクセルの y を反転した物)、z は奥。1 = 基準解像度の 1 ピクセル。
        //   カメラは画面の真ん中の正面にあり、z = 0 の面がちょうど UI と同じ大きさに映る (奥ほど小さく、遠近感あり)
        static constexpr float kUI3DFovY = 0.6f;
        static float UI3DCameraDistance();
        // UI 空間の点 → 基準解像度のピクセル (カメラの後ろなら false)
        static bool ProjectUI3D(const Vector3& point, Vector2& out);
        Camera& UICamera();

        // ---------------- ボタンの選択 / 決定(Play 中) ----------------
        struct UIButtonEntry { UIButtonComponent* button = nullptr; const UIElement* element = nullptr; };

        static const UIButtonEntry* FindButtonEntry(const std::vector<UIButtonEntry>& entries, uint32_t id);

        // 最初に選ぶボタン: selectedOnStart のもの。無ければ一番上(同じ高さなら左)
        static uint32_t DefaultUIButton(const std::vector<UIButtonEntry>& entries);

        void UpdateUIInput();

        // ---------------- ボタンの移動先 ----------------
        struct UINavCandidate {
            uint32_t id = 0;
            Vector2 center{ 0.0f, 0.0f };
            bool usesKeys = true;
            uint32_t nav[4] = { 0, 0, 0, 0 };   // 指定された移る先(上 / 下 / 左 / 右。0 = 自動)
        };
        // (moveX, moveY) → 0 = 上 / 1 = 下 / 2 = 左 / 3 = 右(どれでもなければ -1)
        static int UINavDirection(int moveX, int moveY);
        static uint32_t NavigateUI(const std::vector<UINavCandidate>& candidates, uint32_t fromId, int moveX, int moveY, bool* outExplicit);
        // id を含む画面(UIScreen を持つ一番近い親)。無ければ 0
        uint32_t UIScreenRootOf(const SceneData& data, uint32_t id) const;

        static constexpr float kDefaultUISize = 100.0f;     // 画像の無い UIImage の大きさ(width / height が 0 のとき)

        std::vector<UIElement> uiElements_;
        std::unique_ptr<Camera> uiCamera_;      // UI の中の 3D 用 (最初に使うときに作る)
        const Light* uiLight_ = nullptr;        // UI の中の 3D に当てるライト (シーンと同じ物。Draw で覚える)
        std::map<UIKey, std::unique_ptr<Sprite>> uiVisuals_;
        std::map<UIKey, UITextTexture> uiTexts_;
        std::vector<UIGlyphDraw> uiGlyphDraws_;                                      // このフレームの文字ごとの描画
        std::map<UIKey, std::vector<std::unique_ptr<Sprite>>> uiGlyphSprites_;      // 文字ごとのスプライト (UIText ごと)
        std::vector<UIGrave> uiGraveyard_;
        // UIGauge の表示中の割合(smoothSpeed で今の値へ近づける)。Play していなくても動くよう、ここで持つ
        std::unordered_map<uint32_t, float> uiGaugeFills_;
        double uiGaugeLastTime_ = -1.0;
        float uiGaugeDeltaTime_ = 0.0f;
        uint32_t editorFocus_ = 0;
        std::map<uint32_t, float> uiPress_;
        // UINeonLine : 今のフレームに描く光る線と、オブジェクトごとの心電図の状態 (拍の記録)
        std::vector<UINeonLine::DrawParams> uiNeonDraws_;
        std::map<uint32_t, UINeonLineComponent::HeartbeatState> uiNeonStates_;
        double uiPressTime_ = -1.0;
        float uiPressDelta_ = 0.0f;
        std::vector<uint32_t> editorScreenPreview_;
        // Play 中のボタン操作の状態
        std::vector<UIFocus> uiFocusStack_;
        std::vector<uint32_t> uiHighlighted_;
        uint32_t uiSelected_ = 0;
        bool uiKeyMode_ = false;
        bool uiInputStarted_ = false;
        // 押し続けたときの連続移動(方向 0〜3、-1 = 押していない)
        int uiHeldDirection_ = -1;
        double uiHoldStart_ = 0.0;
        double uiNextRepeat_ = 0.0;
        int uiStickDirection_ = -1;     // 前のフレームのスティックの向き(倒した瞬間を見るため)
        bool uiHadPointer_ = false;
        Vector2 uiLastPointer_{ 0.0f, 0.0f };
        uint32_t uiDragSlider_ = 0;     // マウスでドラッグ中のシークバー(UISlider)のオブジェクト(0 = なし)

        std::unordered_map<uint32_t, std::unique_ptr<Instance>> instances_;

        // このフレームに掛けるポストエフェクト (SyncPostEffects が作る)
        struct PostEffectEntry {
            uint32_t objectId = 0;
            PostEffectSettings settings;
            PostEffectAsset* asset = nullptr;
        };
        std::vector<PostEffectEntry> postEffects_;

        // 天気 (SyncWeather が作る)
        struct RainEntry {
            RainConstants constants;
            bool followCamera = true;       // 描くときに、箱の真ん中をカメラの位置にする
        };
        std::vector<RainEntry> rains_;
        WeatherGpu weatherGpu_{};
        RainSettings weatherSettings_{};    // 濡れの見た目に使う Rain の設定 (止んだ後も、乾くまでこれを使う)
        float weatherTime_ = 0.0f;          // 雨粒・波紋を動かす時間 (秒。編集中も進む)
        float weatherDt_ = 0.0f;            // このフレームの経過時間 (UpdateComponents が覚える)
        float wetness_ = 0.0f;              // 今の濡れ具合 (0〜1)
        bool weatherWasPlaying_ = false;
        PuddleSetGpu puddleSet_{};

        // 水 (SyncWater が作る)
        struct WaterEntry {
            uint64_t key = 0;                   // オブジェクトの id と、何番目の WaterVolume か
            WaterConstants constants;
            SplashConstants splashLook;         // しぶきの色・光
        };
        std::vector<WaterEntry> waters_;
        std::unordered_map<uint64_t, std::unique_ptr<WaterRippleField>> waterRipples_;   // 歩いた跡の波 (WaterVolume ごと)
        struct WaterTrack {
            Vector3 middle;                     // コライダーの箱の真ん中
            float minY = 0.0f;                  // コライダーの箱の一番下 (水面を通り抜けたかを見る)
        };
        std::unordered_map<uint32_t, WaterTrack> waterTracked_;  // 水の近くにある物の、前のフレームの位置
        WaterSplash splash_;                                       // 水しぶきの粒 (全部の WaterVolume で共通)
        Vector3 lastEye_{ 0.0f, 0.0f, 0.0f };     // 前のフレームのカメラの位置

        ParticleSystem particles_;     // パーティクルの動き・描画
        std::unordered_map<std::string, std::unique_ptr<Model>> models_;   // パス単位で共有
        std::vector<Grave> graveyard_;
        // 使われなくなったプリミティブ (primitive:...) のモデル。設定を変えるたびに新しく作るので、古いものは少し待ってから消す
        struct ModelGrave { int framesLeft; std::unique_ptr<Model> model; std::string path; };
        std::vector<ModelGrave> modelGraveyard_;
        // どのオブジェクトも使っていないプリミティブ・ボクセル (Voxelize) のモデルを、modelGraveyard_ へ移す。
        // ボクセルの色の画像 (設定ごとに別の画像) は、お墓から消すときにテクスチャも返す (返さないと設定をいじるたびに
        // TextureManager のスロットが減って、いつか満杯になる)
        void RetireUnusedPrimitiveModels();
        // ボクセルのモデルの色の画像のテクスチャを返す (同じパスのモデルが models_ に作り直されていたら返さない)
        void ReleaseVoxelTextures(const std::string& path, const Model& model);
        // 分割 (fracture:...) : パスの切り方で元のモデルを切り分けた破片 (覚えておいた物)。元のモデルが無い・切れないときは nullptr
        const std::vector<Fracture::Piece>* GetFracturePieces(const std::string& fracturePath);

        // ---- Play 中だけ存在する状態 ----
        std::vector<std::unique_ptr<Component>> runtime_;
        std::vector<std::unique_ptr<Component>> pendingRuntime_;           // Play 中に Instantiate された分(次の区切りで runtime_ へ)
        std::vector<uint32_t> pendingDestroy_;                              // Destroy 予約済みのオブジェクト id
        std::unordered_map<uint32_t, std::vector<Component*>> groups_;      // オブジェクト id → そのコンポーネント
        std::set<std::pair<uint32_t, uint32_t>> prevTriggerPairs_;
        std::set<std::pair<uint32_t, uint32_t>> prevCollisionPairs_;
        std::function<void(const std::string&, GameObject)> eventHandler_;
        CameraComponent* activeCamera_ = nullptr;
        SceneData* playData_ = nullptr;
        bool playing_ = false;
        const SceneData* syncedData_ = nullptr;
    };

} // namespace EGGEngine
