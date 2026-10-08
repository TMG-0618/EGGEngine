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
#include "EGGEngine/Component/RigidbodyComponent.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Collision/Collision.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Sprite/Sprite.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    class SceneObjectManager : public IEventSink {
    public:
        void Sync(const SceneData& data) {
            syncedData_ = &data;
            // 墓場のカウントダウン(GPUが使用中のリソースを即解放しないため)
            for (auto& g : graveyard_) --g.framesLeft;
            graveyard_.erase(std::remove_if(graveyard_.begin(), graveyard_.end(),
                [](const Grave& g) { return g.framesLeft <= 0; }), graveyard_.end());

            // データから消えたものは墓場へ
            for (auto it = instances_.begin(); it != instances_.end();) {
                if (!data.Find(it->first)) {
                    graveyard_.push_back({ kGraveFrames, std::move(it->second) });
                    it = instances_.erase(it);
                } else {
                    ++it;
                }
            }

            // 追加・更新
            for (const auto& o : data.objects) {
                auto& inst = instances_[o.id];
                if (!inst) {
                    inst = std::make_unique<Instance>();
                    inst->wt = std::make_unique<WorldTransform>();
                    inst->wt->Initialize();
                }
                if (!inst->model || inst->loadedPath != o.modelPath) {
                    inst->model = GetOrLoadModel(o.modelPath);   // 失敗時 nullptr(毎フレーム再試行)
                    inst->loadedPath = o.modelPath;
                    inst->applied = false;
                }
            }

            // --- 親→子の順にトランスフォームを反映 ---
            // 子の WorldTransform は parent_->matWorld_ を参照するので、親の行列が先に確定している必要がある
            std::unordered_map<uint32_t, const SceneObjectData*> byId;
            byId.reserve(data.objects.size());
            for (const auto& o : data.objects) byId[o.id] = &o;

            std::vector<std::pair<int, const SceneObjectData*>> order;   // (階層の深さ, オブジェクト)
            order.reserve(data.objects.size());
            for (const auto& o : data.objects) {
                int depth = 0;
                const SceneObjectData* cur = &o;
                for (int guard = 0; guard < 64 && cur->parentId != 0; ++guard) {
                    auto it = byId.find(cur->parentId);
                    if (it == byId.end()) break;
                    cur = it->second;
                    ++depth;
                }
                order.emplace_back(depth, &o);
            }
            std::stable_sort(order.begin(), order.end(),
                [](const auto& a, const auto& b) { return a.first < b.first; });

            for (const auto& entry : order) {
                const SceneObjectData& o = *entry.second;
                Instance& inst = *instances_[o.id];

                WorldTransform* parentWt = nullptr;
                bool parentMoved = false;
                if (o.parentId != 0 && byId.count(o.parentId)) {
                    Instance& parent = *instances_[o.parentId];
                    parentWt = parent.wt.get();
                    parentMoved = parent.moved;           // 親が動いたら子の世界姿勢も変わる
                }

                const bool needsUpdate = !inst.applied || Differs(inst.last, o)
                    || inst.parentWt != parentWt || parentMoved;
                if (needsUpdate) {
                    inst.wt->parent_ = parentWt;
                    ApplyTransform(*inst.wt, o);
                    inst.last = o;
                    inst.last.colliders.clear();
                    inst.last.components.clear();
                    inst.parentWt = parentWt;
                    inst.applied = true;
                }
                inst.moved = needsUpdate;
                inst.active = data.IsActiveInHierarchy(o);   // 親が無効なら子も無効
            }

            SyncUI(data);
        }

        void Draw(const Camera& camera, Light& light) {
            if (syncedData_) {
                Vector3 direction = syncedData_->lighting.direction;
                if (Vector3::Length(direction) <= 0.001f) direction = { 0.0f, -1.0f, 0.0f };
                else direction = Vector3::Normalize(direction);
                light.SetDirection(direction);
                light.SetColor(syncedData_->lighting.color);
                light.SetIntensity(syncedData_->lighting.intensity);
                light.SetLightingMode(static_cast<LightingMode>((std::clamp)(syncedData_->lighting.mode, 0, 2)));
            }
            for (auto& [id, inst] : instances_) {
                // 編集中は無効(active=false)のオブジェクトも見えるようにする。Play 中だけ隠す
                if (inst->model && (inst->active || !playing_)) inst->model->Draw(*inst->wt, camera, light);
            }

            // UI は、シーンがこの後に描く物(タイルマップ・プレイヤーなど)よりも手前に出したいので、
            // ここでは予約だけして、シーンの Draw が終わった後(EGGEngine::Run)に描く
            if (!uiElements_.empty()) UIPlatform::QueueDraw([this]() { DrawUI(); });
        }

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
        bool GetUIRect(uint32_t id, UIRect& out) const {
            const UIElement* found = nullptr;
            for (const UIElement& e : uiElements_) {
                if (e.id != id) continue;
                if (!found || (found->isText && !e.isText)) found = &e;
            }
            if (!found) return false;
            out.center = found->center;
            out.halfSize = Vector2{ found->size.x * 0.5f, found->size.y * 0.5f };
            out.rotation = found->rotation;
            out.scale = found->scale;
            out.isText = found->isText;
            return true;
        }

        // point(基準解像度のピクセル)にある、一番手前の UI 部品の id(無ければ 0)
        uint32_t PickUI(const Vector2& point) const {
            for (auto it = uiElements_.rbegin(); it != uiElements_.rend(); ++it) {
                if (UIContains(*it, point)) return it->id;
            }
            return 0;
        }

        bool HasUI() const { return !uiElements_.empty(); }

        // エディタで選択中のオブジェクト。編集中、無効(Active オフ)の UI は邪魔にならないよう隠すが、
        // 選択中のオブジェクトを含む無効な UI だけは表示する(非表示の画面を選んで編集できるように)
        void SetEditorFocus(uint32_t id) { editorFocus_ = id; }

        // UI を描く(通常は Draw が予約するので、直接呼ぶ必要はない)
        void DrawUI() {
            if (uiElements_.empty()) return;
            float screenWidth = 0.0f, screenHeight = 0.0f;
            UIPlatform::GetScreenSize(screenWidth, screenHeight);
            const float sx = screenWidth / UIPlatform::kReferenceWidth;
            const float sy = screenHeight / UIPlatform::kReferenceHeight;

            UIPlatform::BeginDraw();
            for (const UIElement& e : uiElements_) {
                auto it = uiVisuals_.find(UIKey{ e.id, e.isText ? 1 : 0 });
                if (it == uiVisuals_.end() || !it->second) continue;
                Sprite& sprite = *it->second;
                // 文字の作り直しなどでテクスチャが入れ替わるので、毎フレーム設定し直す
                sprite.SetTextureHandle(e.texture);
                sprite.SetAnchorPoint(Vector2{ 0.5f, 0.5f });
                sprite.SetPosition(Vector2{ e.center.x * sx, e.center.y * sy });
                sprite.SetSize(Vector2{ e.size.x * sx, e.size.y * sy });
                sprite.SetScale(Vector2{ 1.0f, 1.0f });
                sprite.SetRotation(e.rotation);
                sprite.SetColor(e.color);
                sprite.Draw();
            }
            UIPlatform::EndDraw();
        }

        // ============================================================
        // Play(コンポーネント実行)
        // ============================================================

        // SceneData の components から実体を作って Start。以後 UpdateComponents で毎フレーム動く。
        void StartPlay(SceneData& data) {
            StopPlay();
            playData_ = &data;

            std::vector<uint32_t> ids;
            ids.reserve(data.objects.size());
            for (const auto& o : data.objects) ids.push_back(o.id);
            for (uint32_t id : ids) CreateComponents(id, runtime_);

            ChooseStartingCamera();
            // Start の中で Instantiate / Destroy されても安全なよう、添字で回す(生成分は pendingRuntime_ に入る)
            for (size_t i = 0; i < runtime_.size(); ++i) runtime_[i]->Start();
            playing_ = true;
            FlushPending();
        }

        void StopPlay() {
            runtime_.clear();
            pendingRuntime_.clear();
            pendingDestroy_.clear();
            groups_.clear();
            uiFocusStack_.clear();
            uiHighlighted_.clear();
            uiSelected_ = 0;
            uiKeyMode_ = false;
            uiInputStarted_ = false;
            uiHadPointer_ = false;
            prevTriggerPairs_.clear();
            prevCollisionPairs_.clear();
            activeCamera_ = nullptr;
            playData_ = nullptr;
            playing_ = false;
        }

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
        GameObject Instantiate(uint32_t sourceId, const Vector3& worldPosition) override {
            if (!playData_) return GameObject();
            const std::vector<uint32_t> ids = playData_->CloneTree(sourceId);
            if (ids.empty()) return GameObject();

            for (uint32_t id : ids) {
                if (SceneObjectData* d = playData_->Find(id)) d->active = true;
            }
            if (SceneObjectData* d = playData_->Find(ids.front())) d->name += "(Clone)";
            GameObject root(playData_, ids.front());
            root.SetWorldPosition(worldPosition);

            std::vector<Component*> created;
            for (uint32_t id : ids) {
                const std::vector<Component*> group = CreateComponents(id, pendingRuntime_);
                created.insert(created.end(), group.begin(), group.end());
            }
            for (Component* c : created) c->Start();
            return root;
        }

        // オブジェクト(と子孫)を消す。すぐ無効(非表示・停止)になり、実体の削除はフレームの区切りで行う。
        // (コンポーネントの Update / OnEvent の途中から呼んでも安全)
        void Destroy(uint32_t objectId) override {
            if (!playData_ || !playData_->Find(objectId)) return;
            std::vector<uint32_t> victims{ objectId };
            for (size_t i = 0; i < victims.size() && i < 4096; ++i) {
                for (const auto& o : playData_->objects) {
                    if (o.parentId != victims[i]) continue;
                    if (std::find(victims.begin(), victims.end(), o.id) == victims.end()) victims.push_back(o.id);
                }
            }
            for (uint32_t id : victims) {
                if (SceneObjectData* d = playData_->Find(id)) d->active = false;
                if (std::find(pendingDestroy_.begin(), pendingDestroy_.end(), id) == pendingDestroy_.end()) {
                    pendingDestroy_.push_back(id);
                }
            }
        }

        const std::vector<Component*>* GetComponents(uint32_t objectId) override {
            auto it = groups_.find(objectId);
            return it != groups_.end() ? &it->second : nullptr;
        }

        // rootId 以下のボタンだけを操作対象にする(UIButton の Show が呼ぶ)。
        // rootId が非表示になると自動で解除され、選択は returnButtonId へ戻る。
        void FocusUI(uint32_t rootId, uint32_t returnButtonId) override {
            if (!playData_ || !playData_->Find(rootId)) return;
            bool hasButton = false;
            for (const auto& [id, group] : groups_) {
                if (id != rootId && !playData_->IsDescendant(id, rootId)) continue;
                for (Component* c : group) {
                    if (dynamic_cast<UIButtonComponent*>(c)) { hasButton = true; break; }
                }
                if (hasButton) break;
            }
            if (!hasButton) return;     // ボタンの無い物(ただの画像など)を出しただけなら、操作対象は変えない
            for (const UIFocus& focus : uiFocusStack_) if (focus.rootId == rootId) return;
            uiFocusStack_.push_back(UIFocus{ rootId, returnButtonId });
        }

        // Play 中に Inspector で変えたパラメータを、実行中のコンポーネントへ反映する。
        //   componentIndex : SceneObjectData::components 内の番号
        // (位置や速度などの実行時の状態はそのまま。Reflect で公開している値だけが上書きされる)
        void ReloadComponentParams(uint32_t ownerId, size_t componentIndex, const nlohmann::json& params) {
            if (!playData_) return;
            const SceneObjectData* o = playData_->Find(ownerId);
            auto it = groups_.find(ownerId);
            if (!o || it == groups_.end() || componentIndex >= o->components.size()) return;
            // 未登録の型は実体が作られていないので、その分だけ番号を詰める
            size_t runtimeIndex = 0;
            for (size_t i = 0; i < componentIndex; ++i) {
                if (ComponentRegistry::Get().IsRegistered(o->components[i].type)) ++runtimeIndex;
            }
            if (!ComponentRegistry::Get().IsRegistered(o->components[componentIndex].type)) return;
            if (runtimeIndex >= it->second.size()) return;
            JsonReadVisitor reader(params);
            it->second[runtimeIndex]->Reflect(reader);
        }

        // Sync より前に呼ぶ(動かした結果を同じフレームで描画に反映するため)
        //   Update → トリガー判定 → LateUpdate の順
        void UpdateComponents(float dt) {
            // A zero game delta is used by Time hit stop. Skip the entire
            // component frame so event-driven hitboxes and trigger/collision
            // callbacks cannot run repeatedly while game time is frozen.
            if (!playing_) return;
            FlushPending();
            if (dt <= 0.0f) return;

            UpdateUIInput();    // ボタンの選択 / 決定(押された結果の生成・削除は下の FlushPending で確定)
            FlushPending();

            for (auto& c : runtime_) {
                if (!CanRun(*c)) continue;
                c->Update(dt);
            }
            FlushPending();     // Update 中に生成 / 削除されたオブジェクトをここで確定させる

            ResolveRigidbodyCollisions();
            UpdateTriggers();
            FlushPending();

            for (auto& c : runtime_) {
                if (!CanRun(*c)) continue;
                c->LateUpdate(dt);
            }
            FlushPending();
        }

        // ============================================================
        // イベント
        // ============================================================

        // ゲーム側のコード(コンポーネントではないクラス)がイベントを受け取る窓口
        //   例: handler = [](const std::string& name, GameObject sender) { if (name == "Goal") ...; };
        void SetEventHandler(std::function<void(const std::string&, GameObject)> handler) {
            eventHandler_ = std::move(handler);
        }

        void RaiseEvent(const std::string& name, GameObject sender) override {
            for (auto& c : runtime_) {
                if (!CanRun(*c)) continue;
                c->OnEvent(name, sender);
            }
            if (eventHandler_) eventHandler_(name, sender);
        }

        // ============================================================
        // ゲーム用カメラ
        // ============================================================

        // カメラ番号で切り替える(その番号の CameraComponent が無ければ何もしない)
        void SetActiveCamera(int cameraIndex) override {
            for (auto& c : runtime_) {
                auto* cam = dynamic_cast<CameraComponent*>(c.get());
                if (cam && cam->GetCameraIndex() == cameraIndex && cam->owner.IsValid()) {
                    activeCamera_ = cam;
                    return;
                }
            }
        }

        int GetActiveCameraIndex() const { return activeCamera_ ? activeCamera_->GetCameraIndex() : -1; }

        // Play 中、アクティブな CameraComponent の姿勢・画角を camera に反映して true を返す。
        // カメラが無い / Play 中でない場合は何もせず false(呼び出し側は従来のカメラ処理を続ける)
        // ★デバッグカメラ使用中はこれを呼ばない(デバッグカメラが優先で、ゲーム用カメラには干渉しない)
        bool ApplyActiveCamera(Camera& camera) {
            if (!playing_ || !playData_ || !activeCamera_) return false;
            const GameObject& owner = activeCamera_->owner;
            if (!owner.IsValid() || !owner.IsActive()) return false;

            const SceneObjectData* o = playData_->Find(owner.GetId());
            if (!o) return false;

            // カメラのワールド行列(拡縮は除く)の逆行列がビュー行列
            camera.viewMatrix = Matrix4x4::Inverse(StripScale(ComputeWorldMatrix(*playData_, *o)));
            camera.projectionMatrix = Matrix4x4::MakePerspectiveFovMatrix(
                activeCamera_->GetFovRadians(), camera.aspectRatio,
                activeCamera_->GetNearZ(), activeCamera_->GetFarZ());
            camera.TransferMatrix();
            return true;
        }

        // ============================================================

        // シーン終了時。GPU が止まっている(または十分待った)状態で呼ぶ
        void Clear() {
            StopPlay();
            instances_.clear();
            graveyard_.clear();
            models_.clear();
            syncedData_ = nullptr;

            // UI: 文字のテクスチャは自分で作った物なので返す(画像ファイルのテクスチャは共有なのでそのまま)
            for (auto& [key, text] : uiTexts_) UIPlatform::ReleaseTexture(text.handle);
            for (auto& grave : uiGraveyard_) UIPlatform::ReleaseTexture(grave.texture);
            uiTexts_.clear();
            uiGraveyard_.clear();
            uiVisuals_.clear();
            uiElements_.clear();
            editorFocus_ = 0;
        }

        // モデルのローカルAABB(ピック・コライダー自動フィット用)
        bool GetLocalBounds(const std::string& modelPath, Vector3& outMin, Vector3& outMax) const {
            auto it = models_.find(modelPath);
            if (it == models_.end() || !it->second) return false;
            outMin = it->second->GetBoundsMin();     // ★Model へ追加するゲッター
            outMax = it->second->GetBoundsMax();
            return true;
        }

    private:
        struct Instance {
            Model* model = nullptr;
            std::unique_ptr<WorldTransform> wt;
            std::string loadedPath;
            SceneObjectData last;
            bool applied = false;
            WorldTransform* parentWt = nullptr;   // 現在設定している親
            bool active = true;                   // SceneObjectData::active の反映(Play 中は非表示にする)
            bool moved = false;                   // 今回の Sync で行列を更新したか(子の再計算判定用)
        };
        struct Grave { int framesLeft; std::unique_ptr<Instance> inst; };

        static constexpr int kGraveFrames = 4;   // フレーム数バッファ(2〜3 in flight + 余裕)

        static bool Differs(const SceneObjectData& a, const SceneObjectData& b) {
            auto ne = [](const Vector3& l, const Vector3& r) { return l.x != r.x || l.y != r.y || l.z != r.z; };
            return ne(a.translate, b.translate) || ne(a.rotate, b.rotate) || ne(a.scale, b.scale);
        }

        // ★WorldTransform の API に合わせて調整する場所
        static void ApplyTransform(WorldTransform& wt, const SceneObjectData& o) {
            wt.scale_ = o.scale;
            wt.rotate_ = ToRadians(o.rotate);
            wt.translate_ = o.translate;
            wt.TransferMatrix();
        }

        Model* GetOrLoadModel(const std::string& path) {
            if (path.empty()) return nullptr;      // モデル無し(カメラや判定だけのオブジェクト)
            auto it = models_.find(path);
            if (it != models_.end()) return it->second.get();

            std::filesystem::path p(path);
            std::error_code ec;
            if (!std::filesystem::exists(p, ec)) {
                std::printf("[SceneObjectManager] model not found: %s\n", path.c_str());
                return nullptr;
            }
            auto model = Model::CreateFromOBJ(p.filename().string(), p.parent_path().generic_string());
            Model* raw = model.get();
            models_[path] = std::move(model);
            return raw;
        }

        // objectId のオブジェクトの components から実体を作り、out に積む(Start はまだ呼ばない)
        std::vector<Component*> CreateComponents(uint32_t objectId, std::vector<std::unique_ptr<Component>>& out) {
            std::vector<Component*> group;   // 同じオブジェクトに付いたコンポーネント
            const SceneObjectData* o = playData_ ? playData_->Find(objectId) : nullptr;
            if (!o) return group;
            for (const auto& cd : o->components) {
                auto c = ComponentRegistry::Get().Create(cd.type);
                if (!c) {
                    std::printf("[SceneObjectManager] unknown component: %s\n", cd.type.c_str());
                    continue;
                }
                c->typeName = cd.type;
                c->owner = GameObject(playData_, objectId);
                c->events = this;
                JsonReadVisitor reader(cd.params);
                c->Reflect(reader);
                group.push_back(c.get());
                out.push_back(std::move(c));
            }
            for (Component* c : group) c->siblings = group;
            groups_[objectId] = group;
            return group;
        }

        // 予約されていた削除と、生成されたコンポーネントの合流をまとめて行う。
        // runtime_ を走査していない「フレームの区切り」でだけ呼ぶこと。
        void FlushPending() {
            if (!pendingDestroy_.empty() && playData_) {
                std::vector<uint32_t> doomed;
                doomed.swap(pendingDestroy_);
                auto isDoomedId = [&doomed](uint32_t id) {
                    return std::find(doomed.begin(), doomed.end(), id) != doomed.end();
                };
                auto isDoomed = [&isDoomedId](const std::unique_ptr<Component>& c) {
                    return isDoomedId(c->owner.GetId());
                };
                if (activeCamera_ && isDoomedId(activeCamera_->owner.GetId())) activeCamera_ = nullptr;
                runtime_.erase(std::remove_if(runtime_.begin(), runtime_.end(), isDoomed), runtime_.end());
                pendingRuntime_.erase(std::remove_if(pendingRuntime_.begin(), pendingRuntime_.end(), isDoomed), pendingRuntime_.end());
                for (uint32_t id : doomed) {
                    groups_.erase(id);
                    playData_->Remove(id);
                }
            }
            if (!pendingRuntime_.empty()) {
                for (auto& c : pendingRuntime_) runtime_.push_back(std::move(c));
                pendingRuntime_.clear();
            }
        }

        // 削除済み / 無効(RunsWhenInactive でない)なコンポーネントは動かさない
        static bool CanRun(const Component& c) {
            if (!c.owner.IsValid()) return false;
            return c.owner.IsActiveInHierarchy() || c.RunsWhenInactive();
        }

        // 開始カメラ(isStarting)があればそれ。無ければカメラ番号が一番小さいもの
        void ChooseStartingCamera() {
            activeCamera_ = nullptr;
            CameraComponent* lowest = nullptr;
            for (auto& c : runtime_) {
                auto* cam = dynamic_cast<CameraComponent*>(c.get());
                if (!cam) continue;
                if (cam->IsStartingCamera()) { activeCamera_ = cam; return; }
                if (!lowest || cam->GetCameraIndex() < lowest->GetCameraIndex()) lowest = cam;
            }
            activeCamera_ = lowest;
        }

        // ---------------- シーンコライダー判定 ----------------
        // Inspector の AABB / Sphere 設定をワールド形状に変換し、移植済み
        // Collision クラスで全ペア判定する。回転AABBは外接AABBとして扱う。
        struct WorldCollider {
            bool trigger = false;
            bool sphere = false;
            CollisionShapes::AABB aabb{};
            CollisionShapes::Sphere ball{};
        };
        struct ColliderEntry { uint32_t id = 0; std::vector<WorldCollider> colliders; };

        static WorldCollider MakeWorldCollider(const ColliderData& c, const Matrix4x4& world) {
            WorldCollider result;
            result.trigger = c.isTrigger;
            result.sphere = c.type == "Sphere";
            if (result.sphere) {
                const Vector3 centre = Matrix4x4::Transform(c.center, world);
                auto stretch = [&](const Vector3& axis) {
                    const Vector3 p = Matrix4x4::Transform(c.center + axis, world);
                    return Vector3::Distance(p, centre);
                };
                result.ball = { centre, c.radius * (std::max)({ stretch({ 1.0f, 0.0f, 0.0f }),
                    stretch({ 0.0f, 1.0f, 0.0f }), stretch({ 0.0f, 0.0f, 1.0f }) }) };
                return result;
            }

            Vector3 mn{ FLT_MAX, FLT_MAX, FLT_MAX };
            Vector3 mx{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
            const Vector3 h{ c.size.x * 0.5f, c.size.y * 0.5f, c.size.z * 0.5f };
            for (int i = 0; i < 8; ++i) {
                const Vector3 p = Matrix4x4::Transform(Vector3{
                    c.center.x + ((i & 1) ? h.x : -h.x),
                    c.center.y + ((i & 2) ? h.y : -h.y),
                    c.center.z + ((i & 4) ? h.z : -h.z) }, world);
                mn.x = (std::min)(mn.x, p.x); mn.y = (std::min)(mn.y, p.y); mn.z = (std::min)(mn.z, p.z);
                mx.x = (std::max)(mx.x, p.x); mx.y = (std::max)(mx.y, p.y); mx.z = (std::max)(mx.z, p.z);
            }
            result.aabb = { mn, mx };
            return result;
        }

        static bool Overlap(const WorldCollider& a, const WorldCollider& b) {
            if (a.sphere && b.sphere) return Collision::IsCollision(a.ball, b.ball);
            if (a.sphere) return Collision::IsCollision(b.aabb, a.ball);
            if (b.sphere) return Collision::IsCollision(a.aabb, b.ball);
            return Collision::IsCollision(a.aabb, b.aabb);
        }

        static CollisionShapes::AABB GetBounds(const WorldCollider& collider) {
            if (!collider.sphere) return collider.aabb;
            const Vector3 radius{ collider.ball.radius, collider.ball.radius, collider.ball.radius };
            return { collider.ball.center - radius, collider.ball.center + radius };
        }

        // 球を箱の外へ押し出す向きと量(normal は箱 → 球の向き)。
        //   中心が箱の外 : 箱の最も近い点から中心へ向かう方向(球の丸さに沿う)
        //   中心が箱の中 : 一番近い面から外へ。ただし横と縦が同じくらいなら横を優先する
        //                  (横から深くめり込んだだけで、相手の頭の上や足の下へ飛ばないように)
        static void SeparateSphereFromBox(const CollisionShapes::Sphere& ball, const CollisionShapes::AABB& box, Vector3& normal, float& depth) {
            const Vector3& c = ball.center;
            const Vector3 closest{
                (std::clamp)(c.x, box.min.x, box.max.x),
                (std::clamp)(c.y, box.min.y, box.max.y),
                (std::clamp)(c.z, box.min.z, box.max.z) };
            const Vector3 offset = c - closest;
            const float distance = Vector3::Length(offset);
            if (distance > 1e-5f) {
                depth = ball.radius - distance;
                normal = offset / distance;
                return;
            }

            const float toMinX = c.x - box.min.x, toMaxX = box.max.x - c.x;
            const float toMinY = c.y - box.min.y, toMaxY = box.max.y - c.y;
            const float toMinZ = c.z - box.min.z, toMaxZ = box.max.z - c.z;
            const float nearX = (std::min)(toMinX, toMaxX);
            const float nearY = (std::min)(toMinY, toMaxY);
            const float nearZ = (std::min)(toMinZ, toMaxZ);
            constexpr float kVerticalBias = 0.5f;
            if (nearY < (std::min)(nearX, nearZ) * kVerticalBias) {
                depth = nearY + ball.radius;
                normal = { 0.0f, toMinY < toMaxY ? -1.0f : 1.0f, 0.0f };
            } else if (nearX <= nearZ) {
                depth = nearX + ball.radius;
                normal = { toMinX < toMaxX ? -1.0f : 1.0f, 0.0f, 0.0f };
            } else {
                depth = nearZ + ball.radius;
                normal = { 0.0f, 0.0f, toMinZ < toMaxZ ? -1.0f : 1.0f };
            }
        }

        // a を normal * depth だけ動かすと重なりが解ける、という向きと量を求める(normal は b → a の向き)
        static bool GetSeparation(const WorldCollider& a, const WorldCollider& b, Vector3& normal, float& depth) {
            if (!Overlap(a, b)) return false;

            // 球が絡む組は、球の丸さに沿って押し出す。
            // (外接する箱同士として扱うと、横から触れただけで相手の上に乗り上げることがある)
            if (a.sphere && b.sphere) {
                const Vector3 offset = a.ball.center - b.ball.center;
                const float distance = Vector3::Length(offset);
                depth = a.ball.radius + b.ball.radius - distance;
                if (depth <= 0.0f) return false;
                normal = distance > 1e-5f ? offset / distance : Vector3{ 0.0f, 1.0f, 0.0f };
                return true;
            }
            if (a.sphere) {
                SeparateSphereFromBox(a.ball, b.aabb, normal, depth);
                return depth > 0.0f;
            }
            if (b.sphere) {
                SeparateSphereFromBox(b.ball, a.aabb, normal, depth);
                normal = -normal;
                return depth > 0.0f;
            }

            const auto boundsA = GetBounds(a);
            const auto boundsB = GetBounds(b);
            const float overlapX = (std::min)(boundsA.max.x, boundsB.max.x) - (std::max)(boundsA.min.x, boundsB.min.x);
            const float overlapY = (std::min)(boundsA.max.y, boundsB.max.y) - (std::max)(boundsA.min.y, boundsB.min.y);
            const float overlapZ = (std::min)(boundsA.max.z, boundsB.max.z) - (std::max)(boundsA.min.z, boundsB.min.z);
            if (overlapX <= 0.0f || overlapY <= 0.0f || overlapZ <= 0.0f) return false;

            const Vector3 centerA = (boundsA.min + boundsA.max) * 0.5f;
            const Vector3 centerB = (boundsB.min + boundsB.max) * 0.5f;
            if (overlapX <= overlapY && overlapX <= overlapZ) {
                depth = overlapX;
                normal = { centerA.x < centerB.x ? -1.0f : 1.0f, 0.0f, 0.0f };
            } else if (overlapY <= overlapZ) {
                depth = overlapY;
                normal = { 0.0f, centerA.y < centerB.y ? -1.0f : 1.0f, 0.0f };
            } else {
                depth = overlapZ;
                normal = { 0.0f, 0.0f, centerA.z < centerB.z ? -1.0f : 1.0f };
            }
            return true;
        }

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
        static float PushShare(const RigidbodyComponent* self, const RigidbodyComponent* other) {
            if (!self) return 0.0f;
            if (!self->IsKinematic()) return 1.0f / self->GetMass();
            return other ? 0.0f : 1.0f;
        }

        void MoveSolid(SolidBody& solid, const Vector3& delta) {
            GameObject object(playData_, solid.id);
            object.SetWorldPosition(object.GetWorldPosition() + delta);
            for (auto& c : solid.colliders) {
                c.aabb.min += delta; c.aabb.max += delta;
                c.ball.center += delta;
            }
            solid.bounds.min += delta;
            solid.bounds.max += delta;
        }

        // Rigidbody を持つオブジェクトを、コンポーネントの移動 / 重力の後で、他のコライダーの外へ押し出す。
        // Rigidbody の無いコライダーは地形として動かない。
        void ResolveRigidbodyCollisions() {
            if (!playData_) return;

            // ワールド形状は最初に1回だけ作り、押し出した分だけずらして使い回す
            std::vector<SolidBody> solids;
            bool anyBody = false;
            for (const auto& o : playData_->objects) {
                if (o.colliders.empty() || !playData_->IsActiveInHierarchy(o)) continue;
                SolidBody solid;
                solid.id = o.id;
                const Matrix4x4 world = ComputeWorldMatrix(*playData_, o);
                for (const ColliderData& c : o.colliders) {
                    if (c.isTrigger) continue;
                    solid.colliders.push_back(MakeWorldCollider(c, world));
                }
                if (solid.colliders.empty()) continue;
                solid.bounds = GetBounds(solid.colliders.front());
                for (const auto& c : solid.colliders) {
                    const auto b = GetBounds(c);
                    solid.bounds.min.x = (std::min)(solid.bounds.min.x, b.min.x);
                    solid.bounds.min.y = (std::min)(solid.bounds.min.y, b.min.y);
                    solid.bounds.min.z = (std::min)(solid.bounds.min.z, b.min.z);
                    solid.bounds.max.x = (std::max)(solid.bounds.max.x, b.max.x);
                    solid.bounds.max.y = (std::max)(solid.bounds.max.y, b.max.y);
                    solid.bounds.max.z = (std::max)(solid.bounds.max.z, b.max.z);
                }
                solid.body = GetComponent<RigidbodyComponent>(o.id);
                anyBody |= solid.body != nullptr;
                solids.push_back(std::move(solid));
            }
            if (!anyBody) return;

            constexpr int kSolverIterations = 4;
            for (int iteration = 0; iteration < kSolverIterations; ++iteration) {
                bool correctedAny = false;
                for (size_t i = 0; i < solids.size(); ++i) {
                    for (size_t j = i + 1; j < solids.size(); ++j) {
                        SolidBody& a = solids[i];
                        SolidBody& b = solids[j];
                        const float shareA = PushShare(a.body, b.body);
                        const float shareB = PushShare(b.body, a.body);
                        const float shareSum = shareA + shareB;
                        if (shareSum <= 0.0f) continue;
                        if (!Collision::IsCollision(a.bounds, b.bounds)) continue;

                        for (size_t ca = 0; ca < a.colliders.size(); ++ca) {
                            for (size_t cb = 0; cb < b.colliders.size(); ++cb) {
                                Vector3 normal{};
                                float depth = 0.0f;
                                if (!GetSeparation(a.colliders[ca], b.colliders[cb], normal, depth)) continue;

                                if (shareA > 0.0f) MoveSolid(a, normal * (depth * shareA / shareSum));
                                if (shareB > 0.0f) MoveSolid(b, normal * (-depth * shareB / shareSum));
                                // 速度は、動かない側(床・キネマティック)に対しても「めり込む向き」だけ消す
                                if (a.body) a.body->ResolveContact(normal);
                                if (b.body) b.body->ResolveContact(-normal);
                                correctedAny = true;
                            }
                        }
                    }
                }
                if (!correctedAny) break;
            }
        }

        void UpdateTriggers() {
            if (!playData_) return;

            // 有効でコライダーを持つオブジェクトだけを集める
            std::vector<ColliderEntry> entries;
            for (const auto& o : playData_->objects) {
                if (o.colliders.empty() || !playData_->IsActiveInHierarchy(o)) continue;
                ColliderEntry e;
                e.id = o.id;
                const Matrix4x4 world = ComputeWorldMatrix(*playData_, o);
                for (const auto& c : o.colliders) {
                    e.colliders.push_back(MakeWorldCollider(c, world));
                }
                entries.push_back(std::move(e));
            }

            // 重なっているオブジェクトの組(小さい id が first)。Trigger と
            // 通常衝突を別々に追い、既存の OnTriggerEnter/Exit を維持する。
            std::set<std::pair<uint32_t, uint32_t>> nowTriggers, nowCollisions;
            for (size_t i = 0; i < entries.size(); ++i) {
                for (size_t j = i + 1; j < entries.size(); ++j) {
                    const ColliderEntry& a = entries[i];
                    const ColliderEntry& b = entries[j];
                    bool triggerHit = false, collisionHit = false;
                    for (const auto& ca : a.colliders) {
                        for (const auto& cb : b.colliders) {
                            if (!Overlap(ca, cb)) continue;
                            if (ca.trigger || cb.trigger) triggerHit = true;
                            else collisionHit = true;
                        }
                        if (triggerHit && collisionHit) break;
                    }
                    const auto pair = std::make_pair((std::min)(a.id, b.id), (std::max)(a.id, b.id));
                    if (triggerHit) nowTriggers.insert(pair);
                    if (collisionHit) nowCollisions.insert(pair);
                }
            }

            // 前フレームとの差分から Enter / Exit を求める(通知中にデータが変わっても安全なよう、先に確定させる)
            std::vector<std::pair<uint32_t, uint32_t>> entered, exited;
            for (const auto& p : nowTriggers) if (!prevTriggerPairs_.count(p)) entered.push_back(p);
            for (const auto& p : prevTriggerPairs_) if (!nowTriggers.count(p)) exited.push_back(p);
            prevTriggerPairs_ = std::move(nowTriggers);

            for (const auto& p : entered) DispatchTrigger(p.first, p.second, true);
            for (const auto& p : exited) DispatchTrigger(p.first, p.second, false);

            std::vector<std::pair<uint32_t, uint32_t>> collisionEntered, collisionExited;
            for (const auto& p : nowCollisions) if (!prevCollisionPairs_.count(p)) collisionEntered.push_back(p);
            for (const auto& p : prevCollisionPairs_) if (!nowCollisions.count(p)) collisionExited.push_back(p);
            prevCollisionPairs_ = std::move(nowCollisions);
            for (const auto& p : collisionEntered) DispatchCollision(p.first, p.second, true);
            for (const auto& p : collisionExited) DispatchCollision(p.first, p.second, false);
        }

        // 組の両方のオブジェクトのコンポーネントに通知する
        void DispatchTrigger(uint32_t idA, uint32_t idB, bool enter) {
            const GameObject a(playData_, idA);
            const GameObject b(playData_, idB);
            auto notify = [&](uint32_t id, const GameObject& other) {
                auto it = groups_.find(id);
                if (it == groups_.end()) return;
                for (Component* c : it->second) {
                    if (!CanRun(*c)) continue;
                    if (enter) c->OnTriggerEnter(other);
                    else       c->OnTriggerExit(other);
                }
                };
            notify(idA, b);
            notify(idB, a);
        }

        void DispatchCollision(uint32_t idA, uint32_t idB, bool enter) {
            const GameObject a(playData_, idA);
            const GameObject b(playData_, idB);
            auto notify = [&](uint32_t id, const GameObject& other) {
                auto it = groups_.find(id);
                if (it == groups_.end()) return;
                for (Component* c : it->second) {
                    if (!CanRun(*c)) continue;
                    if (enter) c->OnCollisionEnter(other);
                    else c->OnCollisionExit(other);
                }
            };
            notify(idA, b);
            notify(idB, a);
        }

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
        };
        using UIKey = std::pair<uint32_t, int>;     // (オブジェクト id, 0 = UIImage / 1 = UIText)

        // UIText の文字を描いたテクスチャ(内容が変わったら作り直す)
        struct UITextTexture {
            bool attempted = false;
            std::string text, font;
            int pixelSize = 0;
            bool bold = false;
            int align = 0;
            uint32_t handle = UIPlatform::kInvalidTexture;
            float width = 0.0f, height = 0.0f;
        };
        // 使い終わったスプライト / 文字テクスチャ。GPU が使い終わるまで数フレーム待ってから解放する
        struct UIGrave {
            int framesLeft = 0;
            std::unique_ptr<Sprite> sprite;
            uint32_t texture = UIPlatform::kInvalidTexture;
        };
        struct UIFocus { uint32_t rootId = 0; uint32_t returnButtonId = 0; };

        static bool UIContains(const UIElement& e, const Vector2& point) {
            // 部品の向きに合わせて回した座標で、四角の中かを調べる
            const float dx = point.x - e.center.x, dy = point.y - e.center.y;
            const float c = std::cos(-e.rotation), s = std::sin(-e.rotation);
            const float lx = dx * c - dy * s, ly = dx * s + dy * c;
            return std::fabs(lx) <= e.size.x * 0.5f && std::fabs(ly) <= e.size.y * 0.5f;
        }

        // SceneData から、画面に出す UI 部品の一覧(uiElements_)を作る。
        // 画像の読み込み・文字テクスチャの作成もここで行う(描画コマンドを積む前に済ませる必要があるため)
        void SyncUI(const SceneData& data) {
            uiElements_.clear();

            for (auto& grave : uiGraveyard_) --grave.framesLeft;
            for (auto& grave : uiGraveyard_) {
                if (grave.framesLeft <= 0) UIPlatform::ReleaseTexture(grave.texture);
            }
            uiGraveyard_.erase(std::remove_if(uiGraveyard_.begin(), uiGraveyard_.end(),
                [](const UIGrave& g) { return g.framesLeft <= 0; }), uiGraveyard_.end());

            // UI が1つも無いシーンでは何もしない
            bool anyUI = !uiVisuals_.empty() || !uiTexts_.empty();
            for (size_t i = 0; i < data.objects.size() && !anyUI; ++i) {
                for (const auto& c : data.objects[i].components) {
                    if (c.type == "UIImage" || c.type == "UIText") { anyUI = true; break; }
                }
            }
            if (!anyUI) return;

            // 親 → 子の一覧。親のいない(見つからない)オブジェクトが出発点
            std::unordered_map<uint32_t, const SceneObjectData*> byId;
            byId.reserve(data.objects.size());
            for (const auto& o : data.objects) byId[o.id] = &o;
            std::unordered_map<uint32_t, std::vector<const SceneObjectData*>> children;
            std::vector<const SceneObjectData*> roots;
            for (const auto& o : data.objects) {
                if (o.parentId != 0 && o.parentId != o.id && byId.count(o.parentId)) children[o.parentId].push_back(&o);
                else roots.push_back(&o);
            }
            // UICanvas 同士は sortOrder の小さい順(= 奥から)に並べる。同じならヒエラルキーの順
            std::stable_sort(roots.begin(), roots.end(), [](const SceneObjectData* a, const SceneObjectData* b) {
                return CanvasOrder(*a) < CanvasOrder(*b);
                });

            std::set<UIKey> alive;
            for (const SceneObjectData* root : roots) {
                VisitUI(data, *root, Matrix4x4::MakeIdentity(), 0.0f, Vector2{ 1.0f, 1.0f }, false, children, alive, 0);
            }

            // 無くなった部品の後始末
            for (auto it = uiVisuals_.begin(); it != uiVisuals_.end();) {
                if (alive.count(it->first)) { ++it; continue; }
                RetireUI(std::move(it->second), UIPlatform::kInvalidTexture);
                it = uiVisuals_.erase(it);
            }
            for (auto it = uiTexts_.begin(); it != uiTexts_.end();) {
                if (alive.count(it->first)) { ++it; continue; }
                RetireUI(nullptr, it->second.handle);
                it = uiTexts_.erase(it);
            }
        }

        static int CanvasOrder(const SceneObjectData& o) {
            for (const auto& c : o.components) {
                if (c.type != "UICanvas") continue;
                const auto it = c.params.find("sortOrder");
                return (it != c.params.end() && it->is_number_integer()) ? it->get<int>() : 0;
            }
            return 0;
        }

        void RetireUI(std::unique_ptr<Sprite> sprite, uint32_t texture) {
            if (!sprite && texture == UIPlatform::kInvalidTexture) return;
            UIGrave grave;
            grave.framesLeft = kGraveFrames;
            grave.sprite = std::move(sprite);
            grave.texture = texture;
            uiGraveyard_.push_back(std::move(grave));
        }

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

        void PushUIElement(const UIElement& element) {
            // スプライト(頂点バッファなど)は部品ごとに1つ。初めて表示するときに作る
            auto& sprite = uiVisuals_[UIKey{ element.id, element.isText ? 1 : 0 }];
            if (!sprite) sprite = Sprite::Create(element.texture, Vector2{ 0.0f, 0.0f });
            uiElements_.push_back(element);
        }

        void VisitUI(const SceneData& data, const SceneObjectData& o, const Matrix4x4& parentWorld,
            float parentRotation, const Vector2& parentScale, bool hidden,
            const std::unordered_map<uint32_t, std::vector<const SceneObjectData*>>& children,
            std::set<UIKey>& alive, int depth) {
            if (depth > 64) return;

            // 位置は 3D と同じ行列(ローカル × 親)で求める。UI では X / Y と Z 回転だけを使う
            const Matrix4x4 world = Matrix4x4::Multiply(MakeWorldMatrix(o), parentWorld);
            const float rotation = parentRotation + o.rotate.z * kDegToRad;
            const Vector2 scale{ parentScale.x * o.scale.x, parentScale.y * o.scale.y };
            const Vector3 position = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);

            if (!o.active) {
                // Play 中は、無効なオブジェクトとその子孫は出さない。
                // 編集中も同じだが、エディタで選択中のオブジェクトを含むものだけは見せる
                const bool focused = !playing_ && editorFocus_ != 0 &&
                    (editorFocus_ == o.id || data.IsDescendant(editorFocus_, o.id));
                if (!focused) hidden = true;
            }

            UIImageComponent image;
            if (ReadUIComponent(o, "UIImage", image)) {
                alive.insert(UIKey{ o.id, 0 });
                uint32_t texture = UIPlatform::kInvalidTexture;
                float textureWidth = 0.0f, textureHeight = 0.0f;
                bool ready = false;
                if (!hidden) {
                    ready = UIPlatform::LoadTexture(image.GetTexture(), texture, textureWidth, textureHeight);
                    if (!ready) {
                        // 画像が未指定 / 見つからない: 白いテクスチャで単色の四角として出す
                        ready = UIPlatform::LoadTexture(UIPlatform::kWhiteTexturePath, texture, textureWidth, textureHeight);
                        textureWidth = kDefaultUISize;
                        textureHeight = kDefaultUISize;
                    }
                }
                if (ready) {
                    const float width = image.GetWidth() > 0.0f ? image.GetWidth() : textureWidth;
                    const float height = image.GetHeight() > 0.0f ? image.GetHeight() : textureHeight;
                    UIElement element;
                    element.id = o.id;
                    element.isText = false;
                    element.center = Vector2{ position.x, position.y };
                    element.scale = scale;
                    element.size = Vector2{ width * std::fabs(scale.x), height * std::fabs(scale.y) };
                    element.rotation = rotation;
                    element.color = image.GetDrawColor();
                    element.texture = texture;
                    PushUIElement(element);
                }
            }

            UITextComponent text;
            if (ReadUIComponent(o, "UIText", text)) {
                const UIKey key{ o.id, 1 };
                alive.insert(key);
                if (!hidden) {
                    UITextTexture& cache = uiTexts_[key];
                    const int pixelSize = static_cast<int>(std::lround(text.GetFontSize()));
                    if (!cache.attempted || cache.text != text.GetContent() || cache.font != text.GetFont() ||
                        cache.pixelSize != pixelSize || cache.bold != text.IsBold() || cache.align != text.GetAlignIndex()) {
                        RetireUI(nullptr, cache.handle);    // 古い方は、GPU が使い終わってから解放する
                        cache = UITextTexture{};
                        cache.attempted = true;
                        cache.text = text.GetContent();
                        cache.font = text.GetFont();
                        cache.pixelSize = pixelSize;
                        cache.bold = text.IsBold();
                        cache.align = text.GetAlignIndex();
                        cache.handle = UIPlatform::CreateTextTexture(cache.text, cache.font, cache.pixelSize,
                            cache.bold, cache.align, cache.width, cache.height);
                    }
                    if (cache.handle != UIPlatform::kInvalidTexture) {
                        UIElement element;
                        element.id = o.id;
                        element.isText = true;
                        element.center = Vector2{ position.x, position.y };
                        element.scale = scale;
                        element.size = Vector2{ cache.width * std::fabs(scale.x), cache.height * std::fabs(scale.y) };
                        element.rotation = rotation;
                        element.color = text.GetColor();
                        element.texture = cache.handle;
                        PushUIElement(element);
                    }
                }
            }

            const auto it = children.find(o.id);
            if (it == children.end()) return;
            for (const SceneObjectData* child : it->second) {
                VisitUI(data, *child, world, rotation, scale, hidden, children, alive, depth + 1);
            }
        }

        // ---------------- ボタンの選択 / 決定(Play 中) ----------------
        struct UIButtonEntry { UIButtonComponent* button = nullptr; const UIElement* element = nullptr; };

        static const UIButtonEntry* FindButtonEntry(const std::vector<UIButtonEntry>& entries, uint32_t id) {
            for (const auto& entry : entries) if (entry.element->id == id) return &entry;
            return nullptr;
        }

        // 最初に選ぶボタン: selectedOnStart のもの。無ければ一番上(同じ高さなら左)
        static uint32_t DefaultUIButton(const std::vector<UIButtonEntry>& entries) {
            const UIButtonEntry* best = nullptr;
            for (const auto& entry : entries) {
                if (!entry.button->UsesKeys()) continue;
                if (entry.button->IsSelectedOnStart()) return entry.element->id;
                if (!best || entry.element->center.y < best->element->center.y - 1.0f ||
                    (std::fabs(entry.element->center.y - best->element->center.y) <= 1.0f &&
                        entry.element->center.x < best->element->center.x)) {
                    best = &entry;
                }
            }
            return best ? best->element->id : 0;
        }

        void UpdateUIInput() {
            if (!playData_) return;

            // ---- 開いた画面(FocusUI)が閉じていたら、元の画面に戻す ----
            while (!uiFocusStack_.empty()) {
                const UIFocus top = uiFocusStack_.back();
                const SceneObjectData* root = playData_->Find(top.rootId);
                if (root && playData_->IsActiveInHierarchy(*root)) break;
                uiFocusStack_.pop_back();
                uiSelected_ = top.returnButtonId;
            }
            const uint32_t focusRoot = uiFocusStack_.empty() ? 0 : uiFocusStack_.back().rootId;

            // ---- 今操作できるボタン(描画順。1オブジェクトにつき1つ) ----
            std::vector<UIButtonEntry> buttons;
            for (const UIElement& e : uiElements_) {
                if (FindButtonEntry(buttons, e.id)) continue;
                if (focusRoot != 0 && e.id != focusRoot && !playData_->IsDescendant(e.id, focusRoot)) continue;
                auto* button = GetComponent<UIButtonComponent>(e.id);
                if (!button || !button->owner.IsActiveInHierarchy()) continue;
                buttons.push_back(UIButtonEntry{ button, &e });
            }

            Input* input = Input::GetInstance();

            // ---- マウス ----
            Vector2 pointer{ 0.0f, 0.0f };
            const bool hasPointer = UIPlatform::GetPointerPosition(pointer);
            const bool pointerMoved = hasPointer && uiHadPointer_ &&
                (std::fabs(pointer.x - uiLastPointer_.x) > 0.5f || std::fabs(pointer.y - uiLastPointer_.y) > 0.5f);
            uiHadPointer_ = hasPointer;
            uiLastPointer_ = pointer;
            const bool clicked = hasPointer && input->IsMouseButtonTriggered(Input::MouseButton::Left);

            // マウスの下にある一番手前の部品を調べる。ボタン(またはボタンの子)ならそのボタンが対象。
            // ボタンでない画像は、後ろのボタンを隠す(上に重なったパネル越しには押せない)
            const UIButtonEntry* hovered = nullptr;
            if (hasPointer) {
                for (auto it = uiElements_.rbegin(); it != uiElements_.rend(); ++it) {
                    if (!UIContains(*it, pointer)) continue;
                    const UIButtonEntry* owner = nullptr;
                    uint32_t id = it->id;
                    for (int guard = 0; guard < 64 && id != 0 && !owner; ++guard) {
                        owner = FindButtonEntry(buttons, id);
                        const SceneObjectData* o = playData_->Find(id);
                        id = o ? o->parentId : 0;
                    }
                    if (owner) {
                        if (owner->button->UsesMouse()) hovered = owner;
                        break;
                    }
                    if (!it->isText) break;
                }
            }

            // ---- キー / パッド ----
            int moveX = 0, moveY = 0;
            if (input->IsKeyTriggered(DIK_LEFT) || input->IsGamePadButtonTriggered(Input::GamePadButton::DPadLeft)) moveX = -1;
            else if (input->IsKeyTriggered(DIK_RIGHT) || input->IsGamePadButtonTriggered(Input::GamePadButton::DPadRight)) moveX = 1;
            else if (input->IsKeyTriggered(DIK_UP) || input->IsGamePadButtonTriggered(Input::GamePadButton::DPadUp)) moveY = -1;
            else if (input->IsKeyTriggered(DIK_DOWN) || input->IsGamePadButtonTriggered(Input::GamePadButton::DPadDown)) moveY = 1;
            const bool submit = input->IsKeyTriggered(DIK_RETURN) || input->IsGamePadButtonTriggered(Input::GamePadButton::A);

            // 開始時: selectedOnStart のボタンがあれば、最初から選ばれた状態(キー操作)で始める
            if (!uiInputStarted_ && !buttons.empty()) {
                uiInputStarted_ = true;
                for (const auto& entry : buttons) {
                    if (entry.button->UsesKeys() && entry.button->IsSelectedOnStart()) {
                        uiSelected_ = entry.element->id;
                        uiKeyMode_ = true;
                        break;
                    }
                }
            }

            // マウスを動かしたらマウス操作に、キーを押したらキー操作に切り替える。
            //   マウス操作 : マウスが乗っているボタンだけが強調される
            //   キー操作   : 選択中のボタンが強調される
            if (pointerMoved || clicked) uiKeyMode_ = false;
            if (!uiKeyMode_ && hovered) uiSelected_ = hovered->element->id;

            const UIButtonEntry* pressed = nullptr;
            if (clicked && hovered) {
                pressed = hovered;
            } else if (moveX != 0 || moveY != 0 || submit) {
                const UIButtonEntry* current = FindButtonEntry(buttons, uiSelected_);
                if (current && !current->button->UsesKeys()) current = nullptr;
                if (!uiKeyMode_ || !current) {
                    // 選択が見えていなかった / 無かった: まず選択を見せるだけ(このフレームは動かさない・押さない)
                    uiKeyMode_ = true;
                    if (!current) uiSelected_ = DefaultUIButton(buttons);
                } else if (submit) {
                    pressed = current;
                } else {
                    // 押した方向にある、一番近いボタンへ(真っすぐ先にあるものを優先)
                    const UIButtonEntry* best = nullptr;
                    float bestScore = FLT_MAX;
                    for (const auto& entry : buttons) {
                        if (&entry == current || !entry.button->UsesKeys()) continue;
                        const float dx = entry.element->center.x - current->element->center.x;
                        const float dy = entry.element->center.y - current->element->center.y;
                        const float along = dx * static_cast<float>(moveX) + dy * static_cast<float>(moveY);
                        if (along <= 1.0f) continue;
                        const float across = std::fabs(dx * static_cast<float>(moveY) - dy * static_cast<float>(moveX));
                        const float score = along + across * 2.0f;
                        if (score < bestScore) { bestScore = score; best = &entry; }
                    }
                    if (best) uiSelected_ = best->element->id;
                }
            } else if (uiKeyMode_ && !FindButtonEntry(buttons, uiSelected_) && !buttons.empty()) {
                // 選択中のボタンが消えた / 別の画面が開いた: 今の画面の最初のボタンを選ぶ
                uiSelected_ = DefaultUIButton(buttons);
            }

            // ---- 強調の状態を各ボタンへ ----
            std::vector<uint32_t> highlighted;
            for (const auto& entry : buttons) {
                const uint32_t id = entry.element->id;
                const bool on = uiKeyMode_ ? (id == uiSelected_ && entry.button->UsesKeys()) : (&entry == hovered);
                entry.button->SetHighlighted(on);
                if (on) highlighted.push_back(id);
            }
            for (uint32_t id : uiHighlighted_) {    // 操作対象から外れた(隠れた)ボタンの強調を消す
                if (std::find(highlighted.begin(), highlighted.end(), id) != highlighted.end()) continue;
                if (auto* button = GetComponent<UIButtonComponent>(id)) button->SetHighlighted(false);
            }
            uiHighlighted_ = std::move(highlighted);

            // ---- 決定 ----
            // Click の中でオブジェクトが増減しても大丈夫なよう、一番最後に呼ぶ(buttons はもう使わない)
            if (pressed) {
                uiSelected_ = pressed->element->id;
                pressed->button->Click();
            }
        }

        static constexpr float kDefaultUISize = 100.0f;     // 画像の無い UIImage の大きさ(width / height が 0 のとき)

        std::vector<UIElement> uiElements_;
        std::map<UIKey, std::unique_ptr<Sprite>> uiVisuals_;
        std::map<UIKey, UITextTexture> uiTexts_;
        std::vector<UIGrave> uiGraveyard_;
        uint32_t editorFocus_ = 0;
        // Play 中のボタン操作の状態
        std::vector<UIFocus> uiFocusStack_;
        std::vector<uint32_t> uiHighlighted_;
        uint32_t uiSelected_ = 0;
        bool uiKeyMode_ = false;
        bool uiInputStarted_ = false;
        bool uiHadPointer_ = false;
        Vector2 uiLastPointer_{ 0.0f, 0.0f };

        std::unordered_map<uint32_t, std::unique_ptr<Instance>> instances_;
        std::unordered_map<std::string, std::unique_ptr<Model>> models_;   // パス単位で共有
        std::vector<Grave> graveyard_;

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
