#include "SceneTransition.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>

#include <externals/nlohmann/json.hpp>

#include "EGGEngine/Sprite/Sprite.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    namespace {
        constexpr float kWidth = UIPlatform::kReferenceWidth;
        constexpr float kHeight = UIPlatform::kReferenceHeight;
        constexpr float kPi = 3.14159265358979f;
        constexpr int kHoleTextureSize = 512;
        constexpr size_t kMaxQuads = 4096;

        float Clamp01(float v) { return (std::clamp)(v, 0.0f, 1.0f); }

        // 画面の四角 (左上 x0,y0 / 右下 x1,y1) → TransitionQuad。隙間が出ないように少しだけ広げる
        TransitionQuad Rect(float x0, float y0, float x1, float y1) {
            TransitionQuad q;
            if (x1 < x0) std::swap(x0, x1);
            if (y1 < y0) std::swap(y0, y1);
            constexpr float kOverlap = 0.5f;
            x0 -= kOverlap; y0 -= kOverlap; x1 += kOverlap; y1 += kOverlap;
            q.center = { (x0 + x1) * 0.5f, (y0 + y1) * 0.5f };
            q.size = { x1 - x0, y1 - y0 };
            // 画像で描くときは、画面全体に引き伸ばした画像の、この四角の部分を切り取る
            q.uvMin = { Clamp01(x0 / kWidth), Clamp01(y0 / kHeight) };
            q.uvMax = { Clamp01(x1 / kWidth), Clamp01(y1 / kHeight) };
            return q;
        }

        // 進む向き: 「始まりの辺からの距離 s」と「横の位置 o」→ 画面の座標
        struct Axis {
            bool horizontal = true;     // s が x 方向か
            bool reversed = false;      // 始まりの辺が右 / 下か
            float length = kWidth;      // s の長さ
            float other = kHeight;      // o の長さ

            explicit Axis(const std::string& direction) {
                horizontal = (direction == "Left" || direction == "Right" || direction.empty());
                reversed = (direction == "Left" || direction == "Up");
                length = horizontal ? kWidth : kHeight;
                other = horizontal ? kHeight : kWidth;
            }
            // s の範囲 [s0, s1] と o の範囲 [o0, o1] の四角
            TransitionQuad Band(float s0, float s1, float o0, float o1) const {
                if (reversed) { s0 = length - s0; s1 = length - s1; }
                return horizontal ? Rect(s0, o0, s1, o1) : Rect(o0, s0, o1, s1);
            }
            // 画面の点 → 始まりの辺からの割合 (0〜1)
            float Order(const Vector2& p) const {
                const float s = horizontal ? p.x : p.y;
                return Clamp01((reversed ? length - s : s) / length);
            }
        };

        // 順番にずれて動くもの(Blinds / Diamonds)の、1 つ分の「隠れている量」
        float StaggeredCover(SceneTransition::Phase phase, float eased, float order, float stagger) {
            const float d = (std::clamp)(stagger, 0.0f, 0.95f);
            const float local = Clamp01((eased - d * order) / (1.0f - d));
            return phase == SceneTransition::Phase::Out ? local : 1.0f - local;
        }

        std::vector<uint8_t> MakeHolePixels() {
            // 白で、真ん中が丸く透明に抜けた画像(縁はなめらか)
            std::vector<uint8_t> rgba(static_cast<size_t>(kHoleTextureSize) * kHoleTextureSize * 4);
            const float r = kHoleTextureSize * 0.5f - 1.0f;
            const float c = kHoleTextureSize * 0.5f;
            for (int y = 0; y < kHoleTextureSize; ++y) {
                for (int x = 0; x < kHoleTextureSize; ++x) {
                    const float dx = x + 0.5f - c, dy = y + 0.5f - c;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    const float a = Clamp01(d - r + 0.5f);      // 円の外ほど不透明
                    uint8_t* p = &rgba[(static_cast<size_t>(y) * kHoleTextureSize + x) * 4];
                    p[0] = p[1] = p[2] = 255;
                    p[3] = static_cast<uint8_t>(a * 255.0f + 0.5f);
                }
            }
            return rgba;
        }
    }

    // ============================================================
    // TransitionData
    // ============================================================
    const std::vector<std::string>& TransitionData::Types() {
        static const std::vector<std::string> t = { "Fade", "Wipe", "Doors", "Blinds", "Diamonds", "Iris" };
        return t;
    }
    const std::vector<std::string>& TransitionData::Directions() {
        static const std::vector<std::string> d = { "Right", "Left", "Down", "Up" };
        return d;
    }
    const std::vector<std::string>& TransitionData::Easings() {
        static const std::vector<std::string> e = { "EaseInOut", "EaseIn", "EaseOut", "Linear" };
        return e;
    }
    const std::vector<std::string>& TransitionData::InModes() {
        static const std::vector<std::string> m = { "Continue", "Reverse" };
        return m;
    }
    bool TransitionData::UsesDirection() const { return type == "Wipe" || type == "Doors" || type == "Blinds" || type == "Diamonds"; }
    bool TransitionData::UsesCount() const { return type == "Blinds" || type == "Diamonds"; }
    bool TransitionData::UsesImage() const { return type == "Fade" || type == "Wipe" || type == "Doors"; }

    // ============================================================
    // 形の計算
    // ============================================================
    float SceneTransition::Ease(const std::string& easing, float t) {
        t = Clamp01(t);
        if (easing == "Linear") return t;
        if (easing == "EaseIn") return t * t * t;
        if (easing == "EaseOut") { const float u = 1.0f - t; return 1.0f - u * u * u; }
        // EaseInOut
        if (t < 0.5f) return 4.0f * t * t * t;
        const float u = -2.0f * t + 2.0f;
        return 1.0f - u * u * u * 0.5f;
    }

    void SceneTransition::BuildQuads(const TransitionData& data, Phase phase, float progress, std::vector<TransitionQuad>& out) {
        out.clear();
        if (phase != Phase::Out && phase != Phase::In) return;
        const float eased = Ease(data.easing, progress);
        const float cover = (phase == Phase::Out) ? eased : 1.0f - eased;     // 画面が隠れている量 (0〜1)
        // In のとき、幕が「同じ向きへ抜けていく」か(Continue)、「来た向きへ戻る」か(Reverse)
        const bool continueOut = (phase == Phase::In) && data.inMode != "Reverse";
        const bool useImage = !data.image.empty() && data.UsesImage();
        const std::string& type = data.type;

        if (type == "Wipe") {
            if (cover <= 0.0f) return;
            const Axis axis(data.direction);
            TransitionQuad q = continueOut
                ? axis.Band(axis.length * (1.0f - cover), axis.length, 0.0f, axis.other)
                : axis.Band(0.0f, axis.length * cover, 0.0f, axis.other);
            q.useImage = useImage;
            out.push_back(q);
            return;
        }
        if (type == "Doors") {
            if (cover <= 0.0f) return;
            const Axis axis(data.direction);
            const float half = axis.length * 0.5f * cover;
            TransitionQuad a = axis.Band(0.0f, half, 0.0f, axis.other);
            TransitionQuad b = axis.Band(axis.length - half, axis.length, 0.0f, axis.other);
            a.useImage = b.useImage = useImage;
            out.push_back(a);
            out.push_back(b);
            return;
        }
        if (type == "Blinds") {
            const Axis axis(data.direction);
            const int n = (std::clamp)(data.count, 1, 200);
            const float w = axis.length / static_cast<float>(n);
            for (int i = 0; i < n; ++i) {
                float order = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) : 0.0f;
                if (phase == Phase::In && !continueOut) order = 1.0f - order;     // Reverse: 奥の方から開く
                const float c = StaggeredCover(phase, eased, order, data.stagger);
                if (c <= 0.0f) continue;
                const float s0 = w * static_cast<float>(i);
                out.push_back(continueOut ? axis.Band(s0 + w * (1.0f - c), s0 + w, 0.0f, axis.other)
                                          : axis.Band(s0, s0 + w * c, 0.0f, axis.other));
            }
            return;
        }
        if (type == "Diamonds") {
            const Axis axis(data.direction);
            const int n = (std::clamp)(data.count, 1, 64);
            const float cell = kWidth / static_cast<float>(n);
            const int cols = n + 1;
            const int rows = static_cast<int>(std::ceil(kHeight / cell)) + 1;
            for (int j = 0; j < rows; ++j) {
                for (int i = 0; i < cols; ++i) {
                    if (out.size() >= kMaxQuads) return;
                    const Vector2 center{ cell * static_cast<float>(i), cell * static_cast<float>(j) };
                    float order = axis.Order(center);
                    if (phase == Phase::In && !continueOut) order = 1.0f - order;
                    const float c = StaggeredCover(phase, eased, order, data.stagger);
                    if (c <= 0.0f) continue;
                    // 格子点を中心にした、対角線の半分が cell のひし形を並べると、隙間なく埋まる
                    const float side = cell * 1.41421356f * c + 1.0f;
                    TransitionQuad q;
                    q.center = center;
                    q.size = { side, side };
                    q.rotation = kPi * 0.25f;
                    out.push_back(q);
                }
            }
            return;
        }
        if (type == "Iris") {
            if (cover <= 0.0f) return;
            const float cx = Clamp01(data.centerX) * kWidth, cy = Clamp01(data.centerY) * kHeight;
            // 中心から一番遠い角まで届く大きさ = 開ききった円
            const float maxRadius = std::sqrt((std::max)(cx, kWidth - cx) * (std::max)(cx, kWidth - cx) +
                                        (std::max)(cy, kHeight - cy) * (std::max)(cy, kHeight - cy)) + 2.0f;
            const float r = maxRadius * (1.0f - cover);
            if (r < 0.5f) { out.push_back(Rect(0.0f, 0.0f, kWidth, kHeight)); return; }
            TransitionQuad hole;
            hole.center = { cx, cy };
            hole.size = { r * 2.0f, r * 2.0f };
            hole.hole = true;
            out.push_back(hole);
            // 抜けた円の画像の外側を、四角で埋める
            if (cx - r > 0.0f) out.push_back(Rect(0.0f, 0.0f, cx - r, kHeight));
            if (cx + r < kWidth) out.push_back(Rect(cx + r, 0.0f, kWidth, kHeight));
            if (cy - r > 0.0f) out.push_back(Rect(cx - r, 0.0f, cx + r, cy - r));
            if (cy + r < kHeight) out.push_back(Rect(cx - r, cy + r, cx + r, kHeight));
            return;
        }
        // Fade (と、知らない種類)
        if (cover <= 0.0f) return;
        TransitionQuad q = Rect(0.0f, 0.0f, kWidth, kHeight);
        q.alpha = cover;
        q.useImage = useImage;
        out.push_back(q);
    }

    // ============================================================
    // 再生
    // ============================================================
    SceneTransition* SceneTransition::Get() {
        static SceneTransition instance;
        return &instance;
    }

    bool SceneTransition::Play(const std::string& name, std::function<void()> onCovered) {
        TransitionData data;
        if (!Load(name, data)) {
            if (onCovered) onCovered();
            return false;
        }
        Play(data, std::move(onCovered));
        return true;
    }

    void SceneTransition::Play(const TransitionData& data, std::function<void()> onCovered) {
        data_ = data;
        onCovered_ = std::move(onCovered);
        previewing_ = false;
        loop_ = false;
        only_ = Phase::Idle;
        frozen_ = false;
        phase_ = Phase::Out;
        time_ = 0.0f;
    }

    void SceneTransition::Preview(const TransitionData& data, bool loop, Phase only) {
        if (onCovered_) return;     // 本当の切り替え中は邪魔しない
        data_ = data;
        previewing_ = true;
        loop_ = loop;
        only_ = only;
        frozen_ = false;
        phase_ = (only == Phase::In) ? Phase::In : Phase::Out;
        time_ = 0.0f;
    }

    void SceneTransition::ShowFrozen(const TransitionData& data, Phase phase, float progress) {
        if (onCovered_) return;
        data_ = data;
        previewing_ = true;
        frozen_ = true;
        frozenPhase_ = (phase == Phase::In) ? Phase::In : Phase::Out;
        frozenProgress_ = Clamp01(progress);
        phase_ = Phase::Idle;
    }

    void SceneTransition::Stop() {
        if (onCovered_) return;     // 切り替えの途中では止めない(シーンが切り替わらなくなるため)
        phase_ = Phase::Idle;
        frozen_ = false;
        previewing_ = false;
        quads_.clear();
    }

    float SceneTransition::GetPhaseProgress() const {
        if (frozen_) return frozenProgress_;
        switch (phase_) {
        case Phase::Out: return data_.outTime > 0.0f ? Clamp01(time_ / data_.outTime) : 1.0f;
        case Phase::In: return data_.inTime > 0.0f ? Clamp01(time_ / data_.inTime) : 1.0f;
        case Phase::Hold: return 1.0f;
        default: return 0.0f;
        }
    }

    void SceneTransition::Advance(float dt) {
        if (frozen_) return;
        switch (phase_) {
        case Phase::Out:
            time_ += dt;
            if (time_ >= data_.outTime) {
                if (previewing_ && only_ == Phase::Out) {
                    if (loop_) time_ = 0.0f; else { time_ = data_.outTime; frozen_ = true; frozenPhase_ = Phase::Out; frozenProgress_ = 1.0f; phase_ = Phase::Idle; }
                    return;
                }
                phase_ = Phase::Hold;
                time_ = 0.0f;
                framesSinceCovered_ = 0;
                if (onCovered_) {
                    auto callback = std::move(onCovered_);
                    onCovered_ = nullptr;
                    callback();     // ここでシーンの切り替えを予約する
                }
            }
            return;
        case Phase::Hold:
            time_ += dt;
            ++framesSinceCovered_;
            // 次のシーンが読み込まれて 1 回は描かれるまで(最低 2 フレーム)は隠したままにする
            if (time_ >= data_.holdTime && framesSinceCovered_ >= 2) {
                phase_ = Phase::In;
                time_ = 0.0f;
            }
            return;
        case Phase::In:
            time_ += dt;
            if (time_ >= data_.inTime) {
                if (previewing_ && loop_) {
                    phase_ = (only_ == Phase::In) ? Phase::In : Phase::Out;
                    time_ = 0.0f;
                } else {
                    phase_ = Phase::Idle;
                    previewing_ = false;
                }
            }
            return;
        default:
            return;
        }
    }

    void SceneTransition::Update(float realDeltaTime) {
        // シーンの読み込みで 1 フレームが長くなっても、途中を飛ばさないように
        Advance((std::clamp)(realDeltaTime, 0.0f, 1.0f / 30.0f));

        if (frozen_) BuildQuads(data_, frozenPhase_, frozenProgress_, quads_);
        else if (phase_ == Phase::Hold) BuildQuads(data_, Phase::Out, 1.0f, quads_);
        else if (phase_ == Phase::Out) BuildQuads(data_, Phase::Out, GetPhaseProgress(), quads_);
        else if (phase_ == Phase::In) BuildQuads(data_, Phase::In, GetPhaseProgress(), quads_);
        else quads_.clear();

        if (!quads_.empty()) EnsureResources(quads_.size());
    }

    void SceneTransition::EnsureResources(size_t quadCount) {
        float w = 0.0f, h = 0.0f;
        if (whiteTexture_ == UIPlatform::kInvalidTexture) UIPlatform::LoadTexture(UIPlatform::kWhiteTexturePath, whiteTexture_, w, h);
        if (holeTexture_ == UIPlatform::kInvalidTexture) {
            const std::vector<uint8_t> pixels = MakeHolePixels();
            holeTexture_ = UIPlatform::CreateTextureRGBA(pixels.data(), kHoleTextureSize, kHoleTextureSize, "TransitionHole");
        }
        if (data_.image != imagePath_) {
            imagePath_ = data_.image;
            imageTexture_ = UIPlatform::kInvalidTexture;
            if (!imagePath_.empty() && UIPlatform::LoadTexture(imagePath_, imageTexture_, w, h)) imageSize_ = { w, h };
        }
        // スプライトは 1 枚ずつ頂点バッファを持つので、描く四角の数だけ用意する
        quadCount = (std::min)(quadCount, kMaxQuads);
        while (sprites_.size() < quadCount) sprites_.push_back(Sprite::Create(whiteTexture_, Vector2{ 0.0f, 0.0f }));
    }

    void SceneTransition::Draw() {
        if (quads_.empty() || whiteTexture_ == UIPlatform::kInvalidTexture) return;
        float screenWidth = 0.0f, screenHeight = 0.0f;
        UIPlatform::GetScreenSize(screenWidth, screenHeight);
        const float sx = screenWidth / kWidth, sy = screenHeight / kHeight;

        UIPlatform::BeginDraw();
        for (size_t i = 0; i < quads_.size() && i < sprites_.size(); ++i) {
            const TransitionQuad& q = quads_[i];
            Sprite& sprite = *sprites_[i];
            uint32_t texture = whiteTexture_;
            if (q.hole && holeTexture_ != UIPlatform::kInvalidTexture) texture = holeTexture_;
            const bool image = q.useImage && imageTexture_ != UIPlatform::kInvalidTexture;
            if (image) texture = imageTexture_;
            sprite.SetTextureHandle(texture);
            if (image) {
                // 画面全体に引き伸ばした画像の、この四角の部分だけ
                sprite.SetTextureRect(Vector2{ q.uvMin.x * imageSize_.x, q.uvMin.y * imageSize_.y },
                    Vector2{ (q.uvMax.x - q.uvMin.x) * imageSize_.x, (q.uvMax.y - q.uvMin.y) * imageSize_.y });
            } else {
                sprite.SetTextureRect(Vector2{ 0.0f, 0.0f }, sprite.GetTextureActualSize());
            }
            sprite.SetAnchorPoint(Vector2{ 0.5f, 0.5f });
            sprite.SetPosition(Vector2{ q.center.x * sx, q.center.y * sy });
            sprite.SetSize(Vector2{ q.size.x * sx, q.size.y * sy });
            sprite.SetScale(Vector2{ 1.0f, 1.0f });
            sprite.SetRotation(q.rotation);
            sprite.SetColor(Vector4{ data_.color.x, data_.color.y, data_.color.z, data_.color.w * q.alpha });
            sprite.Draw();
        }
        UIPlatform::EndDraw();
    }

    void SceneTransition::Finalize() {
        phase_ = Phase::Idle;
        frozen_ = false;
        onCovered_ = nullptr;
        quads_.clear();
        sprites_.clear();
        UIPlatform::ReleaseTexture(holeTexture_);
        holeTexture_ = UIPlatform::kInvalidTexture;
        whiteTexture_ = UIPlatform::kInvalidTexture;    // 読み込んだ画像は共有なので解放しない
        imageTexture_ = UIPlatform::kInvalidTexture;
        imagePath_.clear();
    }

    // ============================================================
    // ファイル
    // ============================================================
    std::string SceneTransition::PathOf(const std::string& name) {
        return std::string(kDirectory) + "/" + name + kExtension;
    }

    std::vector<std::string> SceneTransition::GetNames(bool rescan) {
        // Inspector が毎フレーム呼ぶので、フォルダを探すのは数秒に 1 回だけ
        static std::vector<std::string> cache;
        static std::chrono::steady_clock::time_point lastScan;
        static bool scanned = false;
        const auto now = std::chrono::steady_clock::now();
        if (scanned && !rescan && now - lastScan < std::chrono::seconds(2)) return cache;
        scanned = true;
        lastScan = now;
        cache.clear();
        std::error_code ec;
        const std::string extension = kExtension;
        for (std::filesystem::directory_iterator it(kDirectory, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string file = it->path().filename().string();
            if (file.size() > extension.size() && file.compare(file.size() - extension.size(), extension.size(), extension) == 0) {
                cache.push_back(file.substr(0, file.size() - extension.size()));
            }
        }
        std::sort(cache.begin(), cache.end());
        return cache;
    }

    bool SceneTransition::Load(const std::string& name, TransitionData& out) {
        if (name.empty()) return false;
        std::ifstream file(PathOf(name));
        if (!file.is_open()) return false;
        nlohmann::json j;
        try { file >> j; } catch (...) { return false; }
        if (!j.is_object()) return false;
        TransitionData d;
        d.name = name;
        d.type = j.value("type", d.type);
        if (j.contains("color") && j["color"].is_array() && j["color"].size() == 4) {
            d.color = { j["color"][0].get<float>(), j["color"][1].get<float>(), j["color"][2].get<float>(), j["color"][3].get<float>() };
        }
        d.image = j.value("image", d.image);
        d.outTime = (std::max)(j.value("outTime", d.outTime), 0.0f);
        d.holdTime = (std::max)(j.value("holdTime", d.holdTime), 0.0f);
        d.inTime = (std::max)(j.value("inTime", d.inTime), 0.0f);
        d.direction = j.value("direction", d.direction);
        d.easing = j.value("easing", d.easing);
        d.inMode = j.value("inMode", d.inMode);
        d.count = j.value("count", d.count);
        d.stagger = j.value("stagger", d.stagger);
        d.centerX = j.value("centerX", d.centerX);
        d.centerY = j.value("centerY", d.centerY);
        out = d;
        return true;
    }

    bool SceneTransition::Save(const TransitionData& d) {
        if (d.name.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(kDirectory, ec);
        // 0.15000000596 のような表示にならないよう、小数 3 桁に丸めて書く
        auto round3 = [](float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; };
        nlohmann::json j;
        j["type"] = d.type;
        j["color"] = { round3(d.color.x), round3(d.color.y), round3(d.color.z), round3(d.color.w) };
        j["image"] = d.image;
        j["outTime"] = round3(d.outTime);
        j["holdTime"] = round3(d.holdTime);
        j["inTime"] = round3(d.inTime);
        j["direction"] = d.direction;
        j["easing"] = d.easing;
        j["inMode"] = d.inMode;
        j["count"] = d.count;
        j["stagger"] = round3(d.stagger);
        j["centerX"] = round3(d.centerX);
        j["centerY"] = round3(d.centerY);
        std::ofstream file(PathOf(d.name));
        if (!file.is_open()) return false;
        file << j.dump(4);
        GetNames(true);
        return true;
    }

    void SceneTransition::CreateDefaultsIfEmpty() {
        if (!GetNames(true).empty()) return;
        auto make = [](const char* name, const char* type) { TransitionData d; d.name = name; d.type = type; return d; };
        TransitionData fade = make("FadeBlack", "Fade");
        Save(fade);
        TransitionData white = make("FadeWhite", "Fade");
        white.color = { 1.0f, 1.0f, 1.0f, 1.0f };
        Save(white);
        TransitionData wipe = make("WipeRight", "Wipe");
        Save(wipe);
        TransitionData doors = make("Doors", "Doors");
        doors.easing = "EaseOut";
        Save(doors);
        TransitionData blinds = make("Blinds", "Blinds");
        blinds.count = 10;
        blinds.outTime = blinds.inTime = 0.6f;
        Save(blinds);
        TransitionData diamonds = make("Diamonds", "Diamonds");
        diamonds.count = 14;
        diamonds.outTime = diamonds.inTime = 0.7f;
        diamonds.stagger = 0.7f;
        Save(diamonds);
        TransitionData iris = make("Iris", "Iris");
        iris.outTime = iris.inTime = 0.6f;
        Save(iris);
    }

} // namespace EGGEngine
