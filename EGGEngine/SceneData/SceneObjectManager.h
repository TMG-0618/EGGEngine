#pragma once
// ============================================================
// SceneObjectManager : SceneData(データ) → Model + WorldTransform(実体) の同期役
//   Sync() を毎フレーム呼ぶだけで、追加/削除/移動が全部反映される。
//   → エディタは SceneData を書き換えるだけでよい。
// ============================================================
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "SceneData.h"
#include "EGGEngine/Model/Model.h"                  // ★パスは環境に合わせて
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"

namespace EGGEngine {

    constexpr float kDegToRad = 3.14159265358979f / 180.0f;

    inline Vector3 ToRadians(const Vector3& deg) {
        return Vector3{ deg.x * kDegToRad, deg.y * kDegToRad, deg.z * kDegToRad };
    }

    // ピック/コライダー表示用。WorldTransform と同じ式で作ること
    inline Matrix4x4 MakeWorldMatrix(const SceneObjectData& o) {
        return Matrix4x4::MakeAffinMatrix(o.scale, ToRadians(o.rotate), o.translate);
    }

    class SceneObjectManager {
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
                if (!inst->applied || Differs(inst->last, o)) {
                    ApplyTransform(*inst->wt, o);
                    inst->last = o;
                    inst->last.colliders.clear();
                    inst->applied = true;
                }
            }
        }

        void Draw(const Camera& camera, const Light& light) {
            for (auto& [id, inst] : instances_) {
                if (inst->model) inst->model->Draw(*inst->wt, camera, light);
            }
        }

        // シーン終了時。GPU が止まっている(または十分待った)状態で呼ぶ
        void Clear() {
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
            if (path.empty()) return nullptr;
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

        std::unordered_map<uint32_t, std::unique_ptr<Instance>> instances_;
        std::unordered_map<std::string, std::unique_ptr<Model>> models_;   // パス単位で共有
        std::vector<Grave> graveyard_;
    };

} // namespace EGGEngine