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
// ============================================================
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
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

namespace EGGEngine {

    class SceneObjectManager : public IEventSink {
    public:
        void Sync(const SceneData& data) {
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
                inst.active = o.active;
            }
        }

        void Draw(const Camera& camera, const Light& light) {
            for (auto& [id, inst] : instances_) {
                // 編集中は無効(active=false)のオブジェクトも見えるようにする。Play 中だけ隠す
                if (inst->model && (inst->active || !playing_)) inst->model->Draw(*inst->wt, camera, light);
            }
        }

        // ============================================================
        // Play(コンポーネント実行)
        // ============================================================

        // SceneData の components から実体を作って Start。以後 UpdateComponents で毎フレーム動く。
        void StartPlay(SceneData& data) {
            StopPlay();
            playData_ = &data;

            for (const auto& o : data.objects) {
                std::vector<Component*> group;   // 同じオブジェクトに付いたコンポーネント
                for (const auto& cd : o.components) {
                    auto c = ComponentRegistry::Get().Create(cd.type);
                    if (!c) {
                        std::printf("[SceneObjectManager] unknown component: %s\n", cd.type.c_str());
                        continue;
                    }
                    c->typeName = cd.type;
                    c->owner = GameObject(&data, o.id);
                    c->events = this;
                    JsonReadVisitor reader(cd.params);
                    c->Reflect(reader);
                    group.push_back(c.get());
                    runtime_.push_back(std::move(c));
                }
                for (Component* c : group) c->siblings = group;
                groups_[o.id] = group;
            }

            ChooseStartingCamera();
            for (auto& c : runtime_) c->Start();
            playing_ = true;
        }

        void StopPlay() {
            runtime_.clear();
            groups_.clear();
            prevTriggerPairs_.clear();
            activeCamera_ = nullptr;
            playData_ = nullptr;
            playing_ = false;
        }

        bool IsPlaying() const { return playing_; }

        // Sync より前に呼ぶ(動かした結果を同じフレームで描画に反映するため)
        //   Update → トリガー判定 → LateUpdate の順
        void UpdateComponents(float dt) {
            if (!playing_) return;

            for (auto& c : runtime_) {
                if (!CanRun(*c)) continue;
                c->Update(dt);
            }

            UpdateTriggers();

            for (auto& c : runtime_) {
                if (!CanRun(*c)) continue;
                c->LateUpdate(dt);
            }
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

        // 削除済み / 無効(RunsWhenInactive でない)なコンポーネントは動かさない
        static bool CanRun(const Component& c) {
            if (!c.owner.IsValid()) return false;
            return c.owner.IsActive() || c.RunsWhenInactive();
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

        // ---------------- トリガー判定 ----------------
        // 各コライダーをワールド空間の AABB にして重なりを調べる。
        // ・回転したボックスは、それを囲む AABB で判定する(やや大きめ)
        // ・球は、それを囲む AABB で判定する
        // ・少なくとも片方が isTrigger のコライダーの組だけが対象。押し出しなどの物理は行わない
        struct TriggerBox { Vector3 mn; Vector3 mx; bool trigger; };
        struct TriggerEntry { uint32_t id; std::vector<TriggerBox> boxes; bool hasTrigger; };

        static TriggerBox MakeWorldBox(const ColliderData& c, const Matrix4x4& world) {
            TriggerBox b;
            b.trigger = c.isTrigger;
            b.mn = Vector3{ FLT_MAX, FLT_MAX, FLT_MAX };
            b.mx = Vector3{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
            auto add = [&b](const Vector3& p) {
                b.mn.x = (std::min)(b.mn.x, p.x); b.mn.y = (std::min)(b.mn.y, p.y); b.mn.z = (std::min)(b.mn.z, p.z);
                b.mx.x = (std::max)(b.mx.x, p.x); b.mx.y = (std::max)(b.mx.y, p.y); b.mx.z = (std::max)(b.mx.z, p.z);
                };

            if (c.type == "Sphere") {
                const Vector3 centre = Matrix4x4::Transform(c.center, world);
                // 拡縮込みの半径: 各軸の単位ベクトルがワールドでどれだけ伸びるかの最大値
                auto stretch = [&](const Vector3& axis) {
                    const Vector3 p = Matrix4x4::Transform(
                        Vector3{ c.center.x + axis.x, c.center.y + axis.y, c.center.z + axis.z }, world);
                    const float dx = p.x - centre.x, dy = p.y - centre.y, dz = p.z - centre.z;
                    return std::sqrt(dx * dx + dy * dy + dz * dz);
                    };
                const float r = c.radius * (std::max)({ stretch(Vector3{ 1.0f, 0.0f, 0.0f }),
                                                        stretch(Vector3{ 0.0f, 1.0f, 0.0f }),
                                                        stretch(Vector3{ 0.0f, 0.0f, 1.0f }) });
                add(Vector3{ centre.x - r, centre.y - r, centre.z - r });
                add(Vector3{ centre.x + r, centre.y + r, centre.z + r });
            } else {
                const Vector3 h{ c.size.x * 0.5f, c.size.y * 0.5f, c.size.z * 0.5f };
                for (int i = 0; i < 8; ++i) {
                    add(Matrix4x4::Transform(Vector3{
                        c.center.x + ((i & 1) ? h.x : -h.x),
                        c.center.y + ((i & 2) ? h.y : -h.y),
                        c.center.z + ((i & 4) ? h.z : -h.z) }, world));
                }
            }
            return b;
        }

        static bool Overlap(const TriggerBox& a, const TriggerBox& b) {
            return a.mn.x <= b.mx.x && a.mx.x >= b.mn.x
                && a.mn.y <= b.mx.y && a.mx.y >= b.mn.y
                && a.mn.z <= b.mx.z && a.mx.z >= b.mn.z;
        }

        void UpdateTriggers() {
            if (!playData_) return;

            // 有効でコライダーを持つオブジェクトだけを集める
            std::vector<TriggerEntry> entries;
            for (const auto& o : playData_->objects) {
                if (!o.active || o.colliders.empty()) continue;
                TriggerEntry e;
                e.id = o.id;
                e.hasTrigger = false;
                const Matrix4x4 world = ComputeWorldMatrix(*playData_, o);
                for (const auto& c : o.colliders) {
                    e.boxes.push_back(MakeWorldBox(c, world));
                    if (c.isTrigger) e.hasTrigger = true;
                }
                entries.push_back(std::move(e));
            }

            // 重なっているオブジェクトの組(小さい id が first)
            std::set<std::pair<uint32_t, uint32_t>> now;
            for (size_t i = 0; i < entries.size(); ++i) {
                for (size_t j = i + 1; j < entries.size(); ++j) {
                    const TriggerEntry& a = entries[i];
                    const TriggerEntry& b = entries[j];
                    if (!a.hasTrigger && !b.hasTrigger) continue;
                    bool hit = false;
                    for (const auto& ba : a.boxes) {
                        for (const auto& bb : b.boxes) {
                            if ((ba.trigger || bb.trigger) && Overlap(ba, bb)) { hit = true; break; }
                        }
                        if (hit) break;
                    }
                    if (hit) now.insert({ (std::min)(a.id, b.id), (std::max)(a.id, b.id) });
                }
            }

            // 前フレームとの差分から Enter / Exit を求める(通知中にデータが変わっても安全なよう、先に確定させる)
            std::vector<std::pair<uint32_t, uint32_t>> entered, exited;
            for (const auto& p : now) if (!prevTriggerPairs_.count(p)) entered.push_back(p);
            for (const auto& p : prevTriggerPairs_) if (!now.count(p)) exited.push_back(p);
            prevTriggerPairs_ = std::move(now);

            for (const auto& p : entered) DispatchTrigger(p.first, p.second, true);
            for (const auto& p : exited) DispatchTrigger(p.first, p.second, false);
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

        std::unordered_map<uint32_t, std::unique_ptr<Instance>> instances_;
        std::unordered_map<std::string, std::unique_ptr<Model>> models_;   // パス単位で共有
        std::vector<Grave> graveyard_;

        // ---- Play 中だけ存在する状態 ----
        std::vector<std::unique_ptr<Component>> runtime_;
        std::unordered_map<uint32_t, std::vector<Component*>> groups_;      // オブジェクト id → そのコンポーネント
        std::set<std::pair<uint32_t, uint32_t>> prevTriggerPairs_;
        std::function<void(const std::string&, GameObject)> eventHandler_;
        CameraComponent* activeCamera_ = nullptr;
        SceneData* playData_ = nullptr;
        bool playing_ = false;
    };

} // namespace EGGEngine