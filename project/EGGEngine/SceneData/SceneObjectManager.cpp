#include "EGGEngine/SceneData/SceneObjectManager.h"
#include "EGGEngine/Audio/Audio.h"
#include "EGGEngine/LineRenderer/LineRenderer.h"
#include "EGGEngine/Renderer/Post/CameraSilhouette.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/Model/Voxelizer.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/DebugLog/DebugLog.h"
#include "EGGEngine/Component/VoxelizeComponent.h"
#include "EGGEngine/Component/FractureComponent.h"
#include "EGGEngine/Model/Fracture.h"
#include "EGGEngine/Component/JointComponent.h"
#include "EGGEngine/Component/LightComponents.h"
#include "EGGEngine/Component/ModelAnimatorComponent.h"
#include "EGGEngine/Component/FightCharacterComponent.h"
#include "EGGEngine/Component/MaterialComponent.h"
#include "EGGEngine/Model/PrimitiveMesh.h"
#include "EGGEngine/Renderer/PBR/Environment.h"
#include "EGGEngine/Renderer/PBR/MaterialGraphLibrary.h"
#include "EGGEngine/Renderer/Shadow/ShadowMap.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"
#include "EGGEngine/Renderer/Post/PostEffectLibrary.h"
#include "EGGEngine/Renderer/Post/ScreenEffects.h"
#include "EGGEngine/Renderer/Weather/RainRenderer.h"
#include "EGGEngine/Renderer/Water/WaterRenderer.h"
#include "EGGEngine/Renderer/Water/WaterSplash.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <chrono>

namespace EGGEngine {

    namespace {
        // 当たり判定の表示設定 (エディタの Gizmos メニューから変える)
#ifdef EGG_EDITOR
        SceneObjectManager::ColliderGizmoMode gColliderGizmoMode = SceneObjectManager::ColliderGizmoMode::AttackAndSelected;
#else
        SceneObjectManager::ColliderGizmoMode gColliderGizmoMode = SceneObjectManager::ColliderGizmoMode::Off;
#endif
        float gColliderGizmoThickness = 3.0f;

        // 視錐台カリング (画面の外の物を描かない)
        bool gFrustumCulling = true;
        SceneObjectManager::CullingStats gCullingStats;
        bool gUIVisible = true;     // エディタで UI を表示するか (SetUIVisible)

        // 表示色 (RGBA 0～1)
        const Vector4 kGizmoSolid{ 0.31f, 1.0f, 0.31f, 1.0f };          // 通常のコライダー
        const Vector4 kGizmoTrigger{ 1.0f, 0.63f, 0.16f, 1.0f };        // トリガー
        const Vector4 kGizmoPlayerAttack{ 1.0f, 0.39f, 0.14f, 1.0f };   // タグ PlayerAttack
        const Vector4 kGizmoBossAttack{ 0.9f, 0.27f, 1.0f, 1.0f };      // タグ BossAttack
    }

    void SceneObjectManager::SetColliderGizmoMode(ColliderGizmoMode mode) { gColliderGizmoMode = mode; }
    SceneObjectManager::ColliderGizmoMode SceneObjectManager::GetColliderGizmoMode() { return gColliderGizmoMode; }
    void SceneObjectManager::SetColliderGizmoThickness(float thickness) { gColliderGizmoThickness = (std::max)(thickness, 1.0f); }
    float SceneObjectManager::GetColliderGizmoThickness() { return gColliderGizmoThickness; }
    void SceneObjectManager::SetFrustumCulling(bool enabled) { gFrustumCulling = enabled; }
    bool SceneObjectManager::GetFrustumCulling() { return gFrustumCulling; }
    const SceneObjectManager::CullingStats& SceneObjectManager::GetCullingStats() { return gCullingStats; }
#ifdef EGG_EDITOR
    void SceneObjectManager::SetUIVisible(bool visible) { gUIVisible = visible; }
#else
    void SceneObjectManager::SetUIVisible(bool) {}     // ゲームでは常に表示
#endif
    bool SceneObjectManager::IsUIVisible() { return gUIVisible; }

    void SceneObjectManager::Sync(const SceneData& data) {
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
            // Voxelize が付いていれば、立方体のドットに作り直したモデル ("voxel:...")
            std::string wantedPath = o.modelPath;
            if (!o.modelPath.empty()) {
                bool own = false;
                for (const ComponentData& cd : o.components) {
                    if (cd.type == "Voxelize") { wantedPath = Voxelizer::MakePath(o.modelPath, Voxelize::Read(cd.params)); own = true; break; }
                }
                // Fracture : 編集中だけ、切り分けた破片を外へずらして見せる (previewSpread > 0 のとき。"fracture:v...")
                if (!own && !playing_) {
                    for (const ComponentData& cd : o.components) {
                        if (cd.type != "Fracture") continue;
                        const float spread = FractureComponent::ReadPreviewSpread(cd.params);
                        if (FractureComponent::ReadEnabled(cd.params) && spread > 0.0f) {
                            const Fracture::Settings settings = FractureComponent::ReadSettings(cd.params);
                            if (!settings.planes.empty()) {
                                wantedPath = Fracture::MakePreviewPath(o.modelPath, settings, spread);
                                own = true;
                            }
                        }
                        break;
                    }
                }
                // シーン全体のボクセル : Voxelize の無い物も、ワールドの大きさ voxelSize のドットにする
                //   (モデルの中の長さに直す。ボーン付き・UI の中の物はそのまま)
                if (!own && data.lighting.voxelEnabled && !inst->inUI) {
                    const auto base = models_.find(o.modelPath);
                    const bool skinned = base != models_.end() && base->second && base->second->GetSkin();
                    if (!skinned) {
                        const Matrix4x4 world = ComputeWorldMatrix(data, o);
                        float scale = 0.0f;
                        for (int row = 0; row < 3; ++row) {
                            scale = (std::max)(scale, std::sqrt(world.m[row][0] * world.m[row][0] + world.m[row][1] * world.m[row][1] + world.m[row][2] * world.m[row][2]));
                        }
                        if (scale > 1e-4f) {
                            Voxelizer::Settings settings;
                            // 拡大が少し違うだけで作り直さないよう、有効数字 3 桁にそろえる
                            // 拡大が変わり続ける物 (エフェクトのかけら・脈打つ枠・体力のバーなど) で、拡大ごとにモデルを
                            // 作り直して増え続けないよう (GPU のメモリが尽きて落ちる)、拡大を 1/8 オクターブ (約 9%) 刻みにそろえる。
                            // 拡大 1 の物はそのまま (シーンの格子とぴったり)
                            const float qscale = std::fabs(scale - 1.0f) < 1e-3f ? 1.0f : std::exp2(std::round(std::log2(scale) * 8.0f) / 8.0f);
                            const float local = data.lighting.voxelSize / qscale;
                            const float digits = std::pow(10.0f, std::floor(std::log10(local)) - 2.0f);
                            settings.voxelSize = std::round(local / digits) * digits;
                            settings.threshold = data.lighting.voxelThreshold;
                            settings.dotLighting = false;       // ライトはシーン全体の設定 (ワールドのマス) で
                            wantedPath = Voxelizer::MakePath(o.modelPath, settings);
                        }
                    }
                }
            }
            if (!inst->model || inst->loadedPath != wantedPath) {
                // ドットの作り直しは重いので、設定をいじっている間 (値が変わり続けている間) は前のモデルのまま待つ
                bool load = true;
                if (inst->model && Voxelizer::IsVoxelPath(wantedPath) && models_.find(wantedPath) == models_.end()) {
                    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                    if (inst->pendingPath != wantedPath) {
                        inst->pendingPath = wantedPath;
                        inst->pendingSince = now;
                        load = false;
                    } else {
                        load = now - inst->pendingSince > 0.35;
                    }
                }
                if (load) {
                    inst->model = GetOrLoadModel(wantedPath);   // 失敗時 nullptr(毎フレーム再試行)
                    inst->loadedPath = wantedPath;
                    inst->pendingPath.clear();
                    inst->applied = false;
                }
            }
            inst->castShadows = o.castShadows;
            inst->receiveShadows = o.receiveShadows;
        }

        RetireUnusedPrimitiveModels();

        // 関節の姿勢 (行列の計算に使うので、トランスフォームを反映する前に作っておく)
        RefreshJointStates(data);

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

        SyncMaterials(data);
        SyncPostEffects(data);
        SyncWeather(data);
        SyncWater(data);
        SyncUI(data);
    }

    void SceneObjectManager::Draw(const Camera& camera, Light& light) {
        // ポストプロセス : 不透明な 3D の物 (とスカイボックス) を HDR に描き、ブルーム・色の調整をしてから画面に出す
        const bool postProcess = syncedData_ && syncedData_->postProcess.enabled;
        if (syncedData_) {
            Vector3 direction = syncedData_->lighting.direction;
            if (Vector3::Length(direction) <= 0.001f) direction = { 0.0f, -1.0f, 0.0f };
            else direction = Vector3::Normalize(direction);
            light.SetDirection(direction);
            light.SetColor(syncedData_->lighting.color);
            // 平行光源をオフにしたら強さ 0 (拡散反射も鏡面反射も消える)。ポイントライト・スポットライトはそのまま
            light.SetIntensity(syncedData_->lighting.enabled ? syncedData_->lighting.intensity : 0.0f);
            light.SetLightingMode(static_cast<LightingMode>((std::clamp)(syncedData_->lighting.mode, 0, 2)));
            light.SetMinBrightness(syncedData_->lighting.minBrightness);
            light.SetSpecularMode(static_cast<SpecularMode>((std::clamp)(syncedData_->lighting.specularMode, 0, 2)));
            light.SetShininess(syncedData_->lighting.shininess);
            // シーン全体のボクセル : ライト・影をドットのマスごとに
            light.SetVoxelLightSize(syncedData_->lighting.voxelEnabled && syncedData_->lighting.voxelLighting ? syncedData_->lighting.voxelSize : 0.0f);
            ApplyPointLights(light);
            ApplySpotLights(light);
            gCullingStats.shadowDrawn = gCullingStats.shadowCulled = 0;     // 影を描かないフレームは 0
            // 影 : まず、影を落とす物を光から見た奥行きとして描く (この後の描画で、それを見て暗くする)
            if (syncedData_->shadows.enabled && syncedData_->shadows.directional && ShadowMap::Get().IsDirectionalEnabled()) DrawShadowCasters(camera, direction);
            // ポイントライト・スポットライトの影 (ライトの shadows がオンの物)
            if (syncedData_->shadows.enabled && ShadowMap::Get().IsEnabled()) DrawLocalShadowCasters();
            if (postProcess) PostProcess::Get().BeginScene(syncedData_->postProcess, syncedData_->environment);
            // 背景 : 環境をそのまま描く (画面の一番奥。この後に描く物で隠れる)
            if (syncedData_->environment.background == "Skybox") Environment::Get().DrawSkybox(camera);
        }
        // 不透明な物はすぐ描く。半透明 (ブレンドあり) の物は、奥の物が全部描き終わってから、遠い順に描く
        //   (半透明の物は奥行きを書かないので、先に描くと後から描いた奥の物で上書きされてしまう)
        std::vector<std::pair<float, uint32_t>> transparent;
        const Vector3 eye = camera.GetWorldPosition();
        lastEye_ = eye;     // 水たまりをカメラに近い順に選ぶため (次の Sync で使う)
        // 視錐台カリング : カメラに映らない物は描かない (ボーン付きのポーズの計算・定数の書き込みも省ける)
        const Frustum view = Frustum::FromViewProjection(camera.GetViewProjectionMatrix());
        CullingStats stats;
        stats.shadowDrawn = gCullingStats.shadowDrawn;      // 影の数は DrawShadowCasters で数えた物 (この前に呼ばれる)
        stats.shadowCulled = gCullingStats.shadowCulled;
        for (auto& [id, inst] : instances_) {
            inst->visible = false;
            // 編集中は無効(active=false)のオブジェクトも見えるようにする。Play 中だけ隠す
            if (!inst->model || !(inst->active || !playing_)) continue;
            if (inst->inUI) continue;       // UI の中の 3D は、UI の順番で描く (DrawUI)
            if (gFrustumCulling && !InFrustum(*inst, view)) {
                ++stats.culled;
                continue;
            }
            inst->visible = true;
            ++stats.drawn;
            if (IsInstanceTransparent(*inst)) {
                const Matrix4x4& m = inst->wt->matWorld_;
                const float dx = m.m[3][0] - eye.x, dy = m.m[3][1] - eye.y, dz = m.m[3][2] - eye.z;
                transparent.emplace_back(dx * dx + dy * dy + dz * dz, id);
                continue;
            }
            DrawInstance(id, *inst, camera, light);
        }
        gCullingStats = stats;
        // 水面 (WaterVolume)。不透明な物の後 (底の奥行きを読んで、水の厚さを測る)、パーティクル・雨より前
        for (const WaterEntry& water : waters_) {
            auto ripple = waterRipples_.find(water.key);
            WaterRenderer::Get().Render(camera, water.constants, ripple != waterRipples_.end() ? ripple->second.get() : nullptr);
        }
        // 水しぶきの粒 (水ごとの色で)
        splash_.BeginFrame();
        for (const WaterEntry& water : waters_) splash_.Render(camera, water.key, water.splashLook);
        // パーティクル (半透明なので、不透明なモデルの後に描く)。ポストプロセスが有効なら HDR に描くので、
        // 明るい粒 (エミッターの intensity > 1) はブルームで光がにじむ
        particles_.Draw(camera);
        // 雨粒 (Rain コンポーネント)。パーティクルと同じく、ポストプロセスが有効なら HDR に描く
        for (const RainEntry& rain : rains_) {
            RainConstants constants = rain.constants;
            if (rain.followCamera) {
                // カメラのまわりの箱。上の方を広く取る (下の雨粒は地面に隠れるので)
                constants.center = eye;
                constants.center.y += constants.areaSize.y * 0.2f;
            }
            RainRenderer::Get().Render(camera, constants);
        }

        // HDR → ブルーム・色の調整 → シーンの画面。この後 (半透明の物・UI) は今まで通りシーンの画面に描く
        if (postProcess) PostProcess::Get().EndScene();
        if (!transparent.empty()) {
            std::sort(transparent.begin(), transparent.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            // シーンがこの後に描く物 (タイルマップ・プレイヤーなど) よりも後に描くため、UI と同じく予約して描く
            UIPlatform::QueueDraw([this, transparent, &camera, &light]() {
                for (const auto& [distance, id] : transparent) {
                    auto it = instances_.find(id);
                    if (it != instances_.end() && it->second && it->second->model) DrawInstance(id, *it->second, camera, light);
                }
            });
        }

        // カメラの追う相手のシルエット (CameraRig の silhouette) : 物に隠れている所だけを色で描く (ポストエフェクトの前)
        if (playing_) {
            const CameraOcclusionFrame& occlusion = CameraOcclusionFrame::Get();
            if (occlusion.active && occlusion.silhouette && occlusion.targetId != 0 && occlusion.cameraObject == GetActiveCameraObject()) {
                UIPlatform::QueueDraw([this, &camera]() { DrawCameraSilhouette(camera); });
            }
        }

        // ポストエフェクト (PostEffect コンポーネント) : 半透明の物・パーティクルまで描いた画面に掛ける。UI には掛けない
        //   (半透明の物と同じく予約して、UI より先に描く)
        if (!postEffects_.empty()) UIPlatform::QueueDraw([this, &camera]() { RenderPostEffects(camera); });

        // 当たり判定の表示 (線は EGGEngine::Run が、シーンを描き終わった後にまとめて描く)
        LineRenderer::GetInstance()->SetCamera(camera);
        DrawColliderGizmos();
        // フィールドの範囲 (白い立方体) と流れる線、エミッターの形 (エディタのみ)。
        // 編集中だけ出す (Play 中に出すと、ゲーム画面にエミッターの印が残って見えるため)
        if (!playing_) particles_.DrawDebug();
        if (!playing_) DrawPointLightGizmos();
        if (!playing_) DrawCameraAreaGizmos();
        if (!playing_) DrawEmptyMarkers();
        if (!playing_) DrawCameraFrustums(camera.aspectRatio);
        if (!playing_) DrawSpotLightGizmos();
        if (!playing_) DrawPuddleGizmos();
        if (!playing_) DrawWaterGizmos();

        // UI は、シーンがこの後に描く物(タイルマップ・プレイヤーなど)よりも手前に出したいので、
        // ここでは予約だけして、シーンの Draw が終わった後(EGGEngine::Run)に描く
        uiLight_ = &light;
        if (!uiElements_.empty() && gUIVisible) UIPlatform::QueueDraw([this]() { DrawUI(); });
    }

    bool SceneObjectManager::InFrustum(const Instance& inst, const Frustum& frustum) {
        if (!inst.model || !inst.wt) return true;
        const Vector3& lo = inst.model->GetBoundsMin();
        const Vector3& hi = inst.model->GetBoundsMax();
        // 描くときと同じく、モデルの Root の行列 (glTF など) を先に掛ける
        const Matrix4x4 world = Matrix4x4::Multiply(inst.model->GetRootMatrix(), inst.wt->matWorld_);
        // ボーン付きは、アニメーションで外枠 (動かす前の形) からはみ出すので、外枠の大きさの半分だけ広げて見る
        float margin = 0.0f;
        if (inst.model->GetSkin()) {
            margin = (std::max)({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) * 0.5f;
            float scale = 0.0f;
            for (int r = 0; r < 3; ++r) scale = (std::max)(scale, std::sqrt(world.m[r][0] * world.m[r][0] + world.m[r][1] * world.m[r][1] + world.m[r][2] * world.m[r][2]));
            margin *= scale;
        }
        return frustum.IntersectsBounds(lo, hi, world, margin);
    }

    bool SceneObjectManager::IsObjectVisible(uint32_t objectId) {
        if (!gFrustumCulling) return true;
        const SceneData* data = playData_ ? playData_ : syncedData_;
        // そのオブジェクトと子・孫 (Body などにモデルがあるキャラクター) のどれかが映っていれば見えている
        std::vector<uint32_t> ids{ objectId };
        for (size_t i = 0; i < ids.size() && i < 256; ++i) {
            auto it = instances_.find(ids[i]);
            if (it != instances_.end() && it->second && it->second->model && it->second->visible) return true;
            if (!data) continue;
            for (const auto& o : data->objects) if (o.parentId == ids[i] && o.id != ids[i]) ids.push_back(o.id);
        }
        return false;
    }

    void SceneObjectManager::DrawInstance(uint32_t id, Instance& inst, const Camera& camera, const Light& light,
        const WorldTransform* worldOverride) {
        // ボーン付きモデルのアニメーション : オブジェクトごとの頂点バッファにポーズを書いてから描く
        const SkinnedModelInstance* skin = PrepareSkin(id, inst);
        const WorldTransform& wt = worldOverride ? *worldOverride : *inst.wt;
        // UI の中の 3D は、シーンの影を受けない (シーンとは別の空間にいるため)
        const bool shadows = !inst.inUI && inst.receiveShadows && syncedData_ && syncedData_->shadows.enabled && ShadowMap::Get().IsEnabled();
        if (inst.pbr) {
            inst.model->DrawPBR(wt, camera, light, inst.pbr->params, skin);   // 影はマテリアルの receiveShadows
        } else if (shadows) {
            inst.model->DrawWithShadows(wt, camera, light, skin);
        } else if (skin) {
            inst.model->DrawSkinned(wt, camera, light, *skin);
        } else {
            inst.model->Draw(wt, camera, light);
        }
    }

    // ============================================================
    // UI の中の 3D
    // ============================================================
    float SceneObjectManager::UI3DCameraDistance() {
        return UIPlatform::kReferenceHeight * 0.5f / std::tan(kUI3DFovY * 0.5f);
    }

    bool SceneObjectManager::ProjectUI3D(const Vector3& point, Vector2& out) {
        const float distance = UI3DCameraDistance();
        const float depth = point.z + distance;
        if (depth <= 1.0f) return false;
        const float k = distance / depth;
        const float halfW = UIPlatform::kReferenceWidth * 0.5f, halfH = UIPlatform::kReferenceHeight * 0.5f;
        out.x = halfW + (point.x - halfW) * k;
        out.y = halfH - (point.y + halfH) * k;
        return true;
    }

    Camera& SceneObjectManager::UICamera() {
        if (!uiCamera_) {
            uiCamera_ = std::make_unique<Camera>();
            const float distance = UI3DCameraDistance();
            uiCamera_->fovY = kUI3DFovY;
            uiCamera_->aspectRatio = UIPlatform::kReferenceWidth / UIPlatform::kReferenceHeight;
            uiCamera_->nearZ = 1.0f;
            uiCamera_->farZ = distance * 10.0f;
            // 画面の真ん中 (UI 空間の (640, -360)) の正面から +z を見る
            uiCamera_->translate = Vector3{ UIPlatform::kReferenceWidth * 0.5f, -UIPlatform::kReferenceHeight * 0.5f, -distance };
            uiCamera_->rotate = Vector3{ 0.0f, 0.0f, 0.0f };
            uiCamera_->Initialize();
        }
        return *uiCamera_;
    }

    const SkinnedModelInstance* SceneObjectManager::PrepareSkin(uint32_t id, Instance& inst) {
        // 格ゲーのキャラ (FightCharacter) : Play 中は、技のポーズをボーンに写して描く (ModelAnimator より先)
        if (playing_ && inst.model && inst.model->GetSkin()) {
            if (FightCharacterComponent* fight = GetComponent<FightCharacterComponent>(id)) {
                std::vector<Matrix4x4>& bones = fightBoneScratch_;
                if (fight->BuildBoneWorld(*inst.model, bones)) {
                    if (!inst.skin || inst.skin->GetModel() != inst.model) {
                        inst.skin = std::make_unique<SkinnedModelInstance>(*inst.model);
                    }
                    inst.skin->SetBoneWorld(bones);
                    return inst.skin.get();
                }
            }
        }
        int clip = -1;
        float time = 0.0f;
        if (!GetAnimationPose(id, inst, clip, time)) return nullptr;
        if (!inst.skin || inst.skin->GetModel() != inst.model) {
            inst.skin = std::make_unique<SkinnedModelInstance>(*inst.model);
        }
        inst.skin->Update(clip, time);      // 同じポーズなら何もしない (影と本体で 2 回呼んでも 1 回分)
        return inst.skin.get();
    }

    // ============================================================
    // 影を落とす物
    // ============================================================
    void SceneObjectManager::DrawShadowCasters(const Camera& camera, const Vector3& lightDirection) {
        ShadowMap& shadowMap = ShadowMap::Get();
        if (!shadowMap.BeginCasterPass(camera, lightDirection)) return;
        // 影の範囲 (光から見た正射影の箱) の外の物は描かない。手前の面は使わない
        //   (範囲より光の側にある高い物の影も落とすため。BeginCasterPass は光の始まりを手前に下げている)
        const Frustum shadowBox = Frustum::FromViewProjection(shadowMap.GetLightViewProjection(), false, true);
        gCullingStats.shadowDrawn = gCullingStats.shadowCulled = 0;
        DrawCasterObjects(shadowMap.GetLightViewProjectionAddress(), nullptr, 0.0f, gFrustumCulling ? &shadowBox : nullptr);
        shadowMap.EndCasterPass();
    }

    void SceneObjectManager::DrawCasterObjects(D3D12_GPU_VIRTUAL_ADDRESS viewProjection, const Vector3* lightPosition, float range,
        const Frustum* cull) {
        for (auto& [id, inst] : instances_) {
            // 見えている物 (編集中は無効の物も見えている) のうち、不透明で「影を落とす」物
            if (!inst->model || !(inst->active || !playing_) || !inst->castShadows) continue;
            if (inst->inUI) continue;       // UI の中の 3D はシーンに影を落とさない
            if (IsInstanceTransparent(*inst)) continue;
            if (lightPosition) {
                // ライトの届く範囲の外の物は描かない (モデルを囲む球で大まかに)
                const Matrix4x4& m = inst->wt->matWorld_;
                const Vector3& lo = inst->model->GetBoundsMin();
                const Vector3& hi = inst->model->GetBoundsMax();
                const Vector3 center = Matrix4x4::Transform(Vector3{ (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f }, m);
                float scale = 0.0f;
                for (int r = 0; r < 3; ++r) scale = (std::max)(scale, std::sqrt(m.m[r][0] * m.m[r][0] + m.m[r][1] * m.m[r][1] + m.m[r][2] * m.m[r][2]));
                const float radius = Vector3::Length(Vector3{ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) * 0.5f * scale;
                const Vector3 d{ center.x - lightPosition->x, center.y - lightPosition->y, center.z - lightPosition->z };
                if (Vector3::Length(d) - radius > range) continue;
            }
            if (cull) {
                if (!InFrustum(*inst, *cull)) { ++gCullingStats.shadowCulled; continue; }
                ++gCullingStats.shadowDrawn;
            }
            inst->model->DrawShadowCaster(*inst->wt, viewProjection, PrepareSkin(id, *inst));
        }
    }

    // ============================================================
    // ポストエフェクト
    // ============================================================
    void SceneObjectManager::SyncPostEffects(const SceneData& data) {
        postEffects_.clear();
        for (const auto& o : data.objects) {
            int index = 0;      // このオブジェクトの何番目の PostEffect か (Play 中の実体と合わせる)
            for (const ComponentData& cd : o.components) {
                if (cd.type != "PostEffect") continue;
                const int nth = index++;
                if (!data.IsActiveInHierarchy(o)) continue;
                // Play 中は実行中のコンポーネントの値 (スクリプトから変えられる)、編集中はシーンデータの値
                PostEffectSettings settings;
                const PostEffectComponent* live = nullptr;
                if (playing_) {
                    auto group = groups_.find(o.id);
                    if (group != groups_.end()) {
                        int k = 0;
                        for (Component* component : group->second) {
                            if (auto* typed = dynamic_cast<PostEffectComponent*>(component)) {
                                if (k++ == nth) { live = typed; break; }
                            }
                        }
                    }
                }
                settings = live ? live->Settings() : ReadPostEffectSettings(cd.params);
                if (!settings.enabled || settings.graph.empty() || settings.intensity <= 0.0f) continue;
                PostEffectAsset* asset = PostEffectLibrary::Get().Acquire(settings.graph);
                if (!asset) continue;
                postEffects_.push_back({ o.id, settings, asset });
            }
        }
        if (postEffects_.empty()) return;
        // 掛ける順番 (order の小さい順。同じならシーンの並び順)
        std::stable_sort(postEffects_.begin(), postEffects_.end(),
            [](const PostEffectEntry& a, const PostEffectEntry& b) { return a.settings.order < b.settings.order; });
        PostEffectLibrary::Get().Update();      // グラフのシェーダー・画像 (更新中に。1 フレームに 1 回だけ動く)
    }

    // ============================================================
    // 天気 (Rain コンポーネント)
    // ============================================================
    void SceneObjectManager::SyncWeather(const SceneData& syncData) {
        rains_.clear();
        // Play 中は実行中のコンポーネントの値 (スクリプトから変えられる)、編集中はシーンデータの値
        const SceneData& data = (playing_ && playData_) ? *playData_ : syncData;
        bool found = false;
        RainSettings first;
        for (const auto& o : data.objects) {
            int index = 0;      // このオブジェクトの何番目の Rain か (Play 中の実体と合わせる)
            for (const ComponentData& cd : o.components) {
                if (cd.type != "Rain") continue;
                const int nth = index++;
                if (!data.IsActiveInHierarchy(o)) continue;
                const RainComponent* live = nullptr;
                if (playing_) {
                    auto group = groups_.find(o.id);
                    if (group != groups_.end()) {
                        int k = 0;
                        for (Component* component : group->second) {
                            if (auto* typed = dynamic_cast<RainComponent*>(component)) {
                                if (k++ == nth) { live = typed; break; }
                            }
                        }
                    }
                }
                const RainSettings s = live ? live->Settings() : ReadRainSettings(cd.params);
                if (!s.enabled) continue;
                if (!found) { first = s; found = true; }

                // ---- 雨粒 ----
                const uint32_t drops = static_cast<uint32_t>(static_cast<float>(s.maxDrops) * s.intensity);
                if (drops == 0) continue;
                RainEntry entry;
                RainConstants& c = entry.constants;
                c.time = weatherTime_;
                c.center = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, ComputeWorldMatrix(data, o));
                c.fallSpeed = s.fallSpeed;
                c.areaSize = s.areaSize;
                c.dropLength = s.dropLength;
                c.wind = s.wind;
                c.dropWidth = s.dropWidth;
                c.color = s.color;
                c.dropCount = drops;
                c.nearFade = s.nearFade;
                c.brightness = s.brightness;
                entry.followCamera = s.followCamera;
                rains_.push_back(entry);
            }
        }

        // ---- 濡れ具合 ----
        //   降っている間は wetSpeed で濡れていき、止む (Rain が無い・intensity 0) と drySpeed で乾く。
        //   編集中は、すぐに降り続けたときの濡れ具合にする (Play しなくても見た目を確かめられる)
        const bool raining = found && first.intensity > 0.0f;
        if (found) weatherSettings_ = first;
        const float target = raining ? first.wetness * (std::min)(1.0f, first.intensity * 2.0f) : 0.0f;
        if (!playing_) {
            wetness_ = target;
        } else if (!weatherWasPlaying_) {
            wetness_ = target;      // Play を始めたときは、もう濡れている所から
        } else if (wetness_ < target) {
            wetness_ = (std::min)(target, wetness_ + weatherSettings_.wetSpeed * weatherDt_);
        } else {
            wetness_ = (std::max)(target, wetness_ - weatherSettings_.drySpeed * weatherDt_);
        }
        weatherWasPlaying_ = playing_;

        weatherGpu_ = WeatherGpu{};
        SyncPuddles(data);
        if (wetness_ <= 0.001f) {
            // 雨は無くても、水たまりの中の波紋だけは「降っている間」出す
            if (raining) {
                weatherGpu_.rippleStrength = weatherSettings_.ripples;
                weatherGpu_.rippleDensity = 0.1f + 0.8f * first.intensity;
                weatherGpu_.rippleSize = weatherSettings_.rippleSize;
                weatherGpu_.time = weatherTime_;
            }
            return;
        }
        const RainSettings& s = weatherSettings_;
        weatherGpu_.wetness = wetness_;
        weatherGpu_.rippleStrength = raining ? s.ripples : 0.0f;    // 止んだら波紋は出ない
        weatherGpu_.rippleDensity = raining ? 0.1f + 0.8f * first.intensity : 0.0f;
        weatherGpu_.rippleSize = s.rippleSize;
        weatherGpu_.darkening = s.darkening;
        weatherGpu_.time = weatherTime_;
        weatherGpu_.reflectionColor[0] = s.reflectionColor.x;
        weatherGpu_.reflectionColor[1] = s.reflectionColor.y;
        weatherGpu_.reflectionColor[2] = s.reflectionColor.z;
        weatherGpu_.reflectionColor[3] = s.reflectionColor.w;
    }

    // ============================================================
    // 水たまり (Puddle コンポーネント)
    // ============================================================
    void SceneObjectManager::SyncPuddles(const SceneData& data) {
        struct Candidate { float distance; PuddleGpu gpu; };
        std::vector<Candidate> candidates;
        for (const auto& o : data.objects) {
            int index = 0;
            for (const ComponentData& cd : o.components) {
                if (cd.type != "Puddle") continue;
                const int nth = index++;
                if (!data.IsActiveInHierarchy(o)) continue;
                const PuddleComponent* live = nullptr;
                if (playing_) {
                    auto group = groups_.find(o.id);
                    if (group != groups_.end()) {
                        int k = 0;
                        for (Component* component : group->second) {
                            if (auto* typed = dynamic_cast<PuddleComponent*>(component)) {
                                if (k++ == nth) { live = typed; break; }
                            }
                        }
                    }
                }
                const PuddleSettings s = live ? live->Settings() : ReadPuddleSettings(cd.params);
                if (!s.enabled) continue;
                const std::vector<Vector3> outline = PuddleShape::SampleOutline(PuddleShape::ReadPoints(s.points), static_cast<int>(PuddleGpu::kMaxPoints));
                if (outline.size() < 3) continue;

                const Matrix4x4 world = ComputeWorldMatrix(data, o);
                Candidate c;
                PuddleGpu& g = c.gpu;
                g.worldToLocal = Matrix4x4::Inverse(world);
                float minX = FLT_MAX, minZ = FLT_MAX, maxX = -FLT_MAX, maxZ = -FLT_MAX;
                for (size_t i = 0; i < outline.size(); ++i) {
                    g.points[i * 2 + 0] = outline[i].x;
                    g.points[i * 2 + 1] = outline[i].z;
                    minX = (std::min)(minX, outline[i].x);
                    minZ = (std::min)(minZ, outline[i].z);
                    maxX = (std::max)(maxX, outline[i].x);
                    maxZ = (std::max)(maxZ, outline[i].z);
                }
                // 範囲は、まわりの湿った輪とぼかしの分だけ広げる
                const float margin = s.rimWidth + s.edgeSoftness;
                g.bounds[0] = minX - margin;
                g.bounds[1] = minZ - margin;
                g.bounds[2] = maxX + margin;
                g.bounds[3] = maxZ + margin;
                g.edgeSoftness = s.edgeSoftness;
                g.rimWidth = s.rimWidth;
                // 上下の範囲はワールドの m。ローカルの長さにする (オブジェクトの y の拡大で割る)
                const float scaleY = Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, world));
                g.heightRange = s.heightRange / (std::max)(scaleY, 1e-4f);
                g.pointCount = static_cast<float>(outline.size());
                Vector3 up = Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, Matrix4x4::Transpose(g.worldToLocal));
                up = Vector3::Length(up) > 1e-6f ? Vector3::Normalize(up) : Vector3{ 0.0f, 1.0f, 0.0f };
                g.up[0] = up.x; g.up[1] = up.y; g.up[2] = up.z;
                g.darkening = s.darkening;
                g.waterColor[0] = s.waterColor.x;
                g.waterColor[1] = s.waterColor.y;
                g.waterColor[2] = s.waterColor.z;
                g.waterColor[3] = s.waterColor.w;
                g.ripples = s.ripples;
                const Vector3 center = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);
                c.distance = Vector3::Length(center - lastEye_);
                candidates.push_back(c);
            }
        }
        // 描けるのはカメラに近い kMaxPuddles 個まで
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
        puddleSet_.count = static_cast<uint32_t>((std::min)(candidates.size(), static_cast<size_t>(PuddleSetGpu::kMaxPuddles)));
        for (uint32_t i = 0; i < puddleSet_.count; ++i) puddleSet_.puddles[i] = candidates[i].gpu;
    }

    void SceneObjectManager::DrawPuddleGizmos() {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        for (const auto& o : syncedData_->objects) {
            for (const ComponentData& cd : o.components) {
                if (cd.type != "Puddle") continue;
                const std::vector<Vector3> outline = PuddleShape::SampleOutline(PuddleShape::ReadPoints(cd.params.value("points", nlohmann::json::array())), 48);
                if (outline.size() < 3) continue;
                const bool selected = o.id == editorFocus_;
                const Vector4 color = selected ? Vector4{ 0.45f, 0.85f, 1.0f, 1.0f } : Vector4{ 0.35f, 0.7f, 1.0f, 0.5f };
                const Matrix4x4 world = ComputeWorldMatrix(*syncedData_, o);
                for (size_t i = 0; i < outline.size(); ++i) {
                    const Vector3 a = Matrix4x4::Transform(outline[i], world);
                    const Vector3 b = Matrix4x4::Transform(outline[(i + 1) % outline.size()], world);
                    lines->AddLine(a, b, color, selected ? 2.5f : 1.5f);
                }
            }
        }
    }

    // ============================================================
    // 水 (WaterVolume コンポーネント)
    // ============================================================
    namespace {
        // うねり (Gerstner 波 4 つ) とさざ波 (4 つ) の値を、設定から決める
        void FillWaterWaves(WaterConstants& c, const WaterSettings& s) {
            constexpr float kPi = 3.14159265f;
            constexpr float kGravity = 9.8f;
            const float wind = s.windDirection * kPi / 180.0f;
            // うねり : 一番長い波と、少しずつ短く・向きの違う波
            const float lengths[4] = { 1.0f, 0.62f, 0.38f, 0.24f };
            const float amplitudes[4] = { 1.0f, 0.55f, 0.32f, 0.2f };
            const float angles[4] = { 0.0f, 0.42f, -0.55f, 0.95f };
            for (int i = 0; i < 4; ++i) {
                const float wavelength = s.waveLength * lengths[i];
                const float k = 2.0f * kPi / wavelength;
                const float omega = std::sqrt(kGravity * k) * s.waveSpeed;    // 深い水の波の速さ (c = √(g / k))
                const float amplitude = s.waveHeight * 0.5f * amplitudes[i];
                // とがり Q : 全部の波の Q k A の合計が 1 を超えると、波の山が裏返るので抑える
                const float q = amplitude > 0.0f ? (std::min)(1.0f, s.choppiness / (k * amplitude * 4.0f)) : 0.0f;
                c.waves[i][0] = std::cos(wind + angles[i]);
                c.waves[i][1] = std::sin(wind + angles[i]);
                c.waves[i][2] = k;
                c.waves[i][3] = amplitude;
                c.wavesB[i][0] = omega;
                c.wavesB[i][1] = q;
            }
            // さざ波 : 短い波 (法線だけ)。傾き (k A) が同じくらいになる高さにする
            const float detailLengths[4] = { 0.11f, 0.071f, 0.046f, 0.031f };
            const float detailAngles[4] = { 0.3f, -0.8f, 1.6f, -2.2f };
            for (int i = 0; i < 4; ++i) {
                const float wavelength = (std::max)(s.waveLength * detailLengths[i], 0.06f);
                const float k = 2.0f * kPi / wavelength;
                c.details[i][0] = std::cos(wind + detailAngles[i]);
                c.details[i][1] = std::sin(wind + detailAngles[i]);
                c.details[i][2] = k;
                c.details[i][3] = 0.035f / k;
                c.detailsB[i][0] = std::sqrt(kGravity * k) * s.waveSpeed;
            }
        }

    }

    void SceneObjectManager::SyncWater(const SceneData& syncData) {
        waters_.clear();
        const SceneData& data = (playing_ && playData_) ? *playData_ : syncData;
        // オブジェクトのコライダー全部を囲む箱 (ワールド)。コライダーが無ければ false
        auto WorldColliderBounds = [](const SceneObjectData& o, const Matrix4x4& world, CollisionShapes::AABB& out) -> bool {
            bool any = false;
            for (const ColliderData& c : o.colliders) {
                if (c.isTrigger) continue;
                const WorldCollider wc = MakeWorldCollider(c, world);
                CollisionShapes::AABB b = wc.aabb;
                if (wc.sphere) {
                    const Vector3 r{ wc.ball.radius, wc.ball.radius, wc.ball.radius };
                    b = { wc.ball.center - r, wc.ball.center + r };
                } else if (wc.capsule) {
                    const Vector3 r{ wc.capsuleRadius, wc.capsuleRadius, wc.capsuleRadius };
                    b.min = Vector3{ (std::min)(wc.segmentStart.x, wc.segmentEnd.x), (std::min)(wc.segmentStart.y, wc.segmentEnd.y), (std::min)(wc.segmentStart.z, wc.segmentEnd.z) } - r;
                    b.max = Vector3{ (std::max)(wc.segmentStart.x, wc.segmentEnd.x), (std::max)(wc.segmentStart.y, wc.segmentEnd.y), (std::max)(wc.segmentStart.z, wc.segmentEnd.z) } + r;
                }
                if (!any) { out = b; any = true; continue; }
                out.min = Vector3{ (std::min)(out.min.x, b.min.x), (std::min)(out.min.y, b.min.y), (std::min)(out.min.z, b.min.z) };
                out.max = Vector3{ (std::max)(out.max.x, b.max.x), (std::max)(out.max.y, b.max.y), (std::max)(out.max.z, b.max.z) };
            }
            return any;
        };
        std::set<uint64_t> alive;
        std::unordered_map<uint32_t, WaterTrack> tracked;   // このフレームに水の近くにある物 (しぶき・波の判定用)
        // 太陽 (平行光源)
        Vector3 toSun{ 0.0f, 1.0f, 0.0f };
        Vector4 sunColor{ 1.0f, 1.0f, 1.0f, 1.0f };
        float sunIntensity = 0.0f;
        if (syncedData_) {
            const Vector3 d = syncedData_->lighting.direction;
            if (Vector3::Length(d) > 0.001f) toSun = Vector3::Normalize(d) * -1.0f;
            sunColor = syncedData_->lighting.color;
            sunIntensity = syncedData_->lighting.enabled ? syncedData_->lighting.intensity : 0.0f;
        }

        for (const auto& o : data.objects) {
            int index = 0;
            for (const ComponentData& cd : o.components) {
                if (cd.type != "WaterVolume") continue;
                const int nth = index++;
                if (!data.IsActiveInHierarchy(o)) continue;
                const WaterVolumeComponent* live = nullptr;
                if (playing_) {
                    auto group = groups_.find(o.id);
                    if (group != groups_.end()) {
                        int k = 0;
                        for (Component* component : group->second) {
                            if (auto* typed = dynamic_cast<WaterVolumeComponent*>(component)) {
                                if (k++ == nth) { live = typed; break; }
                            }
                        }
                    }
                }
                const WaterSettings s = live ? live->Settings() : ReadWaterSettings(cd.params);
                if (!s.enabled) continue;

                // ---- 箱 : オブジェクトの位置が真ん中、拡大を掛けた大きさ (回転は使わない) ----
                const Matrix4x4 world = ComputeWorldMatrix(data, o);
                const Vector3 center = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);
                const Vector3 size{
                    s.size.x * Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 1.0f, 0.0f, 0.0f }, world)),
                    s.size.y * Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, world)),
                    s.size.z * Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 0.0f, 1.0f }, world)) };
                const float surfaceY = center.y + size.y * 0.5f;

                WaterEntry entry;
                entry.key = (static_cast<uint64_t>(o.id) << 8) | static_cast<uint64_t>(nth & 0xFF);
                WaterConstants& c = entry.constants;
                c.center[0] = center.x;
                c.center[1] = center.z;
                c.surfaceY = surfaceY;
                c.time = weatherTime_;
                c.halfSize[0] = size.x * 0.5f;
                c.halfSize[1] = size.z * 0.5f;
                c.gridResolution = static_cast<float>(s.gridResolution);
                c.edgeFade = s.edgeFade;
                FillWaterWaves(c, s);
                c.shallowColor = s.shallowColor;
                c.deepColor = s.deepColor;
                c.skyColor = s.skyColor;
                c.foamColor = s.foamColor;
                c.clarity = s.clarity;
                c.roughness = s.roughness;
                c.reflection = s.reflection;
                c.detailStrength = s.detailStrength;
                c.shoreFoam = s.shoreFoam;
                c.crestFoam = s.crestFoam;
                c.sunIntensity = sunIntensity;
                c.toSun[0] = toSun.x; c.toSun[1] = toSun.y; c.toSun[2] = toSun.z;
                c.sunColor[0] = sunColor.x; c.sunColor[1] = sunColor.y; c.sunColor[2] = sunColor.z;

                // ---- しぶきの見た目 ----
                entry.splashLook.color = s.splashColor;
                entry.splashLook.toSun[0] = toSun.x; entry.splashLook.toSun[1] = toSun.y; entry.splashLook.toSun[2] = toSun.z;
                entry.splashLook.sunIntensity = sunIntensity;
                entry.splashLook.sunColor[0] = sunColor.x; entry.splashLook.sunColor[1] = sunColor.y; entry.splashLook.sunColor[2] = sunColor.z;
                WaterSplash::Style splashStyle;
                splashStyle.waterKey = entry.key;
                splashStyle.surfaceY = surfaceY;
                splashStyle.strength = s.splashes ? s.splashStrength : 0.0f;
                splashStyle.size = s.splashSize;

                // ---- 歩いた跡の波 ----
                WaterRippleField* field = nullptr;
                if (s.interactive) {
                    alive.insert(entry.key);
                    std::unique_ptr<WaterRippleField>& slot = waterRipples_[entry.key];
                    if (!slot) slot = std::make_unique<WaterRippleField>();
                    slot->Configure(s.rippleResolution, s.rippleArea);
                    field = slot.get();
                }

                // ---- 水の中・近くの物 (コライダーのある物) ----
                //   水面を横切っている物 : 動いた分だけ水を押す (引き波)。前から小さなしぶき (walkSplash)
                //   水面を上から下へ通り抜けた物 : 大きさと速さで、しぶき + 大きな輪の波
                std::vector<WaterRippleField::Disturbance> disturbances;
                if (s.interactive || s.splashes) {
                    for (const auto& other : data.objects) {
                        if (other.id == o.id || other.colliders.empty() || !data.IsActiveInHierarchy(other)) continue;
                        if (!s.interactTag.empty() && other.tag != s.interactTag) continue;
                        CollisionShapes::AABB bounds;
                        if (!WorldColliderBounds(other, ComputeWorldMatrix(data, other), bounds)) continue;
                        const Vector3 middle = (bounds.min + bounds.max) * 0.5f;
                        // 箱の中 (XZ) で、水面の近く (上 20 m まで・水の中) の物だけ見る
                        if (std::fabs(middle.x - center.x) > size.x * 0.5f || std::fabs(middle.z - center.z) > size.z * 0.5f) continue;
                        if (bounds.min.y > surfaceY + 20.0f || bounds.max.y < surfaceY - size.y) continue;
                        tracked[other.id] = WaterTrack{ middle, bounds.min.y };
                        auto previous = waterTracked_.find(other.id);
                        if (previous == waterTracked_.end() || weatherDt_ <= 0.0f) continue;     // 初めて見た : 次のフレームから
                        const Vector3 velocity = (middle - previous->second.middle) / weatherDt_;
                        const float radius = std::clamp((std::max)(bounds.max.x - bounds.min.x, bounds.max.z - bounds.min.z) * 0.5f, 0.05f, 4.0f);
                        const Vector3 onSurface{ middle.x, surfaceY, middle.z };

                        // 飛び込んだ瞬間 : 前のフレームは水面より上、今は水面に届いている
                        if (previous->second.minY > surfaceY && bounds.min.y <= surfaceY) {
                            if (s.splashes) splash_.EmitImpact(splashStyle, onSurface, radius, velocity);
                            if (field) {
                                const float impact = std::sqrt((std::max)(-velocity.y, 0.0f) * (std::max)(-velocity.y, 0.0f) + 0.3f * (velocity.x * velocity.x + velocity.z * velocity.z));
                                field->AddImpulse(middle.x, middle.z, radius * 1.2f, (std::min)(0.35f, s.rippleStrength * 0.02f * impact * (0.5f + radius)));
                            }
                        }

                        // 水面を横切っている物
                        if (bounds.min.y > surfaceY + 0.05f || bounds.max.y < surfaceY - 0.05f) continue;
                        const float speed = Vector3::Length(velocity);
                        if (speed < 0.05f) continue;
                        if (field) {
                            WaterRippleField::Disturbance d;
                            d.x = middle.x;
                            d.z = middle.z;
                            d.radius = std::clamp(radius, 0.1f, 2.0f);
                            d.amount = s.rippleStrength * 0.0035f * (std::min)(speed, 8.0f);
                            disturbances.push_back(d);
                        }
                        // 歩いたしぶき : 進む向きの前のふちから
                        const float horizontal = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
                        if (s.splashes && s.walkSplash > 0.0f && horizontal > 0.4f) {
                            const Vector3 front = onSurface + Vector3{ velocity.x / horizontal, 0.0f, velocity.z / horizontal } * radius;
                            splash_.EmitWake(splashStyle, front, radius, velocity, s.walkSplash, weatherDt_);
                        }
                    }
                }

                if (field) {
                    // 計算する所 : rippleCenter の物のまわり (無ければカメラのまわり)
                    Vector3 focus = lastEye_;
                    if (s.rippleCenter != 0) {
                        if (const SceneObjectData* target = data.Find(s.rippleCenter)) {
                            focus = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, ComputeWorldMatrix(data, *target));
                        }
                    }
                    field->Update(weatherDt_, focus.x, focus.z, s.rippleSpeed, s.rippleDecay, disturbances);
                }
                waters_.push_back(entry);
            }
        }
        // 無くなった WaterVolume の波は消す
        for (auto it = waterRipples_.begin(); it != waterRipples_.end();) {
            if (!alive.count(it->first)) it = waterRipples_.erase(it);
            else ++it;
        }
        waterTracked_.swap(tracked);

        // ---- しぶきの粒を動かす。水面に落ちた粒は、そこに小さな波紋を立てる (1 フレームに 32 個まで) ----
        int landed = 0;
        splash_.Update(weatherDt_, [&](uint64_t key, float x, float z, float dropletSize) {
            if (landed >= 32) return;
            auto it = waterRipples_.find(key);
            if (it == waterRipples_.end() || !it->second) return;
            it->second->AddImpulse(x, z, (std::max)(dropletSize * 3.0f, 0.06f), 0.004f * (std::min)(dropletSize / 0.035f, 3.0f));
            ++landed;
        });
        if (waters_.empty()) splash_.Clear();
        // 押した結果を GPU に送る
        for (auto& [key, ripple] : waterRipples_) if (ripple) ripple->Upload();
    }

    void SceneObjectManager::DrawWaterGizmos() {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        for (const auto& o : syncedData_->objects) {
            for (const ComponentData& cd : o.components) {
                if (cd.type != "WaterVolume") continue;
                const WaterSettings s = ReadWaterSettings(cd.params);
                const Matrix4x4 world = ComputeWorldMatrix(*syncedData_, o);
                const Vector3 center = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);
                const Vector3 half{
                    s.size.x * 0.5f * Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 1.0f, 0.0f, 0.0f }, world)),
                    s.size.y * 0.5f * Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, world)),
                    s.size.z * 0.5f * Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 0.0f, 1.0f }, world)) };
                const bool selected = o.id == editorFocus_;
                const Vector4 color = selected ? Vector4{ 0.3f, 0.75f, 1.0f, 1.0f } : Vector4{ 0.25f, 0.6f, 1.0f, 0.45f };
                lines->AddBox(center - half, center + half, color, selected ? 2.5f : 1.5f);
            }
        }
    }

    bool SceneObjectManager::RaycastModels(const Vector3& origin, const Vector3& direction, float maxDistance,
        uint32_t onlyTreeId, uint32_t ignoreTreeId, Vector3& outPoint, Vector3& outNormal) {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        const float length = Vector3::Length(direction);
        if (!data || length < 1e-6f || maxDistance <= 0.0f) return false;
        const Vector3 d = direction / length;
        float best = maxDistance;
        bool hit = false;
        for (auto& [id, inst] : instances_) {
            if (!inst || !inst->model || !inst->wt || inst->inUI) continue;
            if (onlyTreeId != 0 && id != onlyTreeId && !data->IsDescendant(id, onlyTreeId)) continue;
            if (ignoreTreeId != 0 && (id == ignoreTreeId || data->IsDescendant(id, ignoreTreeId))) continue;
            // 描くときと同じく、モデルの Root の行列を先に掛ける
            const Matrix4x4 world = Matrix4x4::Multiply(inst->model->GetRootMatrix(), inst->wt->matWorld_);
            const Matrix4x4 toLocal = Matrix4x4::Inverse(world);
            const Vector3 localOrigin = Matrix4x4::Transform(origin, toLocal);
            const Vector3 localDirection = Matrix4x4::Transform(origin + d, toLocal) - localOrigin;
            Vector3 p, n;
            if (!inst->model->RaycastLocal(localOrigin, localDirection, p, n)) continue;
            const Vector3 worldPoint = Matrix4x4::Transform(p, world);
            const float t = Vector3::Length(worldPoint - origin);
            if (t > best || Vector3::Dot(worldPoint - origin, d) < 0.0f) continue;
            best = t;
            outPoint = worldPoint;
            Vector3 worldNormal = Matrix4x4::TransformNormal(n, Matrix4x4::Transpose(toLocal));
            outNormal = Vector3::Length(worldNormal) > 1e-6f ? Vector3::Normalize(worldNormal) : Vector3{ 0.0f, 1.0f, 0.0f };
            hit = true;
        }
        return hit;
    }

    void SceneObjectManager::RenderPostEffects(const Camera& camera) {
        std::vector<ScreenEffects::Request> requests;
        requests.reserve(postEffects_.size());
        for (const PostEffectEntry& e : postEffects_) {
            ScreenEffects::Request r;
            r.asset = e.asset;
            r.intensity = e.settings.intensity;
            r.params[0] = e.settings.paramA;
            r.params[1] = e.settings.paramB;
            r.params[2] = e.settings.paramC;
            r.params[3] = e.settings.paramD;
            if (e.settings.IsObjectScope()) {
                const uint32_t id = e.objectId;
                const bool children = e.settings.includeChildren;
                r.drawMask = [this, id, children](D3D12_GPU_VIRTUAL_ADDRESS viewProjection, ID3D12PipelineState* pipeline) {
                    DrawPostEffectMask(id, children, viewProjection, pipeline);
                };
            }
            requests.push_back(std::move(r));
        }
        ScreenEffects::Get().Render(requests, camera);
    }

    void SceneObjectManager::DrawPostEffectMask(uint32_t id, bool includeChildren, D3D12_GPU_VIRTUAL_ADDRESS viewProjection, ID3D12PipelineState* pipeline) {
        auto drawOne = [&](uint32_t objectId) {
            auto it = instances_.find(objectId);
            if (it == instances_.end() || !it->second) return;
            Instance& inst = *it->second;
            // 見えている物 (編集中は無効の物も見えている) だけ。UI の中の 3D はシーンとは別の空間なので入れない
            if (!inst.model || !(inst.active || !playing_) || inst.inUI) return;
            inst.model->DrawSilhouette(*inst.wt, viewProjection, pipeline, PrepareSkin(objectId, inst));
        };
        drawOne(id);
        if (!includeChildren || !syncedData_) return;
        // 子孫 (親をたどって id に着く物)
        std::vector<uint32_t> parents{ id };
        std::set<uint32_t> visited{ id };
        while (!parents.empty()) {
            const uint32_t parent = parents.back();
            parents.pop_back();
            for (const auto& o : syncedData_->objects) {
                if (o.parentId != parent || !visited.insert(o.id).second) continue;
                drawOne(o.id);
                parents.push_back(o.id);
            }
        }
    }

    // ============================================================
    // PBR のマテリアル
    // ============================================================
    bool SceneObjectManager::IsInstanceTransparent(const Instance& inst) {
        if (!inst.model) return false;
        return inst.model->IsTransparent() || (inst.pbr && inst.pbr->params.translucent);
    }

    SceneObjectManager::Instance::PBRState::~PBRState() {
        DirectXCommon::RecycleBuffer(resource);
        for (auto& r : meshResources) DirectXCommon::RecycleBuffer(r);
    }

    void SceneObjectManager::SyncMaterials(const SceneData& data) {
        bool usesPBR = false;
        bool usesGraph = false;
        for (const auto& o : data.objects) {
            auto it = instances_.find(o.id);
            if (it == instances_.end() || !it->second) continue;
            Instance& inst = *it->second;
            const ComponentData* materialData = nullptr;
            for (const ComponentData& cd : o.components) {
                if (cd.type == "Material") { materialData = &cd; break; }
            }
            if (!materialData || !inst.model) {
                // 外した / モデルが無い : 今まで通りの描き方に戻す
                // (定数バッファを使った描画は前のフレームのもので、GPU はもう使い終わっている)
                inst.pbr.reset();
                continue;
            }
            usesPBR = true;
            // Play 中は実行中のコンポーネントの値 (コードから変えられる)、編集中はシーンデータの値
            const MaterialComponent* live = playing_ ? GetComponent<MaterialComponent>(o.id) : nullptr;
            const MaterialSettings s = live ? live->Settings() : ReadMaterialSettings(materialData->params);

            if (!inst.pbr) {
                inst.pbr = std::make_unique<Instance::PBRState>();
                inst.pbr->resource = DirectXCommon::GetInstance()->CreateBufferResource((sizeof(PBR::MaterialConstants) + 255) & ~size_t(255));
                inst.pbr->resource->SetName(L"PBRMaterialConstBuffer");
                inst.pbr->resource->Map(0, nullptr, reinterpret_cast<void**>(&inst.pbr->mapped));
                inst.pbr->params.material = inst.pbr->resource->GetGPUVirtualAddress();
            }
            Instance::PBRState& pbr = *inst.pbr;

            // ---- テクスチャ (パスが変わったときだけ読み込む。色以外のデータはリニアで読む) ----
            auto loadMap = [](std::string& loaded, const std::string& path, bool linear, D3D12_GPU_DESCRIPTOR_HANDLE& handle) {
                if (loaded == path) return;
                loaded = path;
                handle = {};
                if (path.empty()) return;
                std::error_code ec;
                if (!std::filesystem::is_regular_file(path, ec)) {      // 無いファイルを渡すと TextureManager が assert で止まる
                    std::printf("[Material] texture not found: %s\n", path.c_str());
                    return;
                }
                const uint32_t texture = linear ? TextureManager::LoadLinear(path) : TextureManager::Load(path);
                handle = TextureManager::GetInstance()->GetGPUSRVHandle(texture);
            };
            loadMap(pbr.loadedMaps[0], s.baseMap, false, pbr.params.baseMap);
            loadMap(pbr.loadedMaps[1], s.normalMap, true, pbr.params.normalMap);
            loadMap(pbr.loadedMaps[2], s.metallicRoughnessMap, true, pbr.params.metallicRoughnessMap);
            loadMap(pbr.loadedMaps[3], s.occlusionMap, true, pbr.params.occlusionMap);
            loadMap(pbr.loadedMaps[4], s.emissionMap, false, pbr.params.emissionMap);

            // ---- 定数 ----
            PBR::MaterialConstants c;
            // モデル自身の色 (OBJ の Kd・プリミティブの色) と UV の変換 (プリミティブの UV のくり返し) も生かす
            const Material* modelMaterial = inst.model->GetMaterial();
            const Vector4 modelColor = modelMaterial ? modelMaterial->color : Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
            c.baseColor = {
                PBR::SrgbToLinear(s.baseColor.x) * modelColor.x,
                PBR::SrgbToLinear(s.baseColor.y) * modelColor.y,
                PBR::SrgbToLinear(s.baseColor.z) * modelColor.z,
                s.baseColor.w * modelColor.w };
            const Matrix4x4 tiling = Matrix4x4::MakeAffinMatrix({ s.tilingX, s.tilingY, 1.0f }, { 0.0f, 0.0f, 0.0f }, { s.offsetX, s.offsetY, 0.0f });
            c.uvTransform = modelMaterial ? Matrix4x4::Multiply(modelMaterial->uvTransform, tiling) : tiling;
            c.emissive = {
                PBR::SrgbToLinear(s.emissionColor.x) * s.emissionIntensity,
                PBR::SrgbToLinear(s.emissionColor.y) * s.emissionIntensity,
                PBR::SrgbToLinear(s.emissionColor.z) * s.emissionIntensity };
            c.metallic = s.metallic;
            c.roughness = s.roughness;
            c.normalStrength = s.normalStrength;
            c.occlusionStrength = s.occlusionStrength;
            c.specular = s.specular;
            c.environmentReflections = s.environmentReflections;
            c.receiveShadows = (o.receiveShadows && !inst.inUI) ? 1.0f : 0.0f;   // UI の中の 3D は影を受けない
            c.mapFlags = 0;
            if (pbr.params.normalMap.ptr) c.mapFlags |= PBR::kMapNormal | (s.normalMapFormat == "DirectX" ? PBR::kMapNormalDirectX : 0);
            if (pbr.params.metallicRoughnessMap.ptr) c.mapFlags |= PBR::kMapMetallicRoughness;
            if (pbr.params.occlusionMap.ptr) c.mapFlags |= PBR::kMapOcclusion;
            if (pbr.params.emissionMap.ptr) c.mapFlags |= PBR::kMapEmission;
            pbr.params.translucent = s.baseColor.w < 0.999f;
            if (s.emissionFromModel) c.mapFlags |= PBR::kEmissionFromBase;

            // useModelMaterial : モデル (MTL) の材質を、メッシュごとの定数に入れる (Blender の書き出しの値はリニア)
            //   色 = baseColor × Kd (リニアのまま) / 発光 += Ke / 粗さ = min(Ns から求めた値, roughness) / 金属 = max(Ka (illum 3 のとき), metallic)
            auto applyModelMaterial = [&s](PBR::MaterialConstants& k, const MaterialData& m) {
                k.baseColor = { PBR::SrgbToLinear(s.baseColor.x) * m.color.x, PBR::SrgbToLinear(s.baseColor.y) * m.color.y,
                                PBR::SrgbToLinear(s.baseColor.z) * m.color.z, s.baseColor.w * m.color.w };
                k.emissive = { k.emissive.x + m.emissive.x, k.emissive.y + m.emissive.y, k.emissive.z + m.emissive.z };
                if (m.specularExponent >= 0.0f) {
                    const float r = 1.0f - std::sqrt((std::min)(m.specularExponent, 1000.0f) / 1000.0f);
                    k.roughness = (std::min)(r, s.roughness);
                }
                if (m.illum == 3 && m.ambient >= 0.0f) k.metallic = (std::max)((std::min)(m.ambient, 1.0f), s.metallic);
            };
            if (s.useModelMaterial && inst.model->GetModelData().meshes.size() == 1) {
                MaterialData single = inst.model->GetModelData().meshes[0].material;
                if (modelMaterial) single.color = modelMaterial->color;     // コードの SetColor も生かす
                applyModelMaterial(c, single);
            }
            *pbr.mapped = c;

            // ---- マテリアルグラフ (graph を選んでいれば、グラフのシェーダー・値・画像で描く) ----
            MaterialGraphAsset* graph = s.graph.empty() ? nullptr : MaterialGraphLibrary::Get().Acquire(s.graph);
            if (graph) {
                usesGraph = true;
                graph->FillDrawParams(pbr.params);
            } else {
                pbr.params.custom = nullptr;
                pbr.params.customConstants = 0;
            }

            // 読み込んだモデルは、メッシュごとに材質とテクスチャを持つ (OBJ の usemtl / FBX のマテリアル)。
            // 材質が 2 つ以上あるモデルだけ、メッシュごとの定数バッファを作って、シーンの Material の設定と掛け合わせる。
            // 1 つだけのモデル (プリミティブなど) は、上の c (モデル自身の色・UV のくり返しを含む) をそのまま使う
            static const std::vector<MeshData> kNoMeshes;
            const auto& meshes = inst.model->GetModelData().meshes.size() > 1 ? inst.model->GetModelData().meshes : kNoMeshes;
            if (pbr.meshResources.size() != meshes.size()) {
                for (auto& resource : pbr.meshResources) if (resource) resource->Unmap(0, nullptr);
                pbr.meshResources.clear();
                pbr.meshMapped.clear();
                pbr.meshResources.resize(meshes.size());
                pbr.meshMapped.resize(meshes.size(), nullptr);
                pbr.params.meshMaterials.resize(meshes.size());
                pbr.params.meshBaseMaps.resize(meshes.size());
                for (size_t i = 0; i < meshes.size(); ++i) {
                    auto& resource = pbr.meshResources[i];
                    resource = DirectXCommon::GetInstance()->CreateBufferResource((sizeof(PBR::MaterialConstants) + 255) & ~size_t(255));
                    resource->SetName(L"PBRMeshMaterialConstBuffer");
                    resource->Map(0, nullptr, reinterpret_cast<void**>(&pbr.meshMapped[i]));
                    pbr.params.meshMaterials[i] = resource->GetGPUVirtualAddress();
                    pbr.params.meshBaseMaps[i] = inst.model->GetMeshTexture(i);
                }
            }
            const PBR::MaterialConstants meshBase = [&] {
                // メッシュごとの色・UV は下で掛けるので、モデル全体の色・UV を掛ける前の値から始める
                PBR::MaterialConstants base = c;
                base.baseColor = { PBR::SrgbToLinear(s.baseColor.x), PBR::SrgbToLinear(s.baseColor.y), PBR::SrgbToLinear(s.baseColor.z), s.baseColor.w };
                return base;
            }();
            for (size_t i = 0; i < meshes.size(); ++i) {
                PBR::MaterialConstants meshConstants = meshBase;
                const MaterialData& imported = meshes[i].material;
                if (s.useModelMaterial) {
                    applyModelMaterial(meshConstants, imported);
                } else {
                    meshConstants.baseColor.x *= PBR::SrgbToLinear(imported.color.x);
                    meshConstants.baseColor.y *= PBR::SrgbToLinear(imported.color.y);
                    meshConstants.baseColor.z *= PBR::SrgbToLinear(imported.color.z);
                    meshConstants.baseColor.w *= imported.color.w;
                }
                const Matrix4x4 meshUV = Matrix4x4::MakeAffinMatrix(
                    { imported.uvScale.x, imported.uvScale.y, 1.0f }, { 0.0f, 0.0f, 0.0f },
                    { imported.uvOffset.x, imported.uvOffset.y, 0.0f });
                meshConstants.uvTransform = Matrix4x4::Multiply(meshUV, tiling);
                *pbr.meshMapped[i] = meshConstants;
                if (!pbr.params.baseMap.ptr) pbr.params.meshBaseMaps[i] = inst.model->GetMeshTexture(i);
            }
        }

        // マテリアルグラフ : シェーダーのコンパイル・値・画像 (1 フレームに 1 回だけ動く)
        if (usesGraph) MaterialGraphLibrary::Get().Update();

        // 環境 (映り込み・環境光・スカイボックス) は、使う物があるときだけ作る (2D のゲームなどでは何もしない)
        // 水 (WaterVolume) も空の映り込みに環境を使う
        bool usesWater = false;
        for (const auto& o : data.objects) {
            for (const ComponentData& cd : o.components) if (cd.type == "WaterVolume") { usesWater = true; break; }
            if (usesWater) break;
        }
        if (usesPBR || usesWater || data.environment.background == "Skybox") {
            Environment::Get().Update(data.environment, data.lighting);
        }
        // 影 : 有効なとき、または PBR の物がある (シェーダがシャドウマップを読む) とき
        if (usesPBR || data.shadows.enabled) {
            bool spotShadows = false, pointShadows = false;
            if (data.shadows.enabled) GetLocalShadowRequests(data, spotShadows, pointShadows);
            ShadowMap::Get().Update(data.shadows, spotShadows, pointShadows);
        }
    }

    bool SceneObjectManager::GetUIRect(uint32_t id, UIRect& out) const {
        const UIElement* found = nullptr;
        auto rank = [](const UIElement& e) { return e.isBackdrop ? 0 : (e.isText ? 1 : 2); };   // 画像 > 文字 > 暗幕
        for (const UIElement& e : uiElements_) {
            if (e.id != id) continue;
            if (!found || rank(e) > rank(*found)) found = &e;
        }
        if (!found) return false;
        out.center = found->center;
        out.halfSize = Vector2{ found->size.x * 0.5f, found->size.y * 0.5f };
        out.rotation = found->rotation;
        out.scale = found->scale;
        out.isText = found->isText;
        return true;
    }

    void SceneObjectManager::RestartTextAppear(uint32_t objectId) {
        auto it = uiTexts_.find(UIKey{ objectId, 1 });
        if (it != uiTexts_.end()) it->second.startTime = UITime();
    }

    uint32_t SceneObjectManager::PickUI(const Vector2& point) const {
        for (auto it = uiElements_.rbegin(); it != uiElements_.rend(); ++it) {
            if (UIContains(*it, point)) return it->id;
        }
        return 0;
    }

    void SceneObjectManager::DrawUI() {
        if (uiElements_.empty()) return;
        float screenWidth = 0.0f, screenHeight = 0.0f;
        UIPlatform::GetScreenSize(screenWidth, screenHeight);
        const float sx = screenWidth / UIPlatform::kReferenceWidth;
        const float sy = screenHeight / UIPlatform::kReferenceHeight;

        // 1 文字ずつ: 文字アトラスから、その文字の cell だけを切り取って描く。
        //   kind = 1 (文字) / 3 (縁取り) / 4 (影)。texture が kInvalidTexture なら文字自身のテクスチャ
        auto drawGlyphs = [&](const UIElement& e, int kind, uint32_t texture, const Vector2& offset, const Vector4* tint) {
            auto glyphs = uiGlyphSprites_.find(UIKey{ e.id, kind });
            if (glyphs == uiGlyphSprites_.end()) return;
            for (size_t k = 0; k < e.glyphCount && k < glyphs->second.size(); ++k) {
                const UIGlyphDraw& g = uiGlyphDraws_[e.glyphStart + k];
                if (!glyphs->second[k] || g.cellSize.x <= 0.0f || g.cellSize.y <= 0.0f) continue;
                Sprite& sprite = *glyphs->second[k];
                sprite.SetTextureHandle(texture != UIPlatform::kInvalidTexture ? texture : g.texture);
                const Vector2& textureSize = sprite.GetTextureActualSize();
                const float drawWidth = g.size.x * sx, drawHeight = g.size.y * sy;
                // テクスチャ全体を「cell が drawWidth x drawHeight になる倍率」で置いたことにして、cell だけ切り取る。
                // アンカーを cell の中心にして、その文字の真ん中を軸に回転・拡大する
                sprite.SetSize(Vector2{ textureSize.x * drawWidth / g.cellSize.x, textureSize.y * drawHeight / g.cellSize.y });
                sprite.SetTextureRect(g.cellPos, g.cellSize);
                sprite.SetAnchorPoint(Vector2{ g.cellSize.x / (2.0f * textureSize.x), g.cellSize.y / (2.0f * textureSize.y) });
                sprite.SetPosition(Vector2{ (g.center.x + offset.x) * sx, (g.center.y + offset.y) * sy });
                sprite.SetScale(Vector2{ 1.0f, 1.0f });
                sprite.SetRotation(g.rotation);
                sprite.SetColor(tint ? Vector4{ tint->x, tint->y, tint->z, tint->w * g.fade } : g.color);
                sprite.Draw();
            }
        };
        // 丸ごと 1 枚の文字の、縁取り / 影
        auto drawTextLayer = [&](const UIElement& e, int kind, uint32_t texture, const Vector2& offset, const Vector4& color) {
            auto it = uiVisuals_.find(UIKey{ e.id, kind });
            if (it == uiVisuals_.end() || !it->second) return;
            Sprite& sprite = *it->second;
            sprite.SetTextureHandle(texture);
            sprite.SetAnchorPoint(Vector2{ 0.5f, 0.5f });
            sprite.SetPosition(Vector2{ (e.center.x + offset.x) * sx, (e.center.y + offset.y) * sy });
            sprite.SetSize(Vector2{ e.size.x * sx, e.size.y * sy });
            sprite.SetScale(Vector2{ 1.0f, 1.0f });
            sprite.SetRotation(e.rotation);
            sprite.SetColor(color);
            sprite.Draw();
        };

        UIPlatform::BeginDraw();
        bool drawing3D = false;     // UI の中の 3D を続けて描いている途中か
        for (const UIElement& e : uiElements_) {
            if (e.model3D) {
                // UI の中の 3D : ここまでに描いた物 (シーン・後ろの UI) より手前に出すため、奥行きを消してから描く。
                //   続けて並んでいる 3D (同じモデルの親子など) は、同じ奥行きの中で前後を比べる
                if (!drawing3D) {
                    UIPlatform::EndDraw();
                    auto* dx = DirectXCommon::GetInstance();
                    dx->GetCommandList()->ClearDepthStencilView(dx->GetDSVHandle(), D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
                    drawing3D = true;
                }
                auto it = instances_.find(e.id);
                if (uiLight_ && it != instances_.end() && it->second && it->second->model && it->second->uiWt) {
                    DrawInstance(e.id, *it->second, UICamera(), *uiLight_, it->second->uiWt.get());
                }
                continue;
            }
            if (drawing3D) {
                // スプライトの描き方に戻す (この後の UI は 3D より手前)
                UIPlatform::BeginDraw();
                drawing3D = false;
            }
            if (e.neonIndex >= 0) {
                // 光る線 : 専用のシェーダーで描いてから、スプライトの描き方に戻す
                if (e.neonIndex < static_cast<int>(uiNeonDraws_.size())) UINeonLine::Draw(uiNeonDraws_[e.neonIndex], sx, sy);
                UIPlatform::BeginDraw();
                continue;
            }
            if (e.isText) {
                // 影 → 縁取り → 文字 の順に重ねる。影は「縁取りがあれば縁取りの形」
                const bool hasOutline = e.outlineTexture != UIPlatform::kInvalidTexture;
                const uint32_t shadowTexture = hasOutline ? e.outlineTexture : e.texture;
                if (e.glyphCount > 0) {
                    if (e.shadow) drawGlyphs(e, 4, shadowTexture, e.shadowOffset, &e.shadowColor);
                    if (hasOutline) drawGlyphs(e, 3, e.outlineTexture, Vector2{ 0.0f, 0.0f }, &e.outlineColor);
                    drawGlyphs(e, 1, UIPlatform::kInvalidTexture, Vector2{ 0.0f, 0.0f }, nullptr);
                    continue;
                }
                if (e.shadow) drawTextLayer(e, 4, shadowTexture, e.shadowOffset, e.shadowColor);
                if (hasOutline) drawTextLayer(e, 3, e.outlineTexture, Vector2{ 0.0f, 0.0f }, e.outlineColor);
            }
            auto it = uiVisuals_.find(UIKey{ e.id, e.VisualKind() });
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
            if (!e.isText && e.fill < 1.0f) {
                // ゲージ: 画像の一部だけを描く。切り取っても 1 ピクセルの大きさは変えず、
                // 固定する側の端がずれないようにアンカーを動かす(回転の中心は部品の中心のまま)
                if (e.fill <= 0.0f) continue;
                const Vector2& textureSize = sprite.GetTextureActualSize();
                const float f = e.fill;
                switch (e.fillDirection) {
                case 1:     // Right: 左端が右へ縮む(右端が固定)
                    sprite.SetTextureRect(Vector2{ textureSize.x * (1.0f - f), 0.0f }, Vector2{ textureSize.x * f, textureSize.y });
                    sprite.SetAnchorPoint(Vector2{ f - 0.5f, 0.5f });
                    break;
                case 2:     // Up: 下端が上へ縮む(上端が固定)
                    sprite.SetTextureRect(Vector2{ 0.0f, 0.0f }, Vector2{ textureSize.x, textureSize.y * f });
                    break;
                case 3:     // Down: 上端が下へ縮む(下端が固定)
                    sprite.SetTextureRect(Vector2{ 0.0f, textureSize.y * (1.0f - f) }, Vector2{ textureSize.x, textureSize.y * f });
                    sprite.SetAnchorPoint(Vector2{ 0.5f, f - 0.5f });
                    break;
                default:    // Left: 右端が左へ縮む(左端が固定)
                    sprite.SetTextureRect(Vector2{ 0.0f, 0.0f }, Vector2{ textureSize.x * f, textureSize.y });
                    break;
                }
            }
            sprite.Draw();
        }
        UIPlatform::EndDraw();
    }

    void SceneObjectManager::StartPlay(SceneData& data) {
        StopPlay();
        playData_ = &data;
        particles_.Clear();     // Play は最初から
        uiNeonStates_.clear();  // 心電図も最初から
        // 文字の出方 (Typewriter など) は、Play を始めた所から再生する
        for (auto& [key, text] : uiTexts_) text.startTime = UITime();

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

    void SceneObjectManager::StopPlay() {
        if (playData_) particles_.Clear();
        // サウンドコンポーネント・スクリプトで鳴らした音 (シーンを切り替えても続ける音以外) を止める
        if (playing_) Audio::GetInstance()->StopSceneSounds();
        GamePause::Flag() = false;
        runtime_.clear();
        pendingRuntime_.clear();
        pendingDestroy_.clear();
        groups_.clear();
        uiFocusStack_.clear();
        uiHighlighted_.clear();
        uiSelected_ = 0;
        uiDragSlider_ = 0;
        uiKeyMode_ = false;
        uiInputStarted_ = false;
        uiHadPointer_ = false;
        prevTriggerPairs_.clear();
        prevCollisionPairs_.clear();
        activeCamera_ = nullptr;
        playData_ = nullptr;
        playing_ = false;
    }

    GameObject SceneObjectManager::Instantiate(uint32_t sourceId, const Vector3& worldPosition) {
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

    void SceneObjectManager::Destroy(uint32_t objectId) {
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

    const std::vector<Component*>* SceneObjectManager::GetComponents(uint32_t objectId) {
        auto it = groups_.find(objectId);
        return it != groups_.end() ? &it->second : nullptr;
    }

    void SceneObjectManager::FocusUI(uint32_t rootId, uint32_t returnButtonId) {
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

    void SceneObjectManager::ReloadComponentParams(uint32_t ownerId, size_t componentIndex, const nlohmann::json& params) {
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

    void SceneObjectManager::UpdateComponents(float dt) {
        // 天気 : 雨粒・波紋の時間 (編集中も進める。1 時間で戻して、小数の精度が落ちないようにする)
        weatherDt_ = (std::max)(dt, 0.0f);
        weatherTime_ = std::fmod(weatherTime_ + weatherDt_, 3600.0f);
        // Mesh の形のエミッターが、モデルの面を読めるようにする (読み込み済みのモデルを使う)
        if (!particles_.HasModelSource()) {
            particles_.SetModelSource([this](const std::string& path, Matrix4x4& root) -> const ::ModelData* {
                Model* model = GetOrLoadModel(path);
                if (!model) return nullptr;
                root = model->GetRootMatrix();
                return &model->GetModelData();
            });
        }
        // パーティクルは編集中も動かす (Play 中は実行中のコンポーネント、編集中はシーンデータの設定で)
        if (const SceneData* particleData = (playing_ && playData_) ? playData_ : syncedData_) {
            particles_.Update(dt, *particleData, playing_, this);
        }

        // 編集中のアニメーションのプレビュー (Play 中はコンポーネントが動かす)
        if (!playing_) UpdateAnimationPreviews(dt);

        // A zero game delta is used by Time hit stop. Skip the entire
        // component frame so event-driven hitboxes and trigger/collision
        // callbacks cannot run repeatedly while game time is frozen.
        if (!playing_) return;
        FlushPending();
        if (dt <= 0.0f) return;
        if (IsEditorPaused()) return;   // エディタの一時停止(⏸)中は、UI も含めて全部止める

        // ポーズ中(mode = Pause の UIScreen が開いている間)は、UI のコンポーネント(RunsWhenPaused)だけ動かす
        UpdatePauseState();
        const bool paused = IsGamePaused();

        UpdateUIInput();    // ボタンの選択 / 決定(押された結果の生成・削除は下の FlushPending で確定)
        FlushPending();

        for (auto& c : runtime_) {
            if (!CanRun(*c)) continue;
            if (paused && !c->RunsWhenPaused()) continue;
            c->Update(dt);
        }
        FlushPending();     // Update 中に生成 / 削除されたオブジェクトをここで確定させる

        if (!paused) {
            ResolveRigidbodyCollisions();
            UpdateTriggers();
            FlushPending();
        }

        for (auto& c : runtime_) {
            if (!CanRun(*c)) continue;
            if (paused && !c->RunsWhenPaused()) continue;
            c->LateUpdate(dt);
        }
        FlushPending();

        // このフレームで開いた / 閉じたポーズ画面を、すぐ反映する(この後のシーンの更新が止まる / 動き出す)
        UpdatePauseState();
    }

    void SceneObjectManager::UpdatePauseState() {
        bool paused = false;
        if (playing_) {
            for (auto& c : runtime_) {
                auto* screen = dynamic_cast<UIScreenComponent*>(c.get());
                if (screen && screen->IsPauseMode() && screen->owner.IsActiveInHierarchy()) { paused = true; break; }
            }
        }
        GamePause::Flag() = paused;
    }

    void SceneObjectManager::RaiseEvent(const std::string& name, GameObject sender) {
        for (auto& c : runtime_) {
            if (!CanRun(*c)) continue;
            c->OnEvent(name, sender);
        }
        if (eventHandler_) eventHandler_(name, sender);
    }

    void SceneObjectManager::SetModelColor(uint32_t objectId, const Vector4& color) {
        auto it = instances_.find(objectId);
        if (it == instances_.end() || !it->second || !it->second->model) return;
        it->second->model->SetColor(color);
    }

    void SceneObjectManager::SetActiveCamera(int cameraIndex) {
        for (auto& c : runtime_) {
            auto* cam = dynamic_cast<CameraComponent*>(c.get());
            if (cam && cam->GetCameraIndex() == cameraIndex && cam->owner.IsValid()) {
                activeCamera_ = cam;
                return;
            }
        }
    }

    bool SceneObjectManager::ApplyActiveCamera(Camera& camera) {
        camera.occlusion = CameraOcclusionGpu{};     // 追う相手の前の物を透かす値は、Play 中の CameraRig があるときだけ
        if (!playing_ || !playData_ || !activeCamera_) return false;
        const GameObject& owner = activeCamera_->owner;
        if (!owner.IsValid() || !owner.IsActive()) return false;

        const SceneObjectData* o = playData_->Find(owner.GetId());
        if (!o) return false;

        // カメラのワールド行列(拡縮は除く)の逆行列がビュー行列
        camera.viewMatrix = Matrix4x4::Inverse(StripScale(ComputeWorldMatrix(*playData_, *o)));
        camera.projectionMatrix = Camera::ApplyScreenCenter(Matrix4x4::MakePerspectiveFovMatrix(
            activeCamera_->GetFovRadians(), camera.aspectRatio,
            activeCamera_->GetNearZ(), activeCamera_->GetFarZ()), activeCamera_->GetScreenCenter());

        // CameraRig の「透かす・粒子化」の値 (このカメラの物だけ)
        const CameraOcclusionFrame& frame = CameraOcclusionFrame::Get();
        if (frame.active && frame.cameraObject == owner.GetId()) {
            CameraOcclusionGpu& gpu = camera.occlusion;
            gpu.target = frame.target;
            if (frame.cutoutStrength > 0.0f && frame.cutoutRadius > 0.0f) {
                gpu.flags |= CameraOcclusionGpu::kCutout;
                gpu.cutoutRadius = frame.cutoutRadius;
                gpu.cutoutStrength = frame.cutoutStrength;
            }
            if (!frame.dissolve.empty()) {
                gpu.flags |= CameraOcclusionGpu::kDissolve;
                gpu.dissolveCell = frame.dissolveCell;
                gpu.screenHeight = static_cast<float>((std::max)(Renderer::GetInstance()->GetSceneTexture().GetHeight(), 1u));
                gpu.boxCount = static_cast<uint32_t>((std::min)(frame.dissolve.size(), static_cast<size_t>(CameraOcclusionGpu::kMaxBoxes)));
                for (uint32_t i = 0; i < gpu.boxCount; ++i) {
                    gpu.boxes[i] = frame.dissolve[i].worldToBox;
                    gpu.amounts[i] = frame.dissolve[i].amount;
                }
            }
        }
        camera.TransferMatrix();
        return true;
    }

    // ============================================================
    // エディタの Camera View ウィンドウ
    // ============================================================
    std::vector<SceneObjectManager::ViewCameraInfo> SceneObjectManager::ListViewCameras() const {
        std::vector<ViewCameraInfo> list;
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data) return list;
        for (const auto& o : data->objects) {
            for (const ComponentData& cd : o.components) {
                if (cd.type != "CameraComponent") continue;
                list.push_back({ o.id, o.name, cd.params.value("isStarting", false) });
                break;
            }
        }
        return list;
    }

    uint32_t SceneObjectManager::FindStartingCameraObject() const {
        const std::vector<ViewCameraInfo> list = ListViewCameras();
        for (const ViewCameraInfo& c : list) if (c.starting) return c.id;
        return list.empty() ? 0u : list.front().id;
    }

    bool SceneObjectManager::ComputeViewCamera(uint32_t objectId, Camera& camera) const {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data || objectId == 0) return false;
        const SceneObjectData* o = data->Find(objectId);
        if (!o) return false;
        const ComponentData* cd = nullptr;
        for (const ComponentData& c : o->components) if (c.type == "CameraComponent") { cd = &c; break; }
        if (!cd) return false;
        // 画角など : Play 中は動いているコンポーネントの値 (スクリプトで変えた画角も)、編集中は保存されている値
        float fov = cd->params.value("fov", 26.0f) * kDegToRad;
        float nearZ = (std::max)(cd->params.value("nearZ", 0.1f), 0.001f);
        float farZ = cd->params.value("farZ", 1000.0f);
        Vector2 center{ cd->params.value("screenCenterX", 0.5f), cd->params.value("screenCenterY", 0.5f) };
        if (playing_) {
            for (const auto& c : runtime_) {
                const auto* cam = dynamic_cast<const CameraComponent*>(c.get());
                if (!cam || !cam->owner.IsValid() || cam->owner.GetId() != objectId) continue;
                fov = cam->GetFovRadians();
                nearZ = cam->GetNearZ();
                farZ = cam->GetFarZ();
                center = cam->GetScreenCenter();
                break;
            }
        }
        camera.viewMatrix = Matrix4x4::Inverse(StripScale(ComputeWorldMatrix(*data, *o)));
        camera.projectionMatrix = Camera::ApplyScreenCenter(Matrix4x4::MakePerspectiveFovMatrix(
            fov, camera.aspectRatio, nearZ, (std::max)(farZ, nearZ + 0.01f)), center);
        camera.occlusion = CameraOcclusionGpu{};
        return true;
    }

    void SceneObjectManager::DrawView(const Camera& camera, Light& light) {
        // 背景 (スカイボックス)
        if (syncedData_ && syncedData_->environment.background == "Skybox") Environment::Get().DrawSkybox(camera);
        // Draw と同じ選び方。ただし見えているかの印 (visible) やカリングの数は変えない (ゲームの画面の物なので)
        std::vector<std::pair<float, uint32_t>> transparent;
        const Vector3 eye = camera.GetWorldPosition();
        const Frustum view = Frustum::FromViewProjection(camera.GetViewProjectionMatrix());
        for (auto& [id, inst] : instances_) {
            if (!inst || !inst->model || !(inst->active || !playing_)) continue;
            if (inst->inUI) continue;
            if (gFrustumCulling && !InFrustum(*inst, view)) continue;
            if (IsInstanceTransparent(*inst)) {
                const Matrix4x4& m = inst->wt->matWorld_;
                const float dx = m.m[3][0] - eye.x, dy = m.m[3][1] - eye.y, dz = m.m[3][2] - eye.z;
                transparent.emplace_back(dx * dx + dy * dy + dz * dz, id);
                continue;
            }
            DrawInstance(id, *inst, camera, light);
        }
        // 半透明の物 : 遠い順に
        std::sort(transparent.begin(), transparent.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& [distance, id] : transparent) {
            auto it = instances_.find(id);
            if (it != instances_.end() && it->second && it->second->model) DrawInstance(id, *it->second, camera, light);
        }
    }

    // ============================================================
    // CameraRig : 追う相手の前の物・シルエット
    // ============================================================
    bool SceneObjectManager::IsInTree(uint32_t id, uint32_t rootId) const {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data || rootId == 0) return false;
        for (int depth = 0; id != 0 && depth < 256; ++depth) {
            if (id == rootId) return true;
            const SceneObjectData* o = data->Find(id);
            if (!o) return false;
            id = o->parentId;
        }
        return false;
    }

    void SceneObjectManager::QueryOccluders(const Vector3& eye, const Vector3& target, uint32_t ignoreTreeId,
        const std::string& tag, std::vector<OccluderInfo>& out) {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data) return;
        for (auto& [id, instPtr] : instances_) {
            if (!instPtr || !instPtr->model || !instPtr->wt) continue;
            const Instance& inst = *instPtr;
            if (!inst.active || inst.inUI || IsInTree(id, ignoreTreeId)) continue;
            const SceneObjectData* o = data->Find(id);
            if (!o || (!tag.empty() && o->tag != tag)) continue;
            // モデルの外枠の箱 (-1〜1) → ワールド
            const Vector3 mn = inst.model->GetBoundsMin(), mx = inst.model->GetBoundsMax();
            Vector3 half = (mx - mn) * 0.5f;
            half.x = (std::max)(half.x, 0.01f);
            half.y = (std::max)(half.y, 0.01f);
            half.z = (std::max)(half.z, 0.01f);
            const Vector3 center = (mn + mx) * 0.5f;
            const Matrix4x4 boxToWorld = Matrix4x4::Multiply(Matrix4x4::Multiply(Matrix4x4::MakeScaleMatrix(half),
                Matrix4x4::MakeTranslateMatrix(center)), inst.wt->matWorld_);
            const Matrix4x4 worldToBox = Matrix4x4::Inverse(boxToWorld);
            const Vector3 a = Matrix4x4::Transform(eye, worldToBox);
            const Vector3 b = Matrix4x4::Transform(target, worldToBox);
            auto inside = [](const Vector3& p) { return std::fabs(p.x) <= 1.0f && std::fabs(p.y) <= 1.0f && std::fabs(p.z) <= 1.0f; };
            if (inside(b)) continue;        // 相手を中に含む物 (床・部屋・地形) は、ふさいでいる物にしない
            // 線 a → b と箱 [-1, 1] の、入る所・出る所
            float enter = -FLT_MAX, exit = FLT_MAX;
            const float pa[3] = { a.x, a.y, a.z }, pb[3] = { b.x, b.y, b.z };
            bool miss = false;
            for (int axis = 0; axis < 3 && !miss; ++axis) {
                const float d = pb[axis] - pa[axis];
                if (std::fabs(d) < 1e-8f) {
                    if (std::fabs(pa[axis]) > 1.0f) miss = true;
                    continue;
                }
                float t1 = (-1.0f - pa[axis]) / d, t2 = (1.0f - pa[axis]) / d;
                if (t1 > t2) std::swap(t1, t2);
                enter = (std::max)(enter, t1);
                exit = (std::min)(exit, t2);
                if (enter > exit) miss = true;
            }
            if (miss) continue;
            // カメラが箱の中 (面から近い所 = 0.25m も中とみなす。カメラの手前で切れて、中が見えてしまうため)
            auto axisLength = [&](int row) {
                return std::sqrt(boxToWorld.m[row][0] * boxToWorld.m[row][0] + boxToWorld.m[row][1] * boxToWorld.m[row][1] + boxToWorld.m[row][2] * boxToWorld.m[row][2]);
            };
            const float kNear = 0.25f;
            const float mx0 = 1.0f + kNear / (std::max)(axisLength(0), 0.001f);
            const float my0 = 1.0f + kNear / (std::max)(axisLength(1), 0.001f);
            const float mz0 = 1.0f + kNear / (std::max)(axisLength(2), 0.001f);
            const bool containsEye = std::fabs(a.x) <= mx0 && std::fabs(a.y) <= my0 && std::fabs(a.z) <= mz0;
            if (!containsEye && (enter < 0.0f || enter >= 1.0f)) continue;
            OccluderInfo info;
            info.id = id;
            info.worldToBox = worldToBox;
            info.enter = (std::max)(enter, 0.0f);
            info.exit = (std::min)(exit, 1.0f);
            info.containsEye = containsEye;
            out.push_back(info);
        }
    }

    bool SceneObjectManager::GetInstanceBounds(uint32_t id, Vector3& outMin, Vector3& outMax) const {
        const auto it = instances_.find(id);
        if (it == instances_.end() || !it->second || !it->second->model) return false;
        outMin = it->second->model->GetBoundsMin();
        outMax = it->second->model->GetBoundsMax();
        return true;
    }

    void SceneObjectManager::DrawCameraFrustums(float aspect) {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        if (aspect <= 0.01f) aspect = 16.0f / 9.0f;
        for (const auto& o : syncedData_->objects) {
            const ComponentData* cam = nullptr;
            for (const ComponentData& cd : o.components) if (cd.type == "CameraComponent") { cam = &cd; break; }
            if (!cam) continue;
            const float fov = cam->params.value("fov", 45.0f) * kDegToRad;     // 縦の画角
            const float nearZ = (std::max)(cam->params.value("nearZ", 0.1f), 0.001f);
            const float farZ = cam->params.value("farZ", 1000.0f);
            const bool selected = o.id == editorFocus_;
            // 線を引く奥行き : 選んでいる物は長く (far が近ければ far まで)
            const float depth = (std::min)(farZ, selected ? 15.0f : 6.0f);
            const bool starting = cam->params.value("isStarting", false);
            const Vector4 color = selected ? Vector4{ 1.0f, 0.95f, 0.55f, 1.0f } : (starting ? Vector4{ 1.0f, 0.9f, 0.5f, 0.6f } : Vector4{ 0.85f, 0.85f, 0.85f, 0.45f });
            const float thickness = selected ? 2.0f : 1.2f;
            const Matrix4x4 m = StripScale(ComputeWorldMatrix(*syncedData_, o));
            const float tanY = std::tan(fov * 0.5f), tanX = tanY * aspect;
            // 画面の真ん中の位置 (screenCenter) で、四角すいの向きが少しずれる
            const float cx = (cam->params.value("screenCenterX", 0.5f) - 0.5f) * 2.0f;
            const float cy = (cam->params.value("screenCenterY", 0.5f) - 0.5f) * 2.0f;
            auto corner = [&](float d, float sx, float sy) {
                return Matrix4x4::Transform(Vector3{ (sx - cx) * tanX * d, (sy + cy) * tanY * d, d }, m);
            };
            const Vector3 eye = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, m);
            const Vector3 n[4] = { corner(nearZ, -1, -1), corner(nearZ, 1, -1), corner(nearZ, 1, 1), corner(nearZ, -1, 1) };
            const Vector3 f[4] = { corner(depth, -1, -1), corner(depth, 1, -1), corner(depth, 1, 1), corner(depth, -1, 1) };
            for (int i = 0; i < 4; ++i) {
                lines->AddLine(n[i], n[(i + 1) % 4], color, thickness);
                lines->AddLine(f[i], f[(i + 1) % 4], color, thickness);
                lines->AddLine(eye, f[i], color, thickness);
            }
            // 上の向き (奥の四角の上に三角)
            const Vector3 top = corner(depth, 0.0f, 1.25f);
            lines->AddLine(f[3], top, color, thickness);
            lines->AddLine(top, f[2], color, thickness);
        }
    }

    void SceneObjectManager::DrawEmptyMarkers() {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        auto isUI = [this](const SceneObjectData& o) {
            for (const SceneObjectData* p = &o; p; p = p->parentId ? syncedData_->Find(p->parentId) : nullptr) {
                for (const ComponentData& cd : p->components) if (cd.type.rfind("UI", 0) == 0) return true;
            }
            return false;
        };
        for (const auto& o : syncedData_->objects) {
            if (!o.modelPath.empty() || isUI(o)) continue;
            const Vector3 p = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, ComputeWorldMatrix(*syncedData_, o));
            const bool selected = o.id == editorFocus_;
            const float r = selected ? 0.3f : 0.2f;
            const float t = selected ? 2.5f : 1.5f;
            // 小さな 3 本の軸 (X 赤・Y 緑・Z 青) と、まわりの丸
            lines->AddLine(p - Vector3{ r, 0.0f, 0.0f }, p + Vector3{ r, 0.0f, 0.0f }, Vector4{ 1.0f, 0.4f, 0.4f, selected ? 1.0f : 0.7f }, t);
            lines->AddLine(p - Vector3{ 0.0f, r, 0.0f }, p + Vector3{ 0.0f, r, 0.0f }, Vector4{ 0.5f, 1.0f, 0.4f, selected ? 1.0f : 0.7f }, t);
            lines->AddLine(p - Vector3{ 0.0f, 0.0f, r }, p + Vector3{ 0.0f, 0.0f, r }, Vector4{ 0.4f, 0.6f, 1.0f, selected ? 1.0f : 0.7f }, t);
            lines->AddSphere(p, r * 0.6f, Vector4{ 1.0f, 1.0f, 1.0f, selected ? 0.9f : 0.45f }, t, 12);
        }
    }

    bool SceneObjectManager::GetTreeBounds(uint32_t rootId, Vector3& outMin, Vector3& outMax) {
        bool any = false;
        for (auto& [id, instPtr] : instances_) {
            if (!instPtr || !instPtr->model || !instPtr->wt || !instPtr->active || instPtr->inUI || !IsInTree(id, rootId)) continue;
            const Vector3 mn = instPtr->model->GetBoundsMin(), mx = instPtr->model->GetBoundsMax();
            for (int corner = 0; corner < 8; ++corner) {
                const Vector3 local{ (corner & 1) ? mx.x : mn.x, (corner & 2) ? mx.y : mn.y, (corner & 4) ? mx.z : mn.z };
                const Vector3 p = Matrix4x4::Transform(local, instPtr->wt->matWorld_);
                if (!any) { outMin = outMax = p; any = true; continue; }
                outMin = Vector3{ (std::min)(outMin.x, p.x), (std::min)(outMin.y, p.y), (std::min)(outMin.z, p.z) };
                outMax = Vector3{ (std::max)(outMax.x, p.x), (std::max)(outMax.y, p.y), (std::max)(outMax.z, p.z) };
            }
        }
        return any;
    }

    // ============================================================
    //  分割 (Fracture)
    // ============================================================
    const std::vector<Fracture::Piece>* SceneObjectManager::GetFracturePieces(const std::string& fracturePath) {
        Fracture::PathInfo info;
        if (!Fracture::ParsePath(fracturePath, info)) return nullptr;
        if (Fracture::IsFracturePath(info.inner)) return nullptr;      // 破片をさらに切る、は扱わない
        Model* base = GetOrLoadModel(info.inner);
        if (!base || base->GetSkin()) return nullptr;                   // ボーン付きは切らない
        // 元のモデルの見た目 : 材質が 1 つのモデル (プリミティブなど) は、モデル全体の色・テクスチャ・UV を使っている
        Fracture::Source source;
        source.data = &base->GetModelData();
        source.root = base->GetRootMatrix();
        const auto& meshes = base->GetModelData().meshes;
        for (const MeshData& mesh : meshes) {
            MaterialData m = mesh.material;
            if (meshes.size() == 1) {
                if (const Material* mat = base->GetMaterial()) {
                    m.color = mat->color;
                    m.uvScale = Vector2{ mat->uvTransform.m[0][0], mat->uvTransform.m[1][1] };
                    m.uvOffset = Vector2{ mat->uvTransform.m[3][0], mat->uvTransform.m[3][1] };
                }
                if (!base->GetTexturePath().empty()) m.textureFilePath = base->GetTexturePath();
            }
            source.materials.push_back(m);
        }
        return &Fracture::GetPieces(Fracture::PiecesKey(fracturePath), source, info.settings);
    }

    int SceneObjectManager::PrepareFracture(const std::string& piecePath, std::vector<Vector3>& centers, std::vector<Vector3>& halfSizes) {
        centers.clear();
        halfSizes.clear();
        const std::vector<Fracture::Piece>* pieces = GetFracturePieces(piecePath);
        if (!pieces) return 0;
        for (const Fracture::Piece& p : *pieces) {
            centers.push_back(p.center);
            halfSizes.push_back(p.halfSize);
        }
        return static_cast<int>(pieces->size());
    }

    GameObject SceneObjectManager::CreateObject(const std::string& name, const std::string& modelPath) {
        if (!playData_) return GameObject();
        const uint32_t id = playData_->AddNamed(name, modelPath, Vector3{ 0.0f, 0.0f, 0.0f });
        return GameObject(playData_, id);
    }

    void SceneObjectManager::DrawCameraSilhouette(const Camera& camera) {
        const CameraOcclusionFrame& frame = CameraOcclusionFrame::Get();
        const uint32_t root = frame.targetId;
        if (root == 0 || !syncedData_) return;
        CameraSilhouette::Get().Render(camera, frame.silhouetteColor,
            [this, root](ID3D12PipelineState* pipeline, ID3D12RootSignature* rootSignature, D3D12_GPU_VIRTUAL_ADDRESS viewProjection, D3D12_GPU_VIRTUAL_ADDRESS color) {
                // 相手と子孫 (体の部品) を全部描く
                for (auto& [id, instPtr] : instances_) {
                    if (!instPtr || !instPtr->model || !instPtr->active || instPtr->inUI || !IsInTree(id, root)) continue;
                    instPtr->model->DrawSilhouette(*instPtr->wt, viewProjection, pipeline, PrepareSkin(id, *instPtr), rootSignature, color);
                }
            });
    }

    void SceneObjectManager::DrawCameraAreaGizmos() {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        auto readV3 = [](const nlohmann::json& j, const char* key, const Vector3& fallback) {
            const auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        };
        for (const auto& o : syncedData_->objects) {
            for (const ComponentData& cd : o.components) {
                if (cd.type != "CameraArea") continue;
                const nlohmann::json& p = cd.params;
                const bool selected = o.id == editorFocus_;
                const float thickness = selected ? 3.0f : 1.5f;
                const Vector4 color = selected ? Vector4{ 1.0f, 0.75f, 0.25f, 1.0f } : Vector4{ 1.0f, 0.65f, 0.2f, 0.55f };
                const Matrix4x4 m = StripScale(ComputeWorldMatrix(*syncedData_, o));
                const Vector3 origin = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, m);
                const Vector3 axisX = Matrix4x4::TransformNormal(Vector3{ 1.0f, 0.0f, 0.0f }, m);
                const Vector3 axisY = Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, m);
                const Vector3 axisZ = Matrix4x4::TransformNormal(Vector3{ 0.0f, 0.0f, 1.0f }, m);
                // ---- 範囲 ----
                const std::string shape = p.value("shape", std::string("Box"));
                const float radius = p.value("radius", 5.0f);
                const float height = p.value("height", 6.0f);
                if (shape == "Sphere") {
                    lines->AddSphere(origin, radius, color, thickness, 40);
                } else if (shape == "Cylinder") {
                    const Vector3 up = axisY * (height * 0.5f);
                    lines->AddCircle(origin + up, axisX, axisZ, radius, color, thickness, 48);
                    lines->AddCircle(origin - up, axisX, axisZ, radius, color, thickness, 48);
                    for (const Vector3& side : { axisX, axisZ, -axisX, -axisZ }) {
                        const Vector3 q = origin + side * radius;
                        lines->AddLine(q - up, q + up, color, thickness);
                    }
                } else {
                    lines->AddBox(m, Vector3{ 0.0f, 0.0f, 0.0f }, readV3(p, "size", Vector3{ 10.0f, 6.0f, 10.0f }), color, thickness);
                }
                // ---- カメラ ----
                const std::string pattern = p.value("pattern", std::string("Follow"));
                const Vector4 camColor{ 0.4f, 0.85f, 1.0f, selected ? 1.0f : 0.6f };
                if (pattern == "Fixed" || pattern == "LookAt") {
                    const Vector3 cam = Matrix4x4::Transform(readV3(p, "cameraPosition", Vector3{ 0.0f, 3.0f, -6.0f }), m);
                    lines->AddSphere(cam, 0.25f, camColor, thickness, 16);
                    if (pattern == "Fixed") {
                        const Vector3 forward = Matrix4x4::TransformNormal(
                            CameraRigMath::ForwardFromRotation(readV3(p, "cameraRotation", Vector3{ 15.0f, 0.0f, 0.0f })), m);
                        lines->AddLine(cam, cam + forward * 2.0f, camColor, thickness);
                    } else {
                        lines->AddLine(cam, origin, Vector4{ camColor.x, camColor.y, camColor.z, 0.35f }, 1.0f);
                    }
                } else if (pattern == "Rail") {
                    std::vector<Vector3> pins = CameraRigMath::ReadPins(p.value("rail", nlohmann::json::array()));
                    for (Vector3& pin : pins) pin = Matrix4x4::Transform(pin, m);
                    const std::vector<Vector3> curve = CameraRigMath::SampleRail(pins, 16);
                    for (size_t i = 1; i < curve.size(); ++i) lines->AddLine(curve[i - 1], curve[i], camColor, thickness);
                    for (const Vector3& pin : pins) lines->AddSphere(pin, 0.18f, camColor, thickness, 12);
                }
            }
        }
    }

    void SceneObjectManager::Clear() {
        StopPlay();
        rains_.clear();
        weatherGpu_ = WeatherGpu{};
        puddleSet_.count = 0;
        waters_.clear();
        waterRipples_.clear();
        waterTracked_.clear();
        splash_.Clear();
        wetness_ = 0.0f;
        weatherWasPlaying_ = false;
        particles_.Clear();
        instances_.clear();
        graveyard_.clear();
        uiCamera_.reset();
        uiLight_ = nullptr;
        // ボクセルの色の画像のテクスチャも返す (シーンを開き直すたびに増えないように)
        std::vector<std::pair<std::string, std::unique_ptr<Model>>> voxelModels;
        for (auto& g : modelGraveyard_) if (g.model && Voxelizer::IsVoxelPath(g.path)) voxelModels.emplace_back(g.path, std::move(g.model));
        for (auto& [path, model] : models_) if (model && Voxelizer::IsVoxelPath(path)) voxelModels.emplace_back(path, std::move(model));
        modelGraveyard_.clear();
        models_.clear();
        for (const auto& [path, model] : voxelModels) ReleaseVoxelTextures(path, *model);
        syncedData_ = nullptr;
        postEffects_.clear();

        // UI: 文字のテクスチャは自分で作った物なので返す(画像ファイルのテクスチャは共有なのでそのまま)
        for (auto& [key, text] : uiTexts_) {
            UIPlatform::ReleaseTexture(text.handle);
            UIPlatform::ReleaseTexture(text.outlineHandle);
        }
        for (auto& grave : uiGraveyard_) UIPlatform::ReleaseTexture(grave.texture);
        uiTexts_.clear();
        uiGraveyard_.clear();
        uiVisuals_.clear();
        uiGlyphSprites_.clear();
        uiGlyphDraws_.clear();
        uiElements_.clear();
        uiNeonDraws_.clear();
        editorFocus_ = 0;
    }

    bool SceneObjectManager::GetLocalBounds(const std::string& modelPath, Vector3& outMin, Vector3& outMax) const {
        auto it = models_.find(modelPath);
        if (it == models_.end() || !it->second) return false;
        outMin = it->second->GetBoundsMin();     // ★Model へ追加するゲッター
        outMax = it->second->GetBoundsMax();
        return true;
    }

    bool SceneObjectManager::Differs(const SceneObjectData& a, const SceneObjectData& b) {
        auto ne = [](const Vector3& l, const Vector3& r) { return l.x != r.x || l.y != r.y || l.z != r.z; };
        const auto& ja = a.joint;
        const auto& jb = b.joint;
        const bool jointChanged = ja.active != jb.active || (jb.active &&
            (ne(ja.anchor, jb.anchor) || ne(ja.normal, jb.normal) || ne(ja.angle, jb.angle) || ja.surfaceAxes != jb.surfaceAxes));
        return ne(a.translate, b.translate) || a.rotation != b.rotation || ne(a.scale, b.scale) || jointChanged;
    }

    void SceneObjectManager::ApplyTransform(WorldTransform& wt, const SceneObjectData& o) {
        wt.scale_ = o.scale;
        wt.rotation_ = o.rotation;
        wt.translate_ = o.translate;
        // 関節の回転も含めた行列 (SceneMath と同じ式) を、親の行列に掛けて送る
        const Matrix4x4 local = MakeWorldMatrix(o);
        wt.SetWorldMatrix(wt.parent_ ? Matrix4x4::Multiply(local, wt.parent_->matWorld_) : local);
    }

    void SceneObjectManager::RefreshJointStates(const SceneData& data) {
        for (const auto& o : data.objects) {
            const ComponentData* jointData = nullptr;
            for (const auto& c : o.components) {
                if (c.type == "Joint") { jointData = &c; break; }
            }
            if (!jointData) { o.joint.active = false; continue; }
            // Play 中は JointComponent が自分で書き込む (なめらかに追いかけている途中の角度)
            if (playing_ && GetComponent<JointComponent>(o.id)) continue;
            JointComponent joint;
            JsonReadVisitor reader(jointData->params);
            joint.Reflect(reader);
            o.joint = joint.MakeState(joint.GetAngle());
        }
    }

    bool SceneObjectManager::PickModelSurface(const std::string& modelPath, const Vector3& localOrigin, const Vector3& localDirection,
        bool nearestIfMiss, Vector3& outPoint, Vector3& outNormal) const {
        auto it = models_.find(modelPath);
        if (it == models_.end() || !it->second) return false;
        if (it->second->RaycastLocal(localOrigin, localDirection, outPoint, outNormal)) return true;
        return nearestIfMiss && it->second->ClosestSurfacePointToRay(localOrigin, localDirection, outPoint, outNormal);
    }

    // ============================================================
    // Raycast : レイとコライダー (トリガー以外) の一番手前の交点 (IK の Ground などが使う)
    // ============================================================
    namespace {
        bool RayAABB(const Vector3& o, const Vector3& d, const CollisionShapes::AABB& box, float& tHit, Vector3& normal) {
            float tMin = 0.0f, tMax = FLT_MAX;
            int axisHit = -1;
            float signHit = 0.0f;
            const float origin[3] = { o.x, o.y, o.z }, dir[3] = { d.x, d.y, d.z };
            const float mn[3] = { box.min.x, box.min.y, box.min.z }, mx[3] = { box.max.x, box.max.y, box.max.z };
            for (int a = 0; a < 3; ++a) {
                if (std::fabs(dir[a]) < 1e-9f) {
                    if (origin[a] < mn[a] || origin[a] > mx[a]) return false;
                    continue;
                }
                float t1 = (mn[a] - origin[a]) / dir[a], t2 = (mx[a] - origin[a]) / dir[a];
                float s = -1.0f;                     // t1 は min 側の面 (外向きの法線は -軸)
                if (t1 > t2) { std::swap(t1, t2); s = 1.0f; }
                if (t1 > tMin) { tMin = t1; axisHit = a; signHit = s; }
                tMax = (std::min)(tMax, t2);
                if (tMin > tMax) return false;
            }
            if (axisHit < 0) return false;           // 始点が箱の中
            tHit = tMin;
            normal = Vector3{ axisHit == 0 ? signHit : 0.0f, axisHit == 1 ? signHit : 0.0f, axisHit == 2 ? signHit : 0.0f };
            return true;
        }

        // 縦向き円柱とレイ。横の面と、上下のふたの近い方
        bool RayCylinder(const Vector3& o, const Vector3& d, const Vector3& center, float radius, float halfHeight, float& tHit, Vector3& normal) {
            const float yMin = center.y - halfHeight, yMax = center.y + halfHeight;
            const float ox = o.x - center.x, oz = o.z - center.z;
            float best = FLT_MAX;
            const float a = d.x * d.x + d.z * d.z;
            if (a > 1e-12f && radius > 0.0f) {
                const float b = ox * d.x + oz * d.z;
                const float c = ox * ox + oz * oz - radius * radius;
                const float disc = b * b - a * c;
                if (disc >= 0.0f) {
                    const float t = (-b - std::sqrt(disc)) / a;
                    const float y = o.y + d.y * t;
                    if (t >= 0.0f && y >= yMin && y <= yMax) {
                        best = t;
                        normal = Vector3{ (ox + d.x * t) / radius, 0.0f, (oz + d.z * t) / radius };
                    }
                }
            }
            if (std::fabs(d.y) > 1e-12f) {
                for (const float capY : { yMax, yMin }) {
                    const float t = (capY - o.y) / d.y;
                    if (t < 0.0f || t >= best) continue;
                    const float px = ox + d.x * t, pz = oz + d.z * t;
                    if (px * px + pz * pz > radius * radius) continue;
                    best = t;
                    normal = Vector3{ 0.0f, capY == yMax ? 1.0f : -1.0f, 0.0f };
                }
            }
            if (best == FLT_MAX) return false;
            tHit = best;
            return true;
        }

        bool RaySphere(const Vector3& o, const Vector3& d, const Vector3& center, float radius, float& tHit, Vector3& normal) {
            const Vector3 m = o - center;
            const float b = Vector3::Dot(m, d);
            const float c = Vector3::Dot(m, m) - radius * radius;
            if (c > 0.0f && b > 0.0f) return false;
            const float disc = b * b - c;
            if (disc < 0.0f) return false;
            tHit = (std::max)(-b - std::sqrt(disc), 0.0f);
            const Vector3 p = o + d * tHit;
            const float length = Vector3::Distance(p, center);
            normal = length > 1e-6f ? (p - center) / length : Vector3{ 0.0f, 1.0f, 0.0f };
            return true;
        }
    }

    bool SceneObjectManager::Raycast(const Vector3& origin, const Vector3& direction, float maxDistance,
        uint32_t ignoreTreeId, Vector3& outPoint, Vector3& outNormal) {
        const SceneData* data = playData_ ? playData_ : syncedData_;
        const float length = Vector3::Length(direction);
        if (!data || length < 1e-6f || maxDistance <= 0.0f) return false;
        const Vector3 d = direction / length;
        float best = maxDistance;
        bool hit = false;
        for (const auto& o : data->objects) {
            if (o.colliders.empty() || !data->IsActiveInHierarchy(o)) continue;
            if (ignoreTreeId != 0 && (o.id == ignoreTreeId || data->IsDescendant(o.id, ignoreTreeId))) continue;
            const Matrix4x4 world = ComputeWorldMatrix(*data, o);
            for (const ColliderData& c : o.colliders) {
                if (c.isTrigger) continue;
                const WorldCollider wc = MakeWorldCollider(c, world);
                float t = 0.0f;
                Vector3 n{ 0.0f, 1.0f, 0.0f };
                bool ok = false;
                if (wc.cylinder) {
                    ok = RayCylinder(origin, d, wc.cylinderCenter, wc.cylinderRadius, wc.cylinderHalfHeight, t, n);
                } else if (wc.capsule) {
                    // カプセルは、芯に沿って並べた球で近似する
                    constexpr int kSamples = 8;
                    for (int s = 0; s <= kSamples; ++s) {
                        const Vector3 center = wc.segmentStart + (wc.segmentEnd - wc.segmentStart) * (static_cast<float>(s) / kSamples);
                        float ts; Vector3 ns;
                        if (RaySphere(origin, d, center, wc.capsuleRadius, ts, ns) && (!ok || ts < t)) { t = ts; n = ns; ok = true; }
                    }
                } else if (wc.sphere) {
                    ok = RaySphere(origin, d, wc.ball.center, wc.ball.radius, t, n);
                } else {
                    ok = RayAABB(origin, d, wc.aabb, t, n);
                }
                if (ok && t <= best) {
                    best = t;
                    outPoint = origin + d * t;
                    outNormal = n;
                    hit = true;
                }
            }
        }
        return hit;
    }

    bool SceneObjectManager::OverlapSolid(const Vector3& center, const Vector3& halfExtents, uint32_t ignoreTreeId) {
        const SceneData* data = playData_ ? playData_ : syncedData_;
        if (!data) return false;
        WorldCollider box;
        box.aabb = { center - halfExtents, center + halfExtents };
        for (const auto& o : data->objects) {
            if (o.colliders.empty() || !data->IsActiveInHierarchy(o)) continue;
            if (ignoreTreeId != 0 && (o.id == ignoreTreeId || data->IsDescendant(o.id, ignoreTreeId))) continue;
            bool anySolid = false;
            for (const ColliderData& c : o.colliders) anySolid = anySolid || !c.isTrigger;
            if (!anySolid) continue;
            const Matrix4x4 world = ComputeWorldMatrix(*data, o);
            for (const ColliderData& c : o.colliders) {
                if (c.isTrigger) continue;
                if (Overlap(box, MakeWorldCollider(c, world))) return true;
            }
        }
        return false;
    }

    uint32_t SceneObjectManager::RigidbodyOwner(uint32_t id) {
        if (!playData_) return 0;
        const SceneObjectData* cur = playData_->Find(id);
        for (int guard = 0; guard < 64 && cur; ++guard) {
            if (GetComponent<RigidbodyComponent>(cur->id)) return cur->id;
            if (cur->parentId == 0) break;
            cur = playData_->Find(cur->parentId);
        }
        return 0;
    }

    // ============================================================
    // モデルのアニメーション
    // ============================================================
    namespace {
        const ComponentData* FindComponentData(const SceneObjectData& o, const char* type) {
            for (const auto& cd : o.components) if (cd.type == type) return &cd;
            return nullptr;
        }
    }

    void SceneObjectManager::UpdateAnimationPreviews(float dt) {
        if (!syncedData_) return;
        for (const auto& o : syncedData_->objects) {
            auto it = instances_.find(o.id);
            if (it == instances_.end() || !it->second) continue;
            Instance& inst = *it->second;
            const ComponentData* cd = FindComponentData(o, "ModelAnimator");
            const SkinnedModelData* skin = inst.model ? inst.model->GetSkin() : nullptr;
            if (!cd || !skin || skin->clips.empty()) { inst.previewStarted = false; continue; }

            const ModelAnimatorSettings s = ReadModelAnimatorSettings(cd->params);
            int clip = skin->FindClip(s.clip);
            if (clip < 0) clip = 0;
            const float duration = skin->clips[clip].duration;

            if (!inst.previewStarted || inst.preview.clip != clip || inst.previewModel != inst.model) {
                // 最初 / clip やモデルを変えたとき : 開始時間から
                float start = (std::min)(s.startTime, duration);
                if (s.speed < 0.0f && s.startTime <= 0.0f) start = duration;
                inst.preview.Play(clip, start);
                inst.preview.playing = s.previewInEditor;
                inst.previewAuto = s.previewInEditor;
                inst.previewModel = inst.model;
                inst.previewStarted = true;
            }
            if (s.previewInEditor != inst.previewAuto) {
                // previewInEditor を切り替えた : 再生 / 停止
                inst.previewAuto = s.previewInEditor;
                inst.preview.playing = s.previewInEditor;
                if (inst.preview.playing && inst.preview.finished) inst.preview.Play(clip, 0.0f);
            }
            inst.preview.speed = s.speed;
            inst.preview.loop = LoopModeFromName(s.loop);
            inst.preview.Advance(dt, duration);
        }
    }

    bool SceneObjectManager::GetAnimationPose(uint32_t id, const Instance& inst, int& clip, float& time) {
        const SkinnedModelData* skin = inst.model ? inst.model->GetSkin() : nullptr;
        if (!skin || skin->clips.empty()) return false;
        if (playing_) {
            const ModelAnimatorComponent* animator = GetComponent<ModelAnimatorComponent>(id);
            if (!animator || animator->GetClipIndex() < 0) return false;
            clip = animator->GetClipIndex();
            time = animator->GetTime();
        } else {
            if (!inst.previewStarted) return false;
            clip = inst.preview.clip;
            time = inst.preview.time;
        }
        return clip >= 0 && clip < static_cast<int>(skin->clips.size());
    }

    bool SceneObjectManager::GetAnimationPreview(uint32_t id, AnimationPreviewInfo& out) {
        auto it = instances_.find(id);
        if (it == instances_.end() || !it->second) return false;
        const Instance& inst = *it->second;
        const SkinnedModelData* skin = inst.model ? inst.model->GetSkin() : nullptr;
        if (!skin || skin->clips.empty()) return false;
        int clip = -1;
        if (playing_) {
            const ModelAnimatorComponent* animator = GetComponent<ModelAnimatorComponent>(id);
            if (!animator) return false;
            clip = animator->GetClipIndex();
            out.time = animator->GetTime();
            out.playing = animator->IsPlaying();
            out.runtime = true;
        } else {
            if (!inst.previewStarted) return false;
            clip = inst.preview.clip;
            out.time = inst.preview.time;
            out.playing = inst.preview.playing;
            out.runtime = false;
        }
        if (clip < 0 || clip >= static_cast<int>(skin->clips.size())) return false;
        const SkeletalClip& c = skin->clips[clip];
        out.clip = c.name;
        out.duration = c.duration;
        out.sampleRate = c.sampleRate;
        out.frameCount = c.frameCount;
        return true;
    }

    void SceneObjectManager::SetAnimationPreviewTime(uint32_t id, float time) {
        if (playing_) {
            if (ModelAnimatorComponent* animator = GetComponent<ModelAnimatorComponent>(id)) {
                animator->Pause();
                animator->SetTime(time);
            }
            return;
        }
        auto it = instances_.find(id);
        if (it == instances_.end() || !it->second || !it->second->previewStarted) return;
        Instance& inst = *it->second;
        const SkinnedModelData* skin = inst.model ? inst.model->GetSkin() : nullptr;
        if (!skin || inst.preview.clip < 0 || inst.preview.clip >= static_cast<int>(skin->clips.size())) return;
        inst.preview.playing = false;
        inst.preview.finished = false;
        inst.preview.time = (std::clamp)(time, 0.0f, skin->clips[inst.preview.clip].duration);
    }

    void SceneObjectManager::SetAnimationPreviewPlaying(uint32_t id, bool play) {
        if (playing_) {
            if (ModelAnimatorComponent* animator = GetComponent<ModelAnimatorComponent>(id)) {
                if (play) animator->Resume(); else animator->Pause();
            }
            return;
        }
        auto it = instances_.find(id);
        if (it == instances_.end() || !it->second || !it->second->previewStarted) return;
        Instance& inst = *it->second;
        if (play && inst.preview.finished) {
            const SkinnedModelData* skin = inst.model ? inst.model->GetSkin() : nullptr;
            const float duration = (skin && inst.preview.clip >= 0 && inst.preview.clip < static_cast<int>(skin->clips.size()))
                ? skin->clips[inst.preview.clip].duration : 0.0f;
            inst.preview.Play(inst.preview.clip, inst.preview.speed < 0.0f ? duration : 0.0f);
            return;
        }
        inst.preview.playing = play;
    }

    void SceneObjectManager::ReleaseVoxelTextures(const std::string& path, const Model& model) {
        if (!Voxelizer::IsVoxelPath(path)) return;
        // 同じ設定に戻して作り直した物は、同じ名前の画像 = 同じテクスチャを使っているので返さない
        if (models_.count(path)) return;
        for (const MeshData& mesh : model.GetModelData().meshes) TextureManager::UnloadFile(mesh.material.textureFilePath);
    }

    void SceneObjectManager::RetireUnusedPrimitiveModels() {
        for (auto& g : modelGraveyard_) --g.framesLeft;
        for (const auto& g : modelGraveyard_) {
            if (g.framesLeft <= 0 && g.model) ReleaseVoxelTextures(g.path, *g.model);
        }
        modelGraveyard_.erase(std::remove_if(modelGraveyard_.begin(), modelGraveyard_.end(),
            [](const ModelGrave& g) { return g.framesLeft <= 0; }), modelGraveyard_.end());

        // 作り直せる物 (プリミティブ・ボクセル) だけ、使われなくなったら消す (ファイルのモデルは共有のまま残す)
        auto retirable = [](const std::string& path) {
            return PrimitiveMesh::IsPrimitivePath(path) || Voxelizer::IsVoxelPath(path) || Fracture::IsFracturePath(path);
        };
        bool hasRetirable = false;
        for (const auto& [path, model] : models_) if (retirable(path)) { hasRetirable = true; break; }
        if (!hasRetirable) return;
        std::set<const Model*> used;
        for (const auto& [id, inst] : instances_) if (inst && inst->model) used.insert(inst->model);
        for (const auto& g : graveyard_) if (g.inst && g.inst->model) used.insert(g.inst->model);
        for (auto it = models_.begin(); it != models_.end();) {
            if (retirable(it->first) && !used.count(it->second.get())) {
                modelGraveyard_.push_back({ kGraveFrames, std::move(it->second), it->first });
                it = models_.erase(it);
            } else {
                ++it;
            }
        }
    }

    Model* SceneObjectManager::GetOrLoadModel(const std::string& path) {
        if (path.empty()) return nullptr;      // モデル無し(カメラや判定だけのオブジェクト)
        auto it = models_.find(path);
        if (it != models_.end()) return it->second.get();

        // 分割 (fracture:<破片 / プレビュー>;<設定>|<元のパス>) : 元のモデルを面で切った破片 (Fracture コンポーネント)
        if (Fracture::IsFracturePath(path)) {
            Fracture::PathInfo info;
            if (!Fracture::ParsePath(path, info)) return nullptr;
            const std::vector<Fracture::Piece>* pieces = GetFracturePieces(path);
            if (!pieces || pieces->empty()) return GetOrLoadModel(info.inner);     // 切れない (ボーン付きなど) : 元のまま
            ModelData data;
            if (info.piece >= 0) {
                if (info.piece >= static_cast<int>(pieces->size())) return nullptr;
                data = (*pieces)[static_cast<size_t>(info.piece)].data;
            } else {
                data = Fracture::BuildPreview(*pieces, info.spread);
            }
            auto model = Model::CreateFromModelData(data, path);
            // 見た目は元のモデルに合わせる (色の重ね方・ライト)。材質が 1 つなら、色と UV もモデル全体に
            if (Model* base = GetOrLoadModel(info.inner)) {
                model->SetBlendMode(base->GetBlendMode());
                if (const Material* m = base->GetMaterial()) model->SetLightingEnabled(m->enableLighting != 0);
            }
            if (data.meshes.size() == 1) {
                const MaterialData& m = data.meshes[0].material;
                model->SetColor(m.color);
                model->SetUVTransform(m.uvScale, 0.0f, m.uvOffset);
            }
            Model* raw = model.get();
            models_[path] = std::move(model);
            return raw;
        }

        // ドット (voxel:<設定>|<元のパス>) : 元のモデルを、立方体の集まりに作り直す (Voxelize コンポーネント)
        if (Voxelizer::IsVoxelPath(path)) {
            std::string inner;
            Voxelizer::Settings settings;
            if (!Voxelizer::ParsePath(path, inner, settings)) return nullptr;
            Voxelizer::Source source;
            ModelData primitiveData;
            bool lighting = true;
            std::string cacheKey = path;
            if (PrimitiveMesh::IsPrimitivePath(inner)) {
                PrimitiveMesh::Spec spec;
                if (!PrimitiveMesh::Parse(inner, spec)) return nullptr;
                primitiveData = PrimitiveMesh::BuildModelData(spec);
                source.data = &primitiveData;
                source.color = Vector4{ spec.material.color[0], spec.material.color[1], spec.material.color[2], spec.material.color[3] };
                source.uvScale = Vector2{ spec.material.uvScale[0], spec.material.uvScale[1] };
                source.uvOffset = Vector2{ spec.material.uvOffset[0], spec.material.uvOffset[1] };
                lighting = spec.material.lighting;
            } else {
                Model* base = GetOrLoadModel(inner);
                if (!base) return nullptr;
                if (base->GetSkin()) return base;       // ボーン付きは作り直さない (そのまま描く)
                source.data = &base->GetModelData();
                source.root = base->GetRootMatrix();
            }
            // 色の画像の名前 : 設定 + テクスチャの更新時刻 (画像を描き直したら作り直す)
            for (const MeshData& mesh : source.data->meshes) {
                std::error_code ec;
                const auto time = std::filesystem::last_write_time(ProjectPaths::FromUtf8(mesh.material.textureFilePath), ec);
                if (!ec) cacheKey += "|" + std::to_string(static_cast<long long>(time.time_since_epoch().count()));
            }
            ModelData voxels;
            std::string error;
            const auto start = std::chrono::steady_clock::now();
            if (!Voxelizer::Build(source, settings, cacheKey, voxels, &error)) {
                DebugLog::Warning("[Voxelize] {} : {}", inner, error);
                return GetOrLoadModel(inner);      // 作り直せなかったら、元のモデルのまま
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            DebugLog::Log("[Voxelize] {} : {} vertices ({:.0f} ms)", inner, voxels.meshes.empty() ? 0 : voxels.meshes[0].vertices.size(), ms);
            auto model = Model::CreateFromModelData(voxels, path);
            model->SetLightingEnabled(lighting);
            if (settings.dotLighting) model->SetVoxelLightSize(settings.voxelSize);    // ライト・影もドットのマスごとに (拡大 1 のとき)
            Model* raw = model.get();
            models_[path] = std::move(model);
            return raw;
        }

        // プリミティブ (primitive:<形>?<設定>) : ファイルの代わりに、設定から形を作る
        if (PrimitiveMesh::IsPrimitivePath(path)) {
            PrimitiveMesh::Spec spec;
            if (!PrimitiveMesh::Parse(path, spec)) {
                std::printf("[SceneObjectManager] unknown primitive: %s\n", path.c_str());
                return nullptr;
            }
            auto model = Model::CreateFromModelData(PrimitiveMesh::BuildModelData(spec), path);
            // 見た目 : 色の重ね方 (半透明・加算など)・ライト・色・UV のくり返し / ずらし
            const PrimitiveMesh::MaterialSpec& m = spec.material;
            static const Model::BlendMode kBlend[] = { Model::BlendMode::kNone, Model::BlendMode::kNormal, Model::BlendMode::kAdd,
                Model::BlendMode::kMultiply, Model::BlendMode::kScreen, Model::BlendMode::kSubtract };
            const auto& names = PrimitiveMesh::BlendNames();
            const size_t blend = static_cast<size_t>(std::find(names.begin(), names.end(), m.blend) - names.begin());
            model->SetBlendMode(blend < names.size() ? kBlend[blend] : Model::BlendMode::kNone);
            model->SetLightingEnabled(m.lighting);
            model->SetColor(Vector4{ m.color[0], m.color[1], m.color[2], m.color[3] });
            model->SetUVTransform(Vector2{ m.uvScale[0], m.uvScale[1] }, 0.0f, Vector2{ m.uvOffset[0], m.uvOffset[1] });
            Model* raw = model.get();
            models_[path] = std::move(model);
            return raw;
        }

        std::filesystem::path p(ProjectPaths::MapLegacyPath(path));     // 前の版のエンジンの物のパス (resources/primitives/Cube.obj など) も読める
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

    std::vector<Component*> SceneObjectManager::CreateComponents(uint32_t objectId, std::vector<std::unique_ptr<Component>>& out) {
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

    void SceneObjectManager::FlushPending() {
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

    bool SceneObjectManager::CanRun(const Component& c) {
        if (!c.owner.IsValid()) return false;
        return c.owner.IsActiveInHierarchy() || c.RunsWhenInactive();
    }

    void SceneObjectManager::ChooseStartingCamera() {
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

    SceneObjectManager::WorldCollider SceneObjectManager::MakeWorldCollider(const ColliderData& c, const Matrix4x4& world) {
        WorldCollider result;
        result.trigger = c.isTrigger;

        if (c.type == "Cylinder") {
            // 縦向き (ワールド Y) の円柱。回転は無視して、位置と拡大率だけ使う
            const Vector3 centre = Matrix4x4::Transform(c.center, world);
            auto stretch = [&](const Vector3& axis) {
                return Vector3::Distance(Matrix4x4::Transform(c.center + axis, world), centre);
            };
            result.cylinder = true;
            result.cylinderCenter = centre;
            result.cylinderRadius = c.radius * (std::max)(stretch({ 1.0f, 0.0f, 0.0f }), stretch({ 0.0f, 0.0f, 1.0f }));
            result.cylinderHalfHeight = c.height * 0.5f * stretch({ 0.0f, 1.0f, 0.0f });
            const Vector3 extent{ result.cylinderRadius, result.cylinderHalfHeight, result.cylinderRadius };
            result.aabb = { centre - extent, centre + extent };
            return result;
        }

        if (c.type == "Capsule") {
            // ローカルの芯: center から長い向きへ ±(全長/2 - 半径)。全長が直径より短ければ球と同じ
            const int direction = (std::clamp)(c.direction, 0, 2);
            const Vector3 axes[3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
            const float half = (std::max)(c.height * 0.5f - c.radius, 0.0f);
            result.capsule = true;
            result.segmentStart = Matrix4x4::Transform(c.center - axes[direction] * half, world);
            result.segmentEnd = Matrix4x4::Transform(c.center + axes[direction] * half, world);
            // 半径は、長い向きに直交する 2 軸の拡大率の大きい方で広げる
            const Vector3 centre = Matrix4x4::Transform(c.center, world);
            auto stretch = [&](const Vector3& axis) {
                return Vector3::Distance(Matrix4x4::Transform(c.center + axis, world), centre);
            };
            result.capsuleRadius = c.radius * (std::max)(
                stretch(axes[(direction + 1) % 3]), stretch(axes[(direction + 2) % 3]));
            return result;
        }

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

    Vector3 SceneObjectManager::ClosestPointOnSegment(const Vector3& point, const Vector3& a, const Vector3& b) {
        const Vector3 ab = b - a;
        const float lengthSq = Vector3::Dot(ab, ab);
        if (lengthSq < 1e-12f) return a;
        const float t = (std::clamp)(Vector3::Dot(point - a, ab) / lengthSq, 0.0f, 1.0f);
        return a + ab * t;
    }

    void SceneObjectManager::ClosestPointsOnSegments(const Vector3& a0, const Vector3& a1, const Vector3& b0, const Vector3& b1,
        Vector3& outA, Vector3& outB) {
        // 2 本の線分上の、互いに一番近い点 (Real-Time Collision Detection 5.1.9 の方法)
        constexpr float kEpsilon = 1e-12f;
        const Vector3 d1 = a1 - a0;
        const Vector3 d2 = b1 - b0;
        const Vector3 r = a0 - b0;
        const float a = Vector3::Dot(d1, d1);
        const float e = Vector3::Dot(d2, d2);
        const float f = Vector3::Dot(d2, r);
        float s = 0.0f, t = 0.0f;
        if (a <= kEpsilon && e <= kEpsilon) {
            // 両方とも点
        } else if (a <= kEpsilon) {
            t = (std::clamp)(f / e, 0.0f, 1.0f);
        } else {
            const float c = Vector3::Dot(d1, r);
            if (e <= kEpsilon) {
                s = (std::clamp)(-c / a, 0.0f, 1.0f);
            } else {
                const float b = Vector3::Dot(d1, d2);
                const float denom = a * e - b * b;
                s = (denom > kEpsilon) ? (std::clamp)((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
                t = (b * s + f) / e;
                if (t < 0.0f) { t = 0.0f; s = (std::clamp)(-c / a, 0.0f, 1.0f); }
                else if (t > 1.0f) { t = 1.0f; s = (std::clamp)((b - c) / a, 0.0f, 1.0f); }
            }
        }
        outA = a0 + d1 * s;
        outB = b0 + d2 * t;
    }

    Vector3 SceneObjectManager::ClosestPointOnSegmentToBox(const Vector3& a, const Vector3& b, const CollisionShapes::AABB& box) {
        // 線分上の点と箱の距離は、線分に沿って「下がってから上がる」形 (凸) なので、三分探索で一番近い所を探す
        auto distanceSq = [&](float t) {
            const Vector3 p = a + (b - a) * t;
            const Vector3 q{
                (std::clamp)(p.x, box.min.x, box.max.x),
                (std::clamp)(p.y, box.min.y, box.max.y),
                (std::clamp)(p.z, box.min.z, box.max.z) };
            const Vector3 d = p - q;
            return Vector3::Dot(d, d);
        };
        float lo = 0.0f, hi = 1.0f;
        for (int i = 0; i < 32; ++i) {
            const float m1 = lo + (hi - lo) / 3.0f;
            const float m2 = hi - (hi - lo) / 3.0f;
            if (distanceSq(m1) < distanceSq(m2)) hi = m2; else lo = m1;
        }
        return a + (b - a) * ((lo + hi) * 0.5f);
    }

    void SceneObjectManager::ReduceCapsules(const WorldCollider& a, const WorldCollider& b, WorldCollider& outA, WorldCollider& outB) {
        outA = a;
        outB = b;
        auto toSphere = [](WorldCollider& c, const Vector3& center) {
            c.capsule = false;
            c.sphere = true;
            c.ball = { center, c.capsuleRadius };
        };
        if (a.capsule && b.capsule) {
            Vector3 pa, pb;
            ClosestPointsOnSegments(a.segmentStart, a.segmentEnd, b.segmentStart, b.segmentEnd, pa, pb);
            toSphere(outA, pa);
            toSphere(outB, pb);
        } else if (a.capsule) {
            toSphere(outA, b.sphere
                ? ClosestPointOnSegment(b.ball.center, a.segmentStart, a.segmentEnd)
                : ClosestPointOnSegmentToBox(a.segmentStart, a.segmentEnd, b.aabb));
        } else if (b.capsule) {
            toSphere(outB, a.sphere
                ? ClosestPointOnSegment(a.ball.center, b.segmentStart, b.segmentEnd)
                : ClosestPointOnSegmentToBox(b.segmentStart, b.segmentEnd, a.aabb));
        }
    }

    bool SceneObjectManager::SeparateFromCylinder(const WorldCollider& other, const WorldCollider& cylinder, Vector3& normal, float& depth) {
        const Vector3& c = cylinder.cylinderCenter;
        const float radius = cylinder.cylinderRadius;
        const float yMin = c.y - cylinder.cylinderHalfHeight;
        const float yMax = c.y + cylinder.cylinderHalfHeight;
        auto radial = [&](float dx, float dz, float d) {
            return d > 1e-5f ? Vector3{ dx / d, 0.0f, dz / d } : Vector3{ 1.0f, 0.0f, 0.0f };
        };
        // 上下と横のうち、押し出す量が少ない方を選ぶ
        auto choose = [&](float vertical, bool up, float horizontal, const Vector3& sideNormal) {
            if (vertical <= horizontal) {
                depth = vertical;
                normal = Vector3{ 0.0f, up ? 1.0f : -1.0f, 0.0f };
            } else {
                depth = horizontal;
                normal = sideNormal;
            }
            return depth > 0.0f;
        };

        if (other.capsule) {
            // カプセルは、芯の上で円柱に一番近い点に球を置いて判定する (距離は芯に沿って凸なので三分探索)
            auto distanceSq = [&](float t) {
                const Vector3 p = other.segmentStart + (other.segmentEnd - other.segmentStart) * t;
                const float dx = p.x - c.x, dz = p.z - c.z;
                const float d = std::sqrt(dx * dx + dz * dz);
                const float outside = (std::max)(d - radius, 0.0f);
                const float above = (std::max)({ p.y - yMax, yMin - p.y, 0.0f });
                return outside * outside + above * above;
            };
            float lo = 0.0f, hi = 1.0f;
            for (int i = 0; i < 32; ++i) {
                const float m1 = lo + (hi - lo) / 3.0f;
                const float m2 = hi - (hi - lo) / 3.0f;
                if (distanceSq(m1) < distanceSq(m2)) hi = m2; else lo = m1;
            }
            WorldCollider ball = other;
            ball.capsule = false;
            ball.sphere = true;
            ball.ball = { other.segmentStart + (other.segmentEnd - other.segmentStart) * ((lo + hi) * 0.5f), other.capsuleRadius };
            return SeparateFromCylinder(ball, cylinder, normal, depth);
        }

        if (other.cylinder) {
            const float dx = other.cylinderCenter.x - c.x, dz = other.cylinderCenter.z - c.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            const float horizontal = radius + other.cylinderRadius - d;
            const float oMin = other.cylinderCenter.y - other.cylinderHalfHeight;
            const float oMax = other.cylinderCenter.y + other.cylinderHalfHeight;
            if (horizontal <= 0.0f || (std::min)(yMax, oMax) - (std::max)(yMin, oMin) <= 0.0f) return false;
            const bool up = other.cylinderCenter.y >= c.y;
            return choose(up ? yMax - oMin : oMax - yMin, up, horizontal, radial(dx, dz, d));
        }

        if (other.sphere) {
            const Vector3& p = other.ball.center;
            const float rs = other.ball.radius;
            const float dx = p.x - c.x, dz = p.z - c.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            // 円柱の上で、球の中心に一番近い点
            Vector3 q = p;
            if (d > radius) { q.x = c.x + dx * (radius / d); q.z = c.z + dz * (radius / d); }
            q.y = (std::clamp)(p.y, yMin, yMax);
            const Vector3 offset = p - q;
            const float distance = Vector3::Length(offset);
            if (distance > 1e-5f) {
                depth = rs - distance;
                normal = offset / distance;
                return depth > 0.0f;
            }
            // 中心が円柱の中
            const float top = yMax - p.y, bottom = p.y - yMin;
            return choose((std::min)(top, bottom) + rs, top <= bottom, radius - d + rs, radial(dx, dz, d));
        }

        // 箱
        const CollisionShapes::AABB& box = other.aabb;
        if ((std::min)(yMax, box.max.y) - (std::max)(yMin, box.min.y) <= 0.0f) return false;
        const float qx = (std::clamp)(c.x, box.min.x, box.max.x);
        const float qz = (std::clamp)(c.z, box.min.z, box.max.z);
        const float dx = qx - c.x, dz = qz - c.z;
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d >= radius) return false;
        float horizontal = 0.0f;
        Vector3 sideNormal{ 1.0f, 0.0f, 0.0f };
        if (d > 1e-5f) {
            horizontal = radius - d;
            sideNormal = radial(dx, dz, d);
        } else {
            // 円の中心が箱の中 : 箱を ±X / ±Z の一番近い向きへ、円から抜けるまで動かす
            const float candidates[4] = { c.x + radius - box.min.x, box.max.x - (c.x - radius),
                                          c.z + radius - box.min.z, box.max.z - (c.z - radius) };
            const Vector3 normals[4] = { { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } };
            int best = 0;
            for (int i = 1; i < 4; ++i) if (candidates[i] < candidates[best]) best = i;
            horizontal = candidates[best];
            sideNormal = normals[best];
        }
        const bool up = (box.min.y + box.max.y) * 0.5f >= c.y;
        return choose(up ? yMax - box.min.y : box.max.y - yMin, up, horizontal, sideNormal);
    }

    bool SceneObjectManager::Overlap(const WorldCollider& a, const WorldCollider& b) {
        if (a.cylinder || b.cylinder) {
            Vector3 normal;
            float depth = 0.0f;
            return b.cylinder ? SeparateFromCylinder(a, b, normal, depth) : SeparateFromCylinder(b, a, normal, depth);
        }
        if (a.capsule || b.capsule) {
            WorldCollider ra, rb;
            ReduceCapsules(a, b, ra, rb);
            return Overlap(ra, rb);
        }
        if (a.sphere && b.sphere) return Collision::IsCollision(a.ball, b.ball);
        if (a.sphere) return Collision::IsCollision(b.aabb, a.ball);
        if (b.sphere) return Collision::IsCollision(a.aabb, b.ball);
        return Collision::IsCollision(a.aabb, b.aabb);
    }

    CollisionShapes::AABB SceneObjectManager::GetBounds(const WorldCollider& collider) {
        if (collider.cylinder) return collider.aabb;    // 外接する箱 (MakeWorldCollider で作ってある)
        if (collider.capsule) {
            const Vector3 r{ collider.capsuleRadius, collider.capsuleRadius, collider.capsuleRadius };
            const Vector3& p = collider.segmentStart;
            const Vector3& q = collider.segmentEnd;
            const Vector3 mn{ (std::min)(p.x, q.x), (std::min)(p.y, q.y), (std::min)(p.z, q.z) };
            const Vector3 mx{ (std::max)(p.x, q.x), (std::max)(p.y, q.y), (std::max)(p.z, q.z) };
            return { mn - r, mx + r };
        }
        if (!collider.sphere) return collider.aabb;
        const Vector3 radius{ collider.ball.radius, collider.ball.radius, collider.ball.radius };
        return { collider.ball.center - radius, collider.ball.center + radius };
    }

    void SceneObjectManager::SeparateSphereFromBox(const CollisionShapes::Sphere& ball, const CollisionShapes::AABB& box, Vector3& normal, float& depth) {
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

    bool SceneObjectManager::GetSeparation(const WorldCollider& a, const WorldCollider& b, Vector3& normal, float& depth) {
        if (!Overlap(a, b)) return false;

        // 円柱が絡む組 (normal は b → a の向き)
        if (b.cylinder) return SeparateFromCylinder(a, b, normal, depth);
        if (a.cylinder) {
            if (!SeparateFromCylinder(b, a, normal, depth)) return false;
            normal = -normal;
            return true;
        }

        // カプセルは、相手に一番近い位置の球として押し出す
        if (a.capsule || b.capsule) {
            WorldCollider ra, rb;
            ReduceCapsules(a, b, ra, rb);
            return GetSeparation(ra, rb, normal, depth);
        }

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

    float SceneObjectManager::PushShare(const RigidbodyComponent* self, const RigidbodyComponent* other) {
        if (!self) return 0.0f;
        if (!self->IsKinematic()) return 1.0f / self->GetMass();
        return other ? 0.0f : 1.0f;
    }

    void SceneObjectManager::MoveSolid(SolidBody& solid, const Vector3& delta) {
        GameObject object(playData_, solid.id);
        object.SetWorldPosition(object.GetWorldPosition() + delta);
        for (auto& c : solid.colliders) {
            c.aabb.min += delta; c.aabb.max += delta;
            c.ball.center += delta;
            c.segmentStart += delta;
            c.segmentEnd += delta;
            c.cylinderCenter += delta;
        }
        solid.bounds.min += delta;
        solid.bounds.max += delta;
    }

    // ============================================================
    // 当たり判定の表示
    //   実際の判定に使っているワールド形状 (MakeWorldCollider の結果) をそのまま描く。
    //   回転したオブジェクトの AABB は、判定と同じく「回転後の箱を囲む軸に沿った箱」になる
    // ============================================================
    // ============================================================
    // ポイントライト
    // ============================================================
    namespace {
        // オブジェクトの PointLight を順に呼び出す (Play 中は実行中のコンポーネントの値、編集中はシーンデータの値)
        template <class Fn>
        void ForEachPointLight(const SceneData& data, bool playing, IEventSink* events, Fn&& fn) {
            for (const auto& o : data.objects) {
                if (!data.IsActiveInHierarchy(o)) continue;
                int nth = 0;
                const std::vector<Component*>* runtime = (playing && events) ? events->GetComponents(o.id) : nullptr;
                for (const ComponentData& cd : o.components) {
                    if (cd.type != "PointLight") continue;
                    PointLightSettings settings;
                    const PointLightComponent* comp = nullptr;
                    if (runtime) {
                        int count = 0;
                        for (Component* c : *runtime) {
                            if (auto* p = dynamic_cast<PointLightComponent*>(c)) { if (count++ == nth) { comp = p; break; } }
                        }
                    }
                    settings = comp ? comp->Settings() : ReadPointLightSettings(cd.params);
                    ++nth;
                    if (!settings.enabled) continue;
                    const Vector3 position = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, ComputeWorldMatrix(data, o));
                    fn(o, settings, position);
                }
            }
        }
    }

    void SceneObjectManager::ApplyPointLights(Light& light) {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data) return;
        int count = 0;
        ForEachPointLight(*data, playing_, this, [&](const SceneObjectData&, const PointLightSettings& s, const Vector3& position) {
            if (count >= Light::kMaxPointLights) return;
            PointLight p;
            p.color = s.color;
            p.position = position;
            p.intensity = s.intensity;
            p.radius = s.radius;
            p.decay = s.decay;
            p.attenuation = s.attenuation == "InverseSquare" ? PointLightAttenuation::kInverseSquare : PointLightAttenuation::kRadius;
            light.SetPointLight(count++, p);
        });
        light.SetPointLightCount(count);
    }

    void SceneObjectManager::DrawPointLightGizmos() {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        int count = 0;
        ForEachPointLight(*syncedData_, false, nullptr, [&](const SceneObjectData& o, const PointLightSettings& s, const Vector3& position) {
            const bool used = count++ < Light::kMaxPointLights;   // 5 個目以降は使われない (灰色で出す)
            const Vector4 color = used ? Vector4{ s.color.x, s.color.y, s.color.z, 1.0f } : Vector4{ 0.5f, 0.5f, 0.5f, 1.0f };
            // 位置の印 (小さい球と、3 軸の十字)
            lines->AddSphere(position, 0.12f, color, 2.0f, 12);
            const float k = 0.25f;
            lines->AddLine(position - Vector3{ k, 0.0f, 0.0f }, position + Vector3{ k, 0.0f, 0.0f }, color, 2.0f);
            lines->AddLine(position - Vector3{ 0.0f, k, 0.0f }, position + Vector3{ 0.0f, k, 0.0f }, color, 2.0f);
            lines->AddLine(position - Vector3{ 0.0f, 0.0f, k }, position + Vector3{ 0.0f, 0.0f, k }, color, 2.0f);
            // 届く範囲 (Radius のときだけ。選択中は濃く)
            if (s.attenuation != "InverseSquare") {
                const bool selected = o.id == editorFocus_;
                const Vector4 rangeColor{ color.x, color.y, color.z, selected ? 0.9f : 0.35f };
                lines->AddSphere(position, s.radius, rangeColor, selected ? 2.0f : 1.0f, 32);
            }
        });
    }

    // ============================================================
    // スポットライト
    // ============================================================
    namespace {
        // オブジェクトの SpotLight を順に呼び出す。position / direction はワールド
        template <class Fn>
        void ForEachSpotLight(const SceneData& data, bool playing, IEventSink* events, Fn&& fn) {
            for (const auto& o : data.objects) {
                if (!data.IsActiveInHierarchy(o)) continue;
                int nth = 0;
                const std::vector<Component*>* runtime = (playing && events) ? events->GetComponents(o.id) : nullptr;
                for (const ComponentData& cd : o.components) {
                    if (cd.type != "SpotLight") continue;
                    const SpotLightComponent* comp = nullptr;
                    if (runtime) {
                        int count = 0;
                        for (Component* c : *runtime) {
                            if (auto* p = dynamic_cast<SpotLightComponent*>(c)) { if (count++ == nth) { comp = p; break; } }
                        }
                    }
                    const SpotLightSettings settings = comp ? comp->Settings() : ReadSpotLightSettings(cd.params);
                    ++nth;
                    if (!settings.enabled) continue;
                    const Matrix4x4 world = ComputeWorldMatrix(data, o);
                    const Vector3 position = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);
                    Vector3 direction = Matrix4x4::TransformNormal(settings.direction, world);
                    if (Vector3::Length(direction) <= 1e-5f) direction = { 0.0f, -1.0f, 0.0f };
                    direction = Vector3::Normalize(direction);
                    fn(o, settings, position, direction);
                }
            }
        }
    }

    void SceneObjectManager::ApplySpotLights(Light& light) {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data) return;
        int count = 0;
        ForEachSpotLight(*data, playing_, this, [&](const SceneObjectData&, const SpotLightSettings& s, const Vector3& position, const Vector3& direction) {
            if (count >= Light::kMaxSpotLights) return;
            SpotLight spot;
            spot.color = s.color;
            spot.position = position;
            spot.intensity = s.intensity;
            spot.direction = direction;
            spot.distance = s.distance;
            spot.decay = s.decay;
            spot.angle = s.angle;
            spot.falloffStart = s.falloffStart;
            light.SetSpotLight(count++, spot);
        });
        light.SetSpotLightCount(count);
    }

    // ============================================================
    // ポイントライト・スポットライトの影
    //   ライトの番号は ApplyPointLights / ApplySpotLights と同じ数え方 (有効なライトを上から順に)
    // ============================================================
    void SceneObjectManager::GetLocalShadowRequests(const SceneData& data, bool& spot, bool& point) {
        spot = point = false;
        int pointCount = 0, spotCount = 0;
        ForEachPointLight(data, playing_, this, [&](const SceneObjectData&, const PointLightSettings& s, const Vector3&) {
            if (pointCount++ < ShadowMap::kMaxLocalShadows && s.shadows) point = true;
        });
        ForEachSpotLight(data, playing_, this, [&](const SceneObjectData&, const SpotLightSettings& s, const Vector3&, const Vector3&) {
            if (spotCount++ < ShadowMap::kMaxLocalShadows && s.shadows) spot = true;
        });
    }

    void SceneObjectManager::DrawLocalShadowCasters() {
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data) return;
        ShadowMap& shadowMap = ShadowMap::Get();
        bool begun = false;
        auto begin = [&]() { if (!begun) { shadowMap.BeginLocalPasses(); begun = true; } };

        int pointCount = 0;
        ForEachPointLight(*data, playing_, this, [&](const SceneObjectData&, const PointLightSettings& s, const Vector3& position) {
            const int index = pointCount++;
            if (index >= ShadowMap::kMaxLocalShadows || index >= Light::kMaxPointLights || !s.shadows) return;
            begin();
            for (int face = 0; face < 6; ++face) {
                const D3D12_GPU_VIRTUAL_ADDRESS viewProjection = shadowMap.BeginPointFacePass(index, face, position, s.radius);
                if (viewProjection != 0) DrawCasterObjects(viewProjection, &position, s.radius);
            }
        });
        int spotCount = 0;
        ForEachSpotLight(*data, playing_, this, [&](const SceneObjectData&, const SpotLightSettings& s, const Vector3& position, const Vector3& direction) {
            const int index = spotCount++;
            if (index >= ShadowMap::kMaxLocalShadows || index >= Light::kMaxSpotLights || !s.shadows) return;
            begin();
            const D3D12_GPU_VIRTUAL_ADDRESS viewProjection = shadowMap.BeginSpotPass(index, position, direction, s.angle, s.distance);
            if (viewProjection != 0) DrawCasterObjects(viewProjection, &position, s.distance);
        });
        if (begun) shadowMap.EndLocalPasses();
    }

    void SceneObjectManager::DrawSpotLightGizmos() {
        if (!syncedData_) return;
        LineRenderer* lines = LineRenderer::GetInstance();
        int count = 0;
        ForEachSpotLight(*syncedData_, false, nullptr, [&](const SceneObjectData& o, const SpotLightSettings& s, const Vector3& position, const Vector3& direction) {
            const bool used = count++ < Light::kMaxSpotLights;   // 5 個目以降は使われない (灰色)
            const bool selected = o.id == editorFocus_;
            const Vector4 color = used ? Vector4{ s.color.x, s.color.y, s.color.z, 1.0f } : Vector4{ 0.5f, 0.5f, 0.5f, 1.0f };
            const Vector4 faint{ color.x, color.y, color.z, selected ? 0.9f : 0.4f };

            // 向きに垂直な 2 本の軸
            const Vector3 helper = std::fabs(direction.y) < 0.95f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
            const Vector3 u = Vector3::Normalize(Vector3::Cross(direction, helper));
            const Vector3 v = Vector3::Cross(u, direction);
            constexpr float kDegToRad = 3.14159265f / 180.0f;

            // 光源の印と向き
            lines->AddSphere(position, 0.1f, color, 2.0f, 12);
            lines->AddLine(position, position + direction * s.distance, faint, selected ? 2.0f : 1.0f);

            // 外側の円錐 (angle) : 届く距離の位置の円と、4 本の母線
            const float outerRadius = s.distance * std::tan(s.angle * kDegToRad);
            const Vector3 end = position + direction * s.distance;
            lines->AddCircle(end, u, v, outerRadius, faint, selected ? 2.0f : 1.0f);
            for (int i = 0; i < 4; ++i) {
                const float a = i * 1.5707963f;
                const Vector3 rim = end + (u * std::cos(a) + v * std::sin(a)) * outerRadius;
                lines->AddLine(position, rim, faint, selected ? 2.0f : 1.0f);
            }
            // 内側 (falloffStart) : 選択中だけ
            if (selected) {
                const float innerRadius = s.distance * std::tan(s.falloffStart * kDegToRad);
                lines->AddCircle(end, u, v, innerRadius, Vector4{ color.x, color.y, color.z, 0.5f }, 1.0f);
            }
        });
    }

    void SceneObjectManager::DrawColliderGizmos() {
        if (gColliderGizmoMode == ColliderGizmoMode::Off) return;
        const SceneData* data = (playing_ && playData_) ? playData_ : syncedData_;
        if (!data) return;

        LineRenderer* lines = LineRenderer::GetInstance();
        for (const auto& o : data->objects) {
            if (playing_ && !data->IsActiveInHierarchy(o)) continue;
            // 関節の中心 (選択中、または All のとき)
            if (o.joint.active && (gColliderGizmoMode == ColliderGizmoMode::All || (!playing_ && o.id == editorFocus_))) {
                const Vector3 anchor = Matrix4x4::Transform(o.joint.anchor, ComputeWorldMatrix(*data, o));
                lines->AddSphere(anchor, 0.06f, Vector4{ 1.0f, 0.9f, 0.2f, 1.0f }, gColliderGizmoThickness, 16);
            }
            if (o.colliders.empty()) continue;

            const bool playerAttack = o.tag == "PlayerAttack";
            const bool bossAttack = o.tag == "BossAttack";
            const bool selected = !playing_ && o.id == editorFocus_;
            if (gColliderGizmoMode == ColliderGizmoMode::AttackAndSelected && !playerAttack && !bossAttack && !selected) continue;

            const Matrix4x4 world = ComputeWorldMatrix(*data, o);
            const float thickness = selected ? gColliderGizmoThickness + 2.0f : gColliderGizmoThickness;
            for (const ColliderData& c : o.colliders) {
                Vector4 color = c.isTrigger ? kGizmoTrigger : kGizmoSolid;
                if (playerAttack) color = kGizmoPlayerAttack;
                else if (bossAttack) color = kGizmoBossAttack;

                const WorldCollider wc = MakeWorldCollider(c, world);
                if (wc.cylinder) {
                    // 上下の円と、縦の線 4 本
                    const Vector3 up{ 0.0f, wc.cylinderHalfHeight, 0.0f };
                    const Vector3 axisX{ 1.0f, 0.0f, 0.0f }, axisZ{ 0.0f, 0.0f, 1.0f };
                    lines->AddCircle(wc.cylinderCenter + up, axisX, axisZ, wc.cylinderRadius, color, thickness, 48);
                    lines->AddCircle(wc.cylinderCenter - up, axisX, axisZ, wc.cylinderRadius, color, thickness, 48);
                    for (const Vector3& side : { axisX, axisZ, -axisX, -axisZ }) {
                        const Vector3 p = wc.cylinderCenter + side * wc.cylinderRadius;
                        lines->AddLine(p - up, p + up, color, thickness);
                    }
                } else if (wc.capsule) lines->AddCapsule(wc.segmentStart, wc.segmentEnd, wc.capsuleRadius, color, thickness);
                else if (wc.sphere) lines->AddSphere(wc.ball.center, wc.ball.radius, color, thickness);
                else lines->AddBox(wc.aabb.min, wc.aabb.max, color, thickness);
            }
        }
    }

    void SceneObjectManager::ResolveRigidbodyCollisions() {
        if (!playData_) return;

        // ワールド形状は最初に1回だけ作り、押し出した分だけずらして使い回す。
        // 子のコライダー (関節でつないだ足・腕など) は、一番近い親の Rigidbody の体の一部としてまとめる。
        //   → 足が床に着けば体ごと押し上げられ、体だけ落ちることも、自分の足とぶつかることも無い
        std::vector<SolidBody> solids;
        std::unordered_map<uint32_t, size_t> solidIndex;     // 体の持ち主の id → solids の添字
        bool anyBody = false;
        for (const auto& o : playData_->objects) {
            if (o.colliders.empty() || !playData_->IsActiveInHierarchy(o)) continue;
            const uint32_t owner = RigidbodyOwner(o.id);
            const uint32_t key = owner != 0 ? owner : o.id;  // Rigidbody の無い物 (地形) は、今まで通り 1 つずつ
            auto [found, inserted] = solidIndex.try_emplace(key, solids.size());
            if (inserted) {
                SolidBody solid;
                solid.id = key;
                solid.body = owner != 0 ? GetComponent<RigidbodyComponent>(owner) : nullptr;
                solids.push_back(std::move(solid));
            }
            SolidBody& solid = solids[found->second];
            const Matrix4x4 world = ComputeWorldMatrix(*playData_, o);
            for (const ColliderData& c : o.colliders) {
                if (c.isTrigger) continue;
                solid.colliders.push_back(MakeWorldCollider(c, world));
            }
        }
        solids.erase(std::remove_if(solids.begin(), solids.end(),
            [](const SolidBody& s) { return s.colliders.empty(); }), solids.end());
        for (SolidBody& solid : solids) {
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
            anyBody |= solid.body != nullptr;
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
                    // 離れている組を先に外す (安い判定から)。親子の Rigidbody 同士 (同じ体の部品) は押し合わない
                    if (!Collision::IsCollision(a.bounds, b.bounds)) continue;
                    if (playData_->IsDescendant(a.id, b.id) || playData_->IsDescendant(b.id, a.id)) continue;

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

    void SceneObjectManager::UpdateTriggers() {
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
            e.bounds = GetBounds(e.colliders.front());
            for (const auto& c : e.colliders) {
                const auto b = GetBounds(c);
                e.bounds.min.x = (std::min)(e.bounds.min.x, b.min.x);
                e.bounds.min.y = (std::min)(e.bounds.min.y, b.min.y);
                e.bounds.min.z = (std::min)(e.bounds.min.z, b.min.z);
                e.bounds.max.x = (std::max)(e.bounds.max.x, b.max.x);
                e.bounds.max.y = (std::max)(e.bounds.max.y, b.max.y);
                e.bounds.max.z = (std::max)(e.bounds.max.z, b.max.z);
            }
            entries.push_back(std::move(e));
        }

        // 重なっているオブジェクトの組(小さい id が first)。Trigger と
        // 通常衝突を別々に追い、既存の OnTriggerEnter/Exit を維持する。
        std::set<std::pair<uint32_t, uint32_t>> nowTriggers, nowCollisions;
        std::unordered_map<uint32_t, uint32_t> owners;      // オブジェクト id → 体の持ち主 (Rigidbody)
        for (const auto& e : entries) owners[e.id] = RigidbodyOwner(e.id);
        for (size_t i = 0; i < entries.size(); ++i) {
            for (size_t j = i + 1; j < entries.size(); ++j) {
                const ColliderEntry& a = entries[i];
                const ColliderEntry& b = entries[j];
                if (!Collision::IsCollision(a.bounds, b.bounds)) continue;     // 全体を囲む箱が離れていれば、どのコライダーも重ならない
                // 同じ体の部品同士 (胴と足など) は、ぶつかっても OnCollision を出さない (トリガーは今まで通り)
                const bool sameBody = owners[a.id] != 0 && owners[a.id] == owners[b.id];
                bool triggerHit = false, collisionHit = false;
                for (const auto& ca : a.colliders) {
                    for (const auto& cb : b.colliders) {
                        if (!Overlap(ca, cb)) continue;
                        if (ca.trigger || cb.trigger) triggerHit = true;
                        else if (!sameBody) collisionHit = true;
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

    void SceneObjectManager::DispatchTrigger(uint32_t idA, uint32_t idB, bool enter) {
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

    void SceneObjectManager::DispatchCollision(uint32_t idA, uint32_t idB, bool enter) {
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

    bool SceneObjectManager::UIContains(const UIElement& e, const Vector2& point) {
        // 部品の向きに合わせて回した座標で、四角の中かを調べる
        const float dx = point.x - e.center.x, dy = point.y - e.center.y;
        const float c = std::cos(-e.rotation), s = std::sin(-e.rotation);
        const float lx = dx * c - dy * s, ly = dx * s + dy * c;
        return std::fabs(lx) <= e.size.x * 0.5f && std::fabs(ly) <= e.size.y * 0.5f;
    }

    void SceneObjectManager::SyncUI(const SceneData& data) {
        uiElements_.clear();
        uiGlyphDraws_.clear();
        uiNeonDraws_.clear();

        // ゲージを滑らかに動かすための経過時間(実時間。Play していなくても進む)
        const double now = UITime();
        uiGaugeDeltaTime_ = uiGaugeLastTime_ < 0.0 ? 0.0f : static_cast<float>((std::clamp)(now - uiGaugeLastTime_, 0.0, 0.1));
        uiGaugeLastTime_ = now;
        uiPressDelta_ = uiPressTime_ < 0.0 ? 0.0f : static_cast<float>((std::min)((std::max)(now - uiPressTime_, 0.0), 0.1));
        uiPressTime_ = now;

        for (auto& grave : uiGraveyard_) --grave.framesLeft;
        for (auto& grave : uiGraveyard_) {
            if (grave.framesLeft <= 0) UIPlatform::ReleaseTexture(grave.texture);
        }
        uiGraveyard_.erase(std::remove_if(uiGraveyard_.begin(), uiGraveyard_.end(),
            [](const UIGrave& g) { return g.framesLeft <= 0; }), uiGraveyard_.end());

        // UI の中の 3D の印は毎回付け直す (UI の外へ移したら、普通の 3D に戻る)
        for (auto& [id, inst] : instances_) if (inst) inst->inUI = false;

        // UI が1つも無いシーンでは何もしない
        bool anyUI = !uiVisuals_.empty() || !uiTexts_.empty();
        for (size_t i = 0; i < data.objects.size() && !anyUI; ++i) {
            for (const auto& c : data.objects[i].components) {
                if (c.type == "UIImage" || c.type == "UIText" || c.type == "UIInputPrompt" || c.type == "UICanvas") { anyUI = true; break; }
            }
        }
        if (!anyUI) return;
        // 1 フレームの間は同じ UI カメラ (定数バッファ) を使う
        if (uiCamera_) { uiCamera_->UpdateMatrix(); uiCamera_->TransferMatrix(); }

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
            RetireUI(nullptr, it->second.outlineHandle);
            it = uiTexts_.erase(it);
        }
        for (auto it = uiGlyphSprites_.begin(); it != uiGlyphSprites_.end();) {
            if (alive.count(it->first)) { ++it; continue; }
            for (auto& sprite : it->second) RetireUI(std::move(sprite), UIPlatform::kInvalidTexture);
            it = uiGlyphSprites_.erase(it);
        }
    }

    double SceneObjectManager::UITime() {
        static const auto start = std::chrono::steady_clock::now();
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }

    namespace {
        // 0～1 を、少し行き過ぎてから戻る形にする (ぽんと飛び出す動き用)
        float EaseOutBack(float t) {
            constexpr float c1 = 1.70158f, c3 = c1 + 1.0f;
            const float u = t - 1.0f;
            return 1.0f + c3 * u * u * u + c1 * u * u;
        }

        // 色相 (0～1) → RGB
        Vector4 HueToColor(float hue) {
            hue -= std::floor(hue);
            const float h = hue * 6.0f;
            const float x = 1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f);
            if (h < 1.0f) return { 1.0f, x, 0.0f, 1.0f };
            if (h < 2.0f) return { x, 1.0f, 0.0f, 1.0f };
            if (h < 3.0f) return { 0.0f, 1.0f, x, 1.0f };
            if (h < 4.0f) return { 0.0f, x, 1.0f, 1.0f };
            if (h < 5.0f) return { x, 0.0f, 1.0f, 1.0f };
            return { 1.0f, 0.0f, x, 1.0f };
        }

        // 文字番号と時間の区切りから、-1～1 の乱数 (Shake 用。同じ区切りの間は同じ値)
        float HashSigned(int index, int step, int salt) {
            uint32_t h = static_cast<uint32_t>(index) * 73856093u ^ static_cast<uint32_t>(step) * 19349663u ^ static_cast<uint32_t>(salt) * 83492791u;
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            return static_cast<float>(h & 0xFFFF) / 32767.5f - 1.0f;
        }
    }

    void SceneObjectManager::PushTextGlyphs(UIElement& element, const UITextComponent& text, const UITextTexture& cache) {
        using Appear = UITextComponent::Appear;
        using Motion = UITextComponent::Motion;
        constexpr float kTwoPi = 6.28318530718f;
        constexpr float kFadeTime = 0.3f;     // FadeIn で 1 文字が出きるまでの秒数
        constexpr float kPopTime = 0.25f;     // PopIn で 1 文字が出きるまでの秒数

        const Appear appear = text.GetAppear();
        const Motion motion = text.GetMotion();
        const float interval = text.GetAppearInterval();
        const float speed = text.GetMotionSpeed();
        const float strength = text.GetMotionStrength();
        const double now = UITime();

        // 出方の経過時間。エディタ (Play していない) と appearLoop では、最後まで出たら 1 秒待って繰り返す
        float elapsed = static_cast<float>(now - cache.startTime);
        if (appear != Appear::None && !cache.glyphs.empty() && (!playing_ || text.IsAppearLoop())) {
            const float tail = appear == Appear::FadeIn ? kFadeTime : (appear == Appear::PopIn ? kPopTime : 0.0f);
            const float cycle = static_cast<float>(cache.glyphs.back().index + 1) * interval + tail + 1.0f;
            elapsed = std::fmod(elapsed, cycle);
        }
        const float time = static_cast<float>(now) * speed;

        const float c = std::cos(element.rotation), s = std::sin(element.rotation);
        const Vector2 half{ cache.width * 0.5f, cache.height * 0.5f };
        element.glyphStart = uiGlyphDraws_.size();
        for (const UIPlatform::TextGlyph& glyph : cache.glyphs) {
            const float local = elapsed - static_cast<float>(glyph.index) * interval;   // この文字が出始めてからの秒数
            float alpha = 1.0f, scale = 1.0f, rotation = 0.0f;
            Vector2 offset{ 0.0f, 0.0f };
            Vector4 color = text.GetDrawColor();

            // ---- 出方 ----
            if (appear == Appear::Typewriter) {
                if (local < 0.0f) continue;
            } else if (appear == Appear::FadeIn) {
                alpha = (std::clamp)(local / kFadeTime, 0.0f, 1.0f);
                if (alpha <= 0.0f) continue;
                offset.y += (1.0f - alpha) * 8.0f;   // 少し下から
            } else if (appear == Appear::PopIn) {
                const float p = (std::clamp)(local / kPopTime, 0.0f, 1.0f);
                if (p <= 0.0f) continue;
                scale *= (std::max)(EaseOutBack(p), 0.0f);
                alpha = (std::min)(1.0f, p * 2.0f);
            }

            // ---- 動き ----
            const float phase = static_cast<float>(glyph.index) * 0.45f;
            switch (motion) {
            case Motion::Wave:   offset.y += std::sin(time * kTwoPi - phase) * strength; break;
            case Motion::Shake: {
                const int step = static_cast<int>(now * 30.0 * (std::max)(speed, 0.01f));   // 1 秒に 30 回揺れ先を変える
                offset.x += HashSigned(glyph.index, step, 1) * strength * 0.5f;
                offset.y += HashSigned(glyph.index, step, 2) * strength * 0.5f;
                break;
            }
            case Motion::Bounce: offset.y -= std::fabs(std::sin(time * kTwoPi * 0.5f - phase)) * strength; break;
            case Motion::Pulse:  scale *= 1.0f + std::sin(time * kTwoPi - phase) * strength * 0.02f; break;
            case Motion::Swing:  rotation += std::sin(time * kTwoPi - phase) * strength * 0.03f; break;
            case Motion::Rainbow: {
                const Vector4 hue = HueToColor(time * 0.25f + static_cast<float>(glyph.index) * 0.06f * (std::max)(strength, 0.0f) * 0.1f);
                color = Vector4{ color.x * hue.x, color.y * hue.y, color.z * hue.z, color.w };
                break;
            }
            default: break;
            }

            color = Vector4{ color.x * glyph.color.x, color.y * glyph.color.y, color.z * glyph.color.z, color.w * glyph.color.w };

            // 文字列の枠の中心から見た、この文字の中心 (+ 動き) → 拡大・回転して画面上へ
            const float lx = (glyph.blockPos.x + glyph.cellSize.x * 0.5f - half.x + offset.x) * element.scale.x;
            const float ly = (glyph.blockPos.y + glyph.cellSize.y * 0.5f - half.y + offset.y) * element.scale.y;
            UIGlyphDraw draw;
            draw.center = Vector2{ element.center.x + lx * c - ly * s, element.center.y + lx * s + ly * c };
            draw.size = Vector2{ glyph.cellSize.x * std::fabs(element.scale.x) * scale, glyph.cellSize.y * std::fabs(element.scale.y) * scale };
            draw.rotation = element.rotation + rotation;
            draw.color = Vector4{ color.x, color.y, color.z, color.w * alpha };
            draw.cellPos = glyph.cellPos;
            draw.cellSize = glyph.cellSize;
            draw.texture = cache.handle;
            draw.fade = alpha;
            uiGlyphDraws_.push_back(draw);
        }
        element.glyphCount = uiGlyphDraws_.size() - element.glyphStart;

        // 文字ごとのスプライト (足りない分だけ作る。頂点バッファを文字ごとに持つ必要があるため)
        auto& sprites = uiGlyphSprites_[UIKey{ element.id, 1 }];
        while (sprites.size() < element.glyphCount) sprites.push_back(Sprite::Create(cache.handle, Vector2{ 0.0f, 0.0f }));
        // 縁取り / 影も、文字ごとに 1 枚ずつ
        if (cache.outlineHandle != UIPlatform::kInvalidTexture) {
            auto& outline = uiGlyphSprites_[UIKey{ element.id, 3 }];
            while (outline.size() < element.glyphCount) outline.push_back(Sprite::Create(cache.handle, Vector2{ 0.0f, 0.0f }));
        }
        if (text.HasShadow()) {
            auto& shadow = uiGlyphSprites_[UIKey{ element.id, 4 }];
            while (shadow.size() < element.glyphCount) shadow.push_back(Sprite::Create(cache.handle, Vector2{ 0.0f, 0.0f }));
        }
    }

    int SceneObjectManager::CanvasOrder(const SceneObjectData& o) {
        for (const auto& c : o.components) {
            if (c.type != "UICanvas") continue;
            const auto it = c.params.find("sortOrder");
            return (it != c.params.end() && it->is_number_integer()) ? it->get<int>() : 0;
        }
        return 0;
    }

    void SceneObjectManager::RetireUI(std::unique_ptr<Sprite> sprite, uint32_t texture) {
        if (!sprite && texture == UIPlatform::kInvalidTexture) return;
        UIGrave grave;
        grave.framesLeft = kGraveFrames;
        grave.sprite = std::move(sprite);
        grave.texture = texture;
        uiGraveyard_.push_back(std::move(grave));
    }

    void SceneObjectManager::PushUIElement(const UIElement& element) {
        // スプライト(頂点バッファなど)は部品ごとに1つ。初めて表示するときに作る
        auto& sprite = uiVisuals_[UIKey{ element.id, element.VisualKind() }];
        if (!sprite) sprite = Sprite::Create(element.texture, Vector2{ 0.0f, 0.0f });
        // 文字の縁取り / 影は、文字と別のスプライトで後ろに描く
        if (element.isText && element.glyphCount == 0) {
            if (element.outlineTexture != UIPlatform::kInvalidTexture) {
                auto& outline = uiVisuals_[UIKey{ element.id, 3 }];
                if (!outline) outline = Sprite::Create(element.texture, Vector2{ 0.0f, 0.0f });
            }
            if (element.shadow) {
                auto& shadow = uiVisuals_[UIKey{ element.id, 4 }];
                if (!shadow) shadow = Sprite::Create(element.texture, Vector2{ 0.0f, 0.0f });
            }
        }
        uiElements_.push_back(element);
    }

    void SceneObjectManager::VisitUI(const SceneData& data, const SceneObjectData& o, const Matrix4x4& parentWorld,
        float parentRotation, const Vector2& parentScale, bool hidden,
        const std::unordered_map<uint32_t, std::vector<const SceneObjectData*>>& children,
        std::set<UIKey>& alive, int depth, bool underUI, const Matrix4x4* parent3D) {
        if (depth > 64) return;

        bool focused = !playing_ && editorFocus_ != 0 &&
            (editorFocus_ == o.id || data.IsDescendant(editorFocus_, o.id));
        float press = 1.0f;
        UIInputPromptComponent prompt;
        if (ReadUIComponent(o, "UIInputPrompt", prompt)) {
            if (!prompt.IsShownNow() && !focused) hidden = true;
            const float target = prompt.IsPressed() ? prompt.GetPressScale() : 1.0f;
            float& current = uiPress_.emplace(o.id, 1.0f).first->second;
            current += (target - current) * (std::min)(1.0f, uiPressDelta_ * 30.0f);
            press = current;
        }

        // 位置は 3D と同じ行列(ローカル × 親)で求める。UI では X / Y と Z 回転だけを使う
        Matrix4x4 local = MakeWorldMatrix(o);
        if (press != 1.0f) local = Matrix4x4::Multiply(Matrix4x4::MakeScaleMatrix(Vector3{press, press, 1.0f}), local);
        const Matrix4x4 world = Matrix4x4::Multiply(local, parentWorld);
        const float rotation = parentRotation + o.GetEulerDegrees().z * kDegToRad;
        const Vector2 scale{ parentScale.x * o.scale.x * press, parentScale.y * o.scale.y * press };
        const Vector3 position = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);

        if (!o.active) {
            // Play 中は、無効なオブジェクトとその子孫は出さない。
            // 編集中も同じだが、エディタで選択中のオブジェクトを含むものだけは見せる
            if (!focused) hidden = true;
        }

        // ---- 画面(UIScreen): 状況に応じて出る UI のまとまり ----
        // ---- UI の中の 3D : 親のどこかに UI があり、自分は UI の部品ではないオブジェクト ----
        //   ・UI の子の 3D (3D のまとまりの一番上) : UI と同じ決め方の位置 (ピクセル) に置く。
        //     z は translate.z (奥ほど小さく見える)。scale 1 = 1 ピクセル。回転は自分の rotate (+ 親の UI の回転)
        //   ・その子の 3D : 普通の 3D と同じく「ローカル × 親」
        //   描く順番は UI と同じヒエラルキー順 (後ろほど手前)。ライトはシーンと同じ物
        bool hasUIComponent = false;
        for (const auto& c : o.components) {
            if (c.type.size() >= 2 && c.type.compare(0, 2, "UI") == 0) { hasUIComponent = true; break; }
        }
        Matrix4x4 world3D = Matrix4x4::MakeIdentity();
        const bool is3D = underUI && !hasUIComponent;
        if (is3D) {
            if (parent3D) {
                world3D = Matrix4x4::Multiply(MakeWorldMatrix(o), *parent3D);
            } else {
                const float scaleZ = (std::fabs(parentScale.x) + std::fabs(parentScale.y)) * 0.5f;
                const Vector3 scale3D{ o.scale.x * parentScale.x * press, o.scale.y * parentScale.y * press, o.scale.z * scaleZ * press };
                // UI の回転は画面で時計回り (y 下向き) なので、y 上向きの UI 空間では逆向き
                world3D = Matrix4x4::Multiply(
                    Matrix4x4::Multiply(Quaternion::MakeAffineMatrix(scale3D, o.rotation, Vector3{ 0.0f, 0.0f, 0.0f }),
                        Matrix4x4::MakeRotateZMatrix(-parentRotation)),
                    Matrix4x4::MakeTranslateMatrix(Vector3{ position.x, -position.y, o.translate.z }));
            }
            auto found = instances_.find(o.id);
            if (found != instances_.end() && found->second) {
                Instance& inst = *found->second;
                inst.inUI = true;
                if (!inst.uiWt) {
                    inst.uiWt = std::make_unique<WorldTransform>();
                    inst.uiWt->Initialize();
                }
                inst.uiWt->SetWorldMatrix(world3D);
                if (!hidden && inst.model) {
                    // 画面に映った範囲 (モデルの箱の 8 つの角を映した物)。エディタで選ぶとき用
                    const Vector3& lo = inst.model->GetBoundsMin();
                    const Vector3& hi = inst.model->GetBoundsMax();
                    Vector2 minP{ 1e30f, 1e30f }, maxP{ -1e30f, -1e30f };
                    bool any = false;
                    for (int corner = 0; corner < 8; ++corner) {
                        const Vector3 p{ (corner & 1) ? hi.x : lo.x, (corner & 2) ? hi.y : lo.y, (corner & 4) ? hi.z : lo.z };
                        Vector2 s;
                        if (!ProjectUI3D(Matrix4x4::Transform(p, world3D), s)) continue;
                        minP.x = (std::min)(minP.x, s.x); minP.y = (std::min)(minP.y, s.y);
                        maxP.x = (std::max)(maxP.x, s.x); maxP.y = (std::max)(maxP.y, s.y);
                        any = true;
                    }
                    UIElement element;
                    element.id = o.id;
                    element.model3D = true;
                    if (any) {
                        element.center = Vector2{ (minP.x + maxP.x) * 0.5f, (minP.y + maxP.y) * 0.5f };
                        element.size = Vector2{ maxP.x - minP.x, maxP.y - minP.y };
                    } else {
                        element.center = Vector2{ position.x, position.y };
                    }
                    uiElements_.push_back(element);
                }
            }
        }

        UIScreenComponent screen;
        const bool isScreen = ReadUIComponent(o, "UIScreen", screen);
        if (isScreen) {
            alive.insert(UIKey{ o.id, 2 });
            // 編集中: 開始時に閉じている画面は、Screens で「見る」にしたときか、中の物を選んでいるときだけ見せる
            if (!playing_ && !screen.IsStartOpen()) {
                const bool previewed = std::find(editorScreenPreview_.begin(), editorScreenPreview_.end(), o.id) != editorScreenPreview_.end();
                const bool focused = editorFocus_ != 0 && (editorFocus_ == o.id || data.IsDescendant(editorFocus_, o.id));
                if (!previewed && !focused) hidden = true;
            }
            // 後ろを暗くする色(画面全体)。この画面の部品より奥に描く
            const Vector4& backdrop = screen.GetBackdrop();
            uint32_t white = UIPlatform::kInvalidTexture;
            float whiteW = 0.0f, whiteH = 0.0f;
            if (!hidden && backdrop.w > 0.0f && UIPlatform::LoadTexture(UIPlatform::kWhiteTexturePath, white, whiteW, whiteH)) {
                UIElement element;
                element.id = o.id;
                element.isBackdrop = true;
                element.center = Vector2{ UIPlatform::kReferenceWidth * 0.5f, UIPlatform::kReferenceHeight * 0.5f };
                element.size = Vector2{ UIPlatform::kReferenceWidth, UIPlatform::kReferenceHeight };
                element.color = backdrop;
                element.texture = white;
                PushUIElement(element);
            }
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
                element.raycastTarget = image.IsRaycastTarget();
                // ゲージなら、表示する割合と向き(描くときに画像を切り取る)
                UIGaugeComponent gauge;
                if (ReadUIComponent(o, "UIGauge", gauge)) {
                    const float target = (std::clamp)(gauge.GetFill(), 0.0f, 1.0f);
                    // 表示は smoothSpeed(1 秒あたりの割合)で今の値へ近づける。0 ならすぐ合わせる
                    auto found = uiGaugeFills_.find(o.id);
                    float shown = target;
                    if (found != uiGaugeFills_.end() && gauge.GetSmoothSpeed() > 0.0f) {
                        const float step = gauge.GetSmoothSpeed() * uiGaugeDeltaTime_;
                        shown = found->second < target ? (std::min)(target, found->second + step)
                                                       : (std::max)(target, found->second - step);
                    }
                    uiGaugeFills_[o.id] = shown;
                    element.fill = shown;
                    element.fillDirection = gauge.GetDirectionIndex();
                }
                PushUIElement(element);
            }
        }

        UINeonLineComponent neon;
        if (ReadUIComponent(o, "UINeonLine", neon) && !hidden) {
            // 光る線 (心電図など) : 状態 (拍の記録) はオブジェクトごとにここで持つ
            UINeonLine::DrawParams params;
            neon.BuildDrawParams(uiNeonStates_[o.id], uiGaugeDeltaTime_, Vector2{ position.x, position.y }, scale, params);
            UIElement element;
            element.id = o.id;
            element.center = Vector2{ position.x, position.y };
            element.size = params.size;
            element.neonIndex = static_cast<int>(uiNeonDraws_.size());
            uiNeonDraws_.push_back(std::move(params));
            uiElements_.push_back(element);
        }

        UITextComponent text;
        if (ReadUIComponent(o, "UIText", text)) {
            const std::string displayText = text.GetDisplayText();
            const UIKey key{ o.id, 1 };
            alive.insert(key);
            alive.insert(UIKey{ o.id, 3 });     // 縁取り
            alive.insert(UIKey{ o.id, 4 });     // 影
            if (!hidden) {
                // 文字の作り方が変わった (文字画像モードの切り替え・書き出したゲームで文字画像を読んだ) ら、全部作り直す
                static uint32_t textGeneration = 0;
                if (textGeneration != UIPlatform::GetTextGeneration()) {
                    textGeneration = UIPlatform::GetTextGeneration();
                    for (auto& entry : uiTexts_) entry.second.attempted = false;
                }
                UITextTexture& cache = uiTexts_[key];
                const int pixelSize = static_cast<int>(std::lround(text.GetFontSize()));
                // フォントファイルが指定されていれば、それを登録したフォント名で描く (読めなければ font の名前)
                std::string fontName = UIPlatform::LoadFontFile(text.GetFontFile());
                if (fontName.empty()) fontName = text.GetFont();
                const bool hasRichColor = displayText.find("<color=#") != std::string::npos;
                const bool perGlyph = text.HasEffect() || hasRichColor || text.GetLetterSpacing() != 0.0f || text.GetLineSpacing() != 0.0f;
                if (!cache.attempted || cache.text != displayText || cache.font != fontName ||
                    cache.pixelSize != pixelSize || cache.bold != text.IsBold() || cache.align != text.GetAlignIndex() ||
                    cache.perGlyph != perGlyph || cache.outline != text.GetOutlinePixels() ||
                    cache.letterSpacing != text.GetLetterSpacing() || cache.lineSpacing != text.GetLineSpacing()) {
                    RetireUI(nullptr, cache.handle);    // 古い方は、GPU が使い終わってから解放する
                    RetireUI(nullptr, cache.outlineHandle);
                    cache = UITextTexture{};
                    cache.attempted = true;
                    cache.text = displayText;
                    cache.font = fontName;
                    cache.pixelSize = pixelSize;
                    cache.letterSpacing = text.GetLetterSpacing();
                    cache.lineSpacing = text.GetLineSpacing();
                    cache.bold = text.IsBold();
                    cache.align = text.GetAlignIndex();
                    cache.perGlyph = perGlyph;
                    cache.outline = text.GetOutlinePixels();
                    cache.startTime = UITime();         // 文字が変わったら、出方のアニメーションを最初から
                    if (perGlyph) {
                        cache.handle = UIPlatform::CreateTextAtlas(cache.text, cache.font, cache.pixelSize,
                            cache.bold, cache.align, cache.glyphs, cache.width, cache.height, cache.outline, cache.outlineHandle,
                            cache.letterSpacing, cache.lineSpacing);
                    } else {
                        cache.handle = UIPlatform::CreateTextTexture(cache.text, cache.font, cache.pixelSize,
                            cache.bold, cache.align, cache.width, cache.height, cache.outline, cache.outlineHandle);
                    }
                }
                if (cache.handle != UIPlatform::kInvalidTexture) {
                    UIElement element;
                    element.id = o.id;
                    element.isText = true;
                    element.center = Vector2{ position.x, position.y };
                    element.scale = scale;
                    element.size = Vector2{ cache.width * std::fabs(scale.x), cache.height * std::fabs(scale.y) };
                    element.rotation = rotation;
                    element.color = text.GetDrawColor();
                    element.texture = cache.handle;
                    element.outlineTexture = cache.outlineHandle;
                    element.outlineColor = text.GetOutlineColor();
                    element.shadow = text.HasShadow();
                    element.shadowColor = text.GetShadowColor();
                    element.shadowOffset = Vector2{ text.GetShadowOffset().x * std::fabs(scale.x), text.GetShadowOffset().y * std::fabs(scale.y) };
                    if (cache.perGlyph) PushTextGlyphs(element, text, cache);
                    PushUIElement(element);
                }
            }
        }

        const auto it = children.find(o.id);
        if (it == children.end()) return;
        for (const SceneObjectData* child : it->second) {
            VisitUI(data, *child, world, rotation, scale, hidden, children, alive, depth + 1,
                underUI || hasUIComponent, is3D ? &world3D : nullptr);
        }
    }

    const SceneObjectManager::UIButtonEntry* SceneObjectManager::FindButtonEntry(const std::vector<UIButtonEntry>& entries, uint32_t id) {
        for (const auto& entry : entries) if (entry.element->id == id) return &entry;
        return nullptr;
    }

    uint32_t SceneObjectManager::DefaultUIButton(const std::vector<UIButtonEntry>& entries) {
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

    int SceneObjectManager::UINavDirection(int moveX, int moveY) {
        if (moveY < 0) return 0;
        if (moveY > 0) return 1;
        if (moveX < 0) return 2;
        if (moveX > 0) return 3;
        return -1;
    }

    uint32_t SceneObjectManager::NavigateUI(const std::vector<UINavCandidate>& candidates, uint32_t fromId, int moveX, int moveY, bool* outExplicit) {
        if (outExplicit) *outExplicit = false;
        const int direction = UINavDirection(moveX, moveY);
        const UINavCandidate* current = nullptr;
        for (const auto& c : candidates) if (c.id == fromId) { current = &c; break; }
        if (!current || direction < 0) return 0;

        // 指定された移る先(今操作できるボタンの中にあれば)
        const uint32_t forced = current->nav[direction];
        if (forced != 0 && forced != fromId) {
            for (const auto& c : candidates) {
                if (c.id == forced && c.usesKeys) {
                    if (outExplicit) *outExplicit = true;
                    return forced;
                }
            }
        }

        // 自動: 押した方向にある、一番近いボタンへ(真っすぐ先にあるものを優先)
        const UINavCandidate* best = nullptr;
        float bestScore = FLT_MAX;
        for (const auto& c : candidates) {
            if (&c == current || !c.usesKeys) continue;
            const float dx = c.center.x - current->center.x;
            const float dy = c.center.y - current->center.y;
            const float along = dx * static_cast<float>(moveX) + dy * static_cast<float>(moveY);
            if (along <= 1.0f) continue;
            const float across = std::fabs(dx * static_cast<float>(moveY) - dy * static_cast<float>(moveX));
            const float score = along + across * 2.0f;
            if (score < bestScore) { bestScore = score; best = &c; }
        }
        return best ? best->id : 0;
    }

    uint32_t SceneObjectManager::UIScreenRootOf(const SceneData& data, uint32_t id) const {
        for (int guard = 0; guard < 64 && id != 0; ++guard) {
            const SceneObjectData* o = data.Find(id);
            if (!o) return 0;
            for (const auto& c : o->components) if (c.type == "UIScreen") return id;
            id = o->parentId;
        }
        return 0;
    }

    uint32_t SceneObjectManager::FindUINavigation(uint32_t fromId, int moveX, int moveY, bool* outExplicit) {
        if (outExplicit) *outExplicit = false;
        const SceneData* data = playing_ && playData_ ? playData_ : syncedData_;
        if (!data) return 0;
        // 同じ画面(UIScreen)の中の、表示されているボタン
        const uint32_t screen = UIScreenRootOf(*data, fromId);
        std::vector<UINavCandidate> candidates;
        for (const UIElement& e : uiElements_) {
            bool known = false;
            for (const auto& c : candidates) if (c.id == e.id) { known = true; break; }
            if (known) continue;
            const SceneObjectData* o = data->Find(e.id);
            if (!o || UIScreenRootOf(*data, e.id) != screen) continue;
            UIButtonComponent button;
            if (!ReadUIComponent(*o, "UIButton", button)) continue;
            UINavCandidate c;
            c.id = e.id;
            c.center = e.center;
            c.usesKeys = button.UsesKeys();
            for (int d = 0; d < 4; ++d) c.nav[d] = button.GetNavigation(d);
            candidates.push_back(c);
        }
        return NavigateUI(candidates, fromId, moveX, moveY, outExplicit);
    }

    void SceneObjectManager::UpdateUIInput() {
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
        // ボタンでない画像は、後ろのボタンを隠す(上に重なったパネル越しには押せない)。
        // ただし raycastTarget = false の画像 (ロゴ・飾り) は当たり判定に使わない (無いものとして奥を調べる)
        const UIButtonEntry* hovered = nullptr;
        if (hasPointer) {
            for (auto it = uiElements_.rbegin(); it != uiElements_.rend(); ++it) {
                if (!it->raycastTarget) continue;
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

        // ---- シークバー(UISlider)のマウス操作 ----
        //   バーを押したら、離すまでドラッグ(マウスがバーの外に出ても、そのバーを動かし続ける)
        auto sliderRatio = [](const UIElement& e, const Vector2& point, float inset) {
            const float dx = point.x - e.center.x, dy = point.y - e.center.y;
            const float c = std::cos(-e.rotation), s = std::sin(-e.rotation);
            const float lx = dx * c - dy * s;
            const float raw = e.size.x > 0.0f ? lx / e.size.x + 0.5f : 0.0f;
            const float usable = 1.0f - inset * 2.0f;
            return usable > 0.0f ? (std::clamp)((raw - inset) / usable, 0.0f, 1.0f) : 0.0f;
        };
        bool sliderClicked = false;
        if (uiDragSlider_ != 0) {
            const UIButtonEntry* dragEntry = FindButtonEntry(buttons, uiDragSlider_);
            auto* slider = dragEntry ? GetComponent<UISliderComponent>(uiDragSlider_) : nullptr;
            if (!slider || !hasPointer || !input->IsMouseButtonDown(Input::MouseButton::Left)) {
                if (auto* lost = GetComponent<UISliderComponent>(uiDragSlider_)) lost->EndDrag();
                uiDragSlider_ = 0;
            } else {
                slider->SetFromRatio(sliderRatio(*dragEntry->element, pointer, slider->GetInsetRatio()));
                hovered = dragEntry;    // ドラッグ中は、そのバーが選ばれたまま
            }
        } else if (clicked && hovered) {
            if (auto* slider = GetComponent<UISliderComponent>(hovered->element->id)) {
                uiDragSlider_ = hovered->element->id;
                slider->SetFromRatio(sliderRatio(*hovered->element, pointer, slider->GetInsetRatio()));
                sliderClicked = true;
            }
        }

        // ---- キー / パッド ----
        //   矢印キー・十字キー・WASD(useWASD)・左スティック(useStick)。WASD / スティックを使うかは、今選んでいるボタンの設定で決める
        const UIButtonEntry* selectedEntry = FindButtonEntry(buttons, uiSelected_);
        const bool allowWASD = !selectedEntry || selectedEntry->button->UsesWASD();
        const bool allowStick = !selectedEntry || selectedEntry->button->UsesStick();
        // 方向ごとの「押された瞬間」と「押されている」(0 = 上 / 1 = 下 / 2 = 左 / 3 = 右)
        static const uint8_t kArrowKeys[4] = { DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT };
        static const uint8_t kWASDKeys[4] = { DIK_W, DIK_S, DIK_A, DIK_D };
        static const Input::GamePadButton kDPad[4] = {
            Input::GamePadButton::DPadUp, Input::GamePadButton::DPadDown, Input::GamePadButton::DPadLeft, Input::GamePadButton::DPadRight };
        // スティック: 0.5 以上倒した向き(上下と左右の大きい方)。倒した瞬間だけ「押された」にする
        int stickDirection = -1;
        if (allowStick && input->IsGamePadConnected()) {
            const float sx = input->GetLeftStickX(), sy = input->GetLeftStickY();     // sy は上が +
            constexpr float kStickThreshold = 0.5f;
            if (std::fabs(sx) >= kStickThreshold || std::fabs(sy) >= kStickThreshold) {
                stickDirection = std::fabs(sy) >= std::fabs(sx) ? (sy > 0.0f ? 0 : 1) : (sx < 0.0f ? 2 : 3);
            }
        }
        int triggeredDirection = -1, heldDirection = -1;
        for (int d = 0; d < 4 && triggeredDirection < 0; ++d) {
            if (input->IsKeyTriggered(kArrowKeys[d]) || input->IsGamePadButtonTriggered(kDPad[d]) ||
                (allowWASD && input->IsKeyTriggered(kWASDKeys[d])) || (stickDirection == d && uiStickDirection_ != d)) {
                triggeredDirection = d;
            }
        }
        for (int d = 0; d < 4 && heldDirection < 0; ++d) {
            if (input->IsKeyDown(kArrowKeys[d]) || input->IsGamePadButtonDown(kDPad[d]) ||
                (allowWASD && input->IsKeyDown(kWASDKeys[d])) || stickDirection == d) {
                heldDirection = d;
            }
        }
        uiStickDirection_ = stickDirection;

        // 押し続けたら、少し待ってから連続で移る
        constexpr double kRepeatDelay = 0.4;
        constexpr double kRepeatInterval = 0.12;
        const double now = UITime();
        int moveDirection = triggeredDirection;
        if (triggeredDirection >= 0) {
            uiHeldDirection_ = triggeredDirection;
            uiHoldStart_ = now;
            uiNextRepeat_ = now + kRepeatDelay;
        } else if (heldDirection >= 0 && heldDirection == uiHeldDirection_) {
            if (now >= uiNextRepeat_) {
                moveDirection = heldDirection;
                uiNextRepeat_ = now + kRepeatInterval;
            }
        } else {
            uiHeldDirection_ = heldDirection;   // 離した / 別の向きに変わった
            uiNextRepeat_ = now + kRepeatDelay;
        }
        static const int kMoveX[4] = { 0, 0, -1, 1 };
        static const int kMoveY[4] = { -1, 1, 0, 0 };
        const int moveX = moveDirection >= 0 ? kMoveX[moveDirection] : 0;
        const int moveY = moveDirection >= 0 ? kMoveY[moveDirection] : 0;
        // 決定: 今選んでいるボタンの submitKey / submitKey2 / submitPad(選ばれていなければ Enter / A)
        const bool submit = selectedEntry ? selectedEntry->button->IsSubmitTriggered() : UIButtonComponent::IsDefaultSubmitTriggered();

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
            if (!sliderClicked) pressed = hovered;     // シークバーは押しても決定しない(ドラッグになる)
        } else if (uiDragSlider_ != 0) {
            // ドラッグ中はキーで動かさない
        } else if (moveX != 0 || moveY != 0 || submit) {
            const UIButtonEntry* current = FindButtonEntry(buttons, uiSelected_);
            if (current && !current->button->UsesKeys()) current = nullptr;
            if (!uiKeyMode_ || !current) {
                // 選択が見えていなかった / 無かった: まず選択を見せるだけ(このフレームは動かさない・押さない)
                uiKeyMode_ = true;
                if (!current) uiSelected_ = DefaultUIButton(buttons);
            } else if (submit) {
                if (!GetComponent<UISliderComponent>(current->element->id)) pressed = current;   // シークバーは決定しない
            } else if (UISliderComponent* slider = moveX != 0 ? GetComponent<UISliderComponent>(current->element->id) : nullptr) {
                // シークバーが選ばれている間、左右は値を動かす(上下はほかの項目へ移る)
                slider->Step(moveX);
            } else {
                // 指定された移る先(navUp など)か、押した方向にある一番近いボタンへ
                std::vector<UINavCandidate> candidates;
                for (const auto& entry : buttons) {
                    UINavCandidate c;
                    c.id = entry.element->id;
                    c.center = entry.element->center;
                    c.usesKeys = entry.button->UsesKeys();
                    for (int d = 0; d < 4; ++d) c.nav[d] = entry.button->GetNavigation(d);
                    candidates.push_back(c);
                }
                const uint32_t next = NavigateUI(candidates, current->element->id, moveX, moveY, nullptr);
                if (next != 0) uiSelected_ = next;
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
        // 操作(矢印キー・スティック・マウスの移動)で新しく強調されたボタン(カーソル移動の音を鳴らす用)
        GameObject newlySelected;
        if (!pressed && (moveX != 0 || moveY != 0 || pointerMoved)) {
            for (const auto& entry : buttons) {
                const uint32_t id = entry.element->id;
                if (std::find(highlighted.begin(), highlighted.end(), id) == highlighted.end()) continue;
                if (std::find(uiHighlighted_.begin(), uiHighlighted_.end(), id) != uiHighlighted_.end()) continue;
                newlySelected = entry.button->owner;
                break;
            }
        }
        uiHighlighted_ = std::move(highlighted);

        // ---- 音を鳴らす用のイベント(PlaySound の when = Event で受け取る) ----
        //   "UI.Select" : カーソルが別のボタンへ移った   "UI.Submit" : ボタンを決定した(送り主 = そのボタン)
        if (newlySelected.IsValid()) RaiseEvent("UI.Select", newlySelected);

        // ---- 決定 ----
        // Click の中でオブジェクトが増減しても大丈夫なよう、一番最後に呼ぶ(buttons はもう使わない)
        if (pressed) {
            uiSelected_ = pressed->element->id;
            UIButtonComponent* button = pressed->button;
            RaiseEvent("UI.Submit", button->owner);
            button->Click();
        }
    }

} // namespace EGGEngine
