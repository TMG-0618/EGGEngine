#include "EGGEngine/Model/Voxelizer.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <unordered_map>
#include <vector>

#include "DirectXTex.h"
#include "EGGEngine/Core/ProjectPaths.h"

namespace EGGEngine {
namespace Voxelizer {

    namespace {
        constexpr const char* kPrefix = "voxel:";
        constexpr int kSamples = 3;         // 格子 1 つの中に置く点 (1 つの軸あたり)
        constexpr int kBlock = 8;           // 色の画像で、1 色に使う四角 (ミップマップでも色が混ざらないように)

        // ---------------- 画像 (CPU で色を読む) ----------------
        struct Image {
            int width = 0, height = 0;
            std::vector<uint8_t> rgba;
            Vector4 Sample(float u, float v) const {
                if (width <= 0 || height <= 0) return Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
                u -= std::floor(u);
                v -= std::floor(v);
                const int x = (std::min)(width - 1, (std::max)(0, static_cast<int>(u * width)));
                const int y = (std::min)(height - 1, (std::max)(0, static_cast<int>(v * height)));
                const uint8_t* p = &rgba[(static_cast<size_t>(y) * width + x) * 4];
                return Vector4{ p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, p[3] / 255.0f };
            }
        };

        std::wstring Widen(const std::string& s) {
            return ProjectPaths::FromUtf8(s).wstring();
        }

        bool LoadImageRGBA(const std::string& originalPath, Image& out) {
            if (originalPath.empty()) return false;
            const std::string path = ProjectPaths::MapLegacyPath(originalPath);    // 前の版のエンジンの物のパスも読める
            const std::wstring w = Widen(path);
            DirectX::ScratchImage loaded;
            HRESULT hr;
            std::string ext = ProjectPaths::FromUtf8(path).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".dds") hr = DirectX::LoadFromDDSFile(w.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, loaded);
            else if (ext == ".tga") hr = DirectX::LoadFromTGAFile(w.c_str(), nullptr, loaded);
            else hr = DirectX::LoadFromWICFile(w.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, loaded);
            if (FAILED(hr)) return false;
            const DirectX::Image* img = loaded.GetImage(0, 0, 0);
            if (!img) return false;
            DirectX::ScratchImage converted;
            if (DirectX::IsCompressed(img->format)) {
                hr = DirectX::Decompress(*img, DXGI_FORMAT_R8G8B8A8_UNORM, converted);
                if (FAILED(hr)) return false;
                img = converted.GetImage(0, 0, 0);
            } else if (img->format != DXGI_FORMAT_R8G8B8A8_UNORM && img->format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) {
                hr = DirectX::Convert(*img, DXGI_FORMAT_R8G8B8A8_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, converted);
                if (FAILED(hr)) return false;
                img = converted.GetImage(0, 0, 0);
            }
            out.width = static_cast<int>(img->width);
            out.height = static_cast<int>(img->height);
            out.rgba.resize(static_cast<size_t>(out.width) * out.height * 4);
            for (int y = 0; y < out.height; ++y) {
                std::memcpy(&out.rgba[static_cast<size_t>(y) * out.width * 4], img->pixels + static_cast<size_t>(y) * img->rowPitch, static_cast<size_t>(out.width) * 4);
            }
            return true;
        }

        // ---------------- 三角形 ----------------
        struct Triangle {
            Vector3 p[3];
            Vector2 uv[3];
            int mesh = 0;
        };

        Vector3 Sub(const Vector3& a, const Vector3& b) { return Vector3{ a.x - b.x, a.y - b.y, a.z - b.z }; }
    }

    // ============================================================
    // パス
    // ============================================================
    bool IsVoxelPath(const std::string& path) { return path.rfind(kPrefix, 0) == 0; }

    std::string MakePath(const std::string& innerPath, const Settings& s) {
        char head[96];
        std::snprintf(head, sizeof(head), "%s%g,%g,%d,%d|", kPrefix, s.voxelSize, s.threshold, s.fillSurface ? 1 : 0, s.dotLighting ? 1 : 0);
        return std::string(head) + innerPath;
    }

    bool ParsePath(const std::string& path, std::string& innerPath, Settings& s) {
        if (!IsVoxelPath(path)) return false;
        const size_t bar = path.find('|');
        if (bar == std::string::npos) return false;
        // "<voxelSize>,<threshold>,<fillSurface>"
        const char* p = path.c_str() + std::char_traits<char>::length(kPrefix);
        char* end = nullptr;
        s.voxelSize = std::strtof(p, &end);
        if (end == p || *end != ',') return false;
        p = end + 1;
        s.threshold = std::strtof(p, &end);
        if (end == p) return false;
        // 残り : ",<fillSurface>,<dotLighting>" (無ければ初期値)
        s.fillSurface = (*end == ',' && end[1] == '1');
        s.dotLighting = !(*end == ',' && end[1] != '\0' && end[2] == ',' && end[3] == '0');
        innerPath = path.substr(bar + 1);
        return !innerPath.empty() && s.voxelSize > 0.0f;
    }

    // ============================================================
    // 作り直す
    // ============================================================
    bool Build(const Source& source, const Settings& settings, const std::string& cacheKey, ModelData& out, std::string* error) {
        auto fail = [error](const std::string& message) { if (error) *error = message; return false; };
        if (!source.data) return fail("no model");

        // ---- 三角形 (Root の行列を掛けた、モデルの中の位置) ----
        std::vector<Triangle> triangles;
        std::vector<Image> images(source.data->meshes.size());
        std::vector<Vector4> meshColors(source.data->meshes.size());
        for (size_t m = 0; m < source.data->meshes.size(); ++m) {
            const MeshData& mesh = source.data->meshes[m];
            LoadImageRGBA(mesh.material.textureFilePath, images[m]);    // 読めなければ白
            meshColors[m] = Vector4{ mesh.material.color.x * source.color.x, mesh.material.color.y * source.color.y,
                mesh.material.color.z * source.color.z, mesh.material.color.w * source.color.w };
            for (size_t i = 0; i + 2 < mesh.vertices.size(); i += 3) {
                Triangle t;
                for (int k = 0; k < 3; ++k) {
                    const VertexData& v = mesh.vertices[i + k];
                    t.p[k] = Matrix4x4::Transform(Vector3{ v.position.x, v.position.y, v.position.z }, source.root);
                    t.uv[k] = Vector2{ v.texcoord.x * mesh.material.uvScale.x * source.uvScale.x + mesh.material.uvOffset.x + source.uvOffset.x,
                                       v.texcoord.y * mesh.material.uvScale.y * source.uvScale.y + mesh.material.uvOffset.y + source.uvOffset.y };
                }
                t.mesh = static_cast<int>(m);
                triangles.push_back(t);
            }
        }
        if (triangles.empty()) return fail("no triangles");

        // ---- 格子 (大きさの倍数にそろえる。大きすぎたらドットを大きくする) ----
        Vector3 mn = triangles[0].p[0], mx = mn;
        for (const Triangle& t : triangles) {
            for (const Vector3& p : t.p) {
                mn = Vector3{ (std::min)(mn.x, p.x), (std::min)(mn.y, p.y), (std::min)(mn.z, p.z) };
                mx = Vector3{ (std::max)(mx.x, p.x), (std::max)(mx.y, p.y), (std::max)(mx.z, p.z) };
            }
        }
        // 格子は、モデルの外枠にぴったり合わせる (外枠を voxelSize に一番近い数で割る)。
        //   (外枠からはみ出さないので、箱は箱のまま。床に置いても 1 ドット埋まったり浮いたりしない)
        float size = (std::max)(settings.voxelSize, 0.001f);
        const float extent = (std::max)({ mx.x - mn.x, mx.y - mn.y, mx.z - mn.z });
        if (extent / size > kMaxCellsPerAxis) size = extent / kMaxCellsPerAxis;
        auto cellsOf = [size](float length) { return (std::max)(1, static_cast<int>(std::lround(length / size))); };
        const int nx = cellsOf(mx.x - mn.x), ny = cellsOf(mx.y - mn.y), nz = cellsOf(mx.z - mn.z);
        // 薄い向き (板など) は、真ん中に voxelSize の厚さで
        auto cellSizeOf = [size](float length, int cells) { return length > size * 0.5f ? length / cells : size; };
        const Vector3 cell{ cellSizeOf(mx.x - mn.x, nx), cellSizeOf(mx.y - mn.y, ny), cellSizeOf(mx.z - mn.z, nz) };
        const Vector3 origin{ (mn.x + mx.x - cell.x * nx) * 0.5f, (mn.y + mx.y - cell.y * ny) * 0.5f, (mn.z + mx.z - cell.z * nz) * 0.5f };
        auto index = [nx, ny](int x, int y, int z) { return (static_cast<size_t>(z) * ny + y) * nx + x; };
        const size_t cellCount = static_cast<size_t>(nx) * ny * nz;

        // ---- 埋まっている割合 : X 方向の線と面の交わりで、点が中か外かを決める (面の向きを数える。重なった形でも穴が開かない) ----
        //   線 (y, z) ごとに、その線の近くを通る三角形だけを調べる (y, z の格子ごとに三角形を分けておく)
        const int sy = ny * kSamples, sz = nz * kSamples;
        const Vector3 step{ cell.x / kSamples, cell.y / kSamples, cell.z / kSamples };
        std::vector<std::vector<int>> bins(static_cast<size_t>(ny) * nz);
        for (int i = 0; i < static_cast<int>(triangles.size()); ++i) {
            const Triangle& t = triangles[i];
            const float y0 = (std::min)({ t.p[0].y, t.p[1].y, t.p[2].y }), y1 = (std::max)({ t.p[0].y, t.p[1].y, t.p[2].y });
            const float z0 = (std::min)({ t.p[0].z, t.p[1].z, t.p[2].z }), z1 = (std::max)({ t.p[0].z, t.p[1].z, t.p[2].z });
            const int by0 = (std::max)(0, static_cast<int>((y0 - origin.y) / cell.y)), by1 = (std::min)(ny - 1, static_cast<int>((y1 - origin.y) / cell.y));
            const int bz0 = (std::max)(0, static_cast<int>((z0 - origin.z) / cell.z)), bz1 = (std::min)(nz - 1, static_cast<int>((z1 - origin.z) / cell.z));
            for (int bz = bz0; bz <= bz1; ++bz) for (int by = by0; by <= by1; ++by) bins[static_cast<size_t>(bz) * ny + by].push_back(i);
        }
        std::vector<uint16_t> insideCount(cellCount, 0);
        // 線と面の交わり : x と、面の向き (面の表が +X を向いていれば +1、-X なら -1)
        struct Hit { float x; int direction; };
        std::vector<Hit> hits;
        for (int k = 0; k < sz; ++k) {
            const float z = origin.z + (k + 0.5f) * step.z;
            for (int j = 0; j < sy; ++j) {
                const float y = origin.y + (j + 0.5f) * step.y;
                hits.clear();
                for (int ti : bins[static_cast<size_t>(k / kSamples) * ny + (j / kSamples)]) {
                    const Triangle& t = triangles[ti];
                    // (y, z) の平面で、点が三角形の中か (重心座標)。中なら、その所の x
                    const float ay = t.p[0].y, az = t.p[0].z, by = t.p[1].y, bz = t.p[1].z, cy = t.p[2].y, cz = t.p[2].z;
                    const float det = (by - ay) * (cz - az) - (cy - ay) * (bz - az);
                    if (std::fabs(det) < 1e-12f) continue;
                    const float u = ((y - ay) * (cz - az) - (cy - ay) * (z - az)) / det;
                    const float v = ((by - ay) * (z - az) - (y - ay) * (bz - az)) / det;
                    if (u < 0.0f || v < 0.0f || u + v > 1.0f) continue;
                    hits.push_back(Hit{ t.p[0].x + (t.p[1].x - t.p[0].x) * u + (t.p[2].x - t.p[0].x) * v, det > 0.0f ? 1 : -1 });
                }
                if (hits.size() < 2) continue;
                std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.x < b.x; });
                // 同じ所 (三角形のつなぎ目) で、同じ向きの面を 2 回数えた物を 1 回にする
                //   (向きが逆の物 = くっついた 2 つの形の、出る面と入る面 は両方残す)
                hits.erase(std::unique(hits.begin(), hits.end(), [step](const Hit& a, const Hit& b) {
                    return a.direction == b.direction && std::fabs(a.x - b.x) < step.x * 1e-3f; }), hits.end());
                // 巻き数 (非ゼロ) で中を決める : 面の向きで +1 / -1 して、0 でない所が中。
                //   いくつもの閉じた形が重なっていても (腕が胴に刺さっているなど)、重なった所を外と間違えない
                int winding = 0;
                for (const Hit& h : hits) winding += h.direction;
                if (winding != 0) continue;             // 閉じていない所 : この線は使わない
                float start = 0.0f;
                for (const Hit& h : hits) {
                    const int before = winding;
                    winding += h.direction;
                    if (before == 0 && winding != 0) {
                        start = h.x;
                    } else if (before != 0 && winding == 0) {
                        const int i0 = (std::max)(0, static_cast<int>(std::ceil((start - origin.x) / step.x - 0.5f)));
                        const int i1 = (std::min)(nx * kSamples - 1, static_cast<int>(std::floor((h.x - origin.x) / step.x - 0.5f)));
                        for (int i = i0; i <= i1; ++i) ++insideCount[index(i / kSamples, j / kSamples, k / kSamples)];
                    }
                }
            }
        }

        // ---- 面の色 (面の上に細かく点を置いて、その点がある格子に色を足す) ----
        std::vector<Vector4> colorSum(cellCount, Vector4{ 0.0f, 0.0f, 0.0f, 0.0f });
        std::vector<uint8_t> surface(cellCount, 0);
        Vector4 average{ 0.0f, 0.0f, 0.0f, 0.0f };
        for (const Triangle& t : triangles) {
            const Vector3 e1 = Sub(t.p[1], t.p[0]), e2 = Sub(t.p[2], t.p[0]);
            const float longest = (std::max)({ std::sqrt(e1.x * e1.x + e1.y * e1.y + e1.z * e1.z), std::sqrt(e2.x * e2.x + e2.y * e2.y + e2.z * e2.z),
                std::sqrt((t.p[2].x - t.p[1].x) * (t.p[2].x - t.p[1].x) + (t.p[2].y - t.p[1].y) * (t.p[2].y - t.p[1].y) + (t.p[2].z - t.p[1].z) * (t.p[2].z - t.p[1].z)) });
            const int n = (std::min)(256, (std::max)(2, static_cast<int>(std::ceil(longest / ((std::min)({ cell.x, cell.y, cell.z }) * 0.5f)))));
            for (int a = 0; a <= n; ++a) {
                for (int b = 0; a + b <= n; ++b) {
                    const float u = static_cast<float>(a) / n, v = static_cast<float>(b) / n;
                    const Vector3 p{ t.p[0].x + e1.x * u + e2.x * v, t.p[0].y + e1.y * u + e2.y * v, t.p[0].z + e1.z * u + e2.z * v };
                    const int cx = (std::min)(nx - 1, static_cast<int>((p.x - origin.x) / cell.x)), cy = (std::min)(ny - 1, static_cast<int>((p.y - origin.y) / cell.y)), cz = (std::min)(nz - 1, static_cast<int>((p.z - origin.z) / cell.z));
                    if (cx < 0 || cy < 0 || cz < 0 || cx >= nx || cy >= ny || cz >= nz) continue;
                    const Vector2 uv{ t.uv[0].x + (t.uv[1].x - t.uv[0].x) * u + (t.uv[2].x - t.uv[0].x) * v,
                                      t.uv[0].y + (t.uv[1].y - t.uv[0].y) * u + (t.uv[2].y - t.uv[0].y) * v };
                    const Vector4 tex = images[t.mesh].Sample(uv.x, uv.y);
                    const Vector4& mc = meshColors[t.mesh];
                    const Vector4 c{ tex.x * mc.x, tex.y * mc.y, tex.z * mc.z, 1.0f };
                    Vector4& sum = colorSum[index(cx, cy, cz)];
                    sum = Vector4{ sum.x + c.x, sum.y + c.y, sum.z + c.z, sum.w + 1.0f };
                    average = Vector4{ average.x + c.x, average.y + c.y, average.z + c.z, average.w + 1.0f };
                    surface[index(cx, cy, cz)] = 1;
                }
            }
        }
        if (average.w > 0.0f) average = Vector4{ average.x / average.w, average.y / average.w, average.z / average.w, 1.0f };
        else average = Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };

        // ---- 出す格子 ----
        const float total = static_cast<float>(kSamples * kSamples * kSamples);
        const float threshold = (std::clamp)(settings.threshold, 0.0f, 1.0f);
        std::vector<uint8_t> filled(cellCount, 0);
        size_t filledCount = 0;
        for (size_t c = 0; c < cellCount; ++c) {
            const float fraction = insideCount[c] / total;
            if ((threshold <= 0.0f ? insideCount[c] > 0 : fraction >= threshold) || (settings.fillSurface && surface[c])) {
                filled[c] = 1;
                ++filledCount;
            }
        }
        if (filledCount == 0) return fail("nothing filled (threshold too high / model not closed: try fillSurface)");

        // ---- 格子の色 : 面の色が無い格子は、近い格子の色 (無ければ全体の平均) ----
        auto cellColor = [&](int x, int y, int z) {
            for (int r = 0; r <= 2; ++r) {
                Vector4 sum{ 0.0f, 0.0f, 0.0f, 0.0f };
                for (int dz = -r; dz <= r; ++dz) for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
                    const int qx = x + dx, qy = y + dy, qz = z + dz;
                    if (qx < 0 || qy < 0 || qz < 0 || qx >= nx || qy >= ny || qz >= nz) continue;
                    const Vector4& s = colorSum[index(qx, qy, qz)];
                    sum = Vector4{ sum.x + s.x, sum.y + s.y, sum.z + s.z, sum.w + s.w };
                }
                if (sum.w > 0.0f) return Vector4{ sum.x / sum.w, sum.y / sum.w, sum.z / sum.w, 1.0f };
            }
            return average;
        };

        // ---- 色の一覧 (近い色はまとめる) ----
        std::unordered_map<uint32_t, int> paletteIndex;
        std::vector<uint32_t> palette;
        auto colorIndex = [&](const Vector4& c) {
            auto q = [](float v) { return static_cast<uint32_t>((std::clamp)(v, 0.0f, 1.0f) * 255.0f + 0.5f) & 0xF8u; };   // 5 bit ずつ
            const uint32_t key = (q(c.x) << 16) | (q(c.y) << 8) | q(c.z);
            auto it = paletteIndex.find(key);
            if (it != paletteIndex.end()) return it->second;
            const int i = static_cast<int>(palette.size());
            palette.push_back(key);
            paletteIndex.emplace(key, i);
            return i;
        };
        std::vector<int> cellPalette(cellCount, -1);
        for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
            if (filled[index(x, y, z)]) cellPalette[index(x, y, z)] = colorIndex(cellColor(x, y, z));
        }

        // ---- 色の画像 (1 色 = kBlock × kBlock) ----
        const int columns = (std::max)(1, (std::min)(64, static_cast<int>(palette.size())));
        const int rows = static_cast<int>((palette.size() + columns - 1) / columns);
        const int width = columns * kBlock, height = (std::max)(1, rows) * kBlock;
        DirectX::ScratchImage atlas;
        if (FAILED(atlas.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1, 1))) return fail("out of memory");
        const DirectX::Image* img = atlas.GetImage(0, 0, 0);
        for (size_t i = 0; i < palette.size(); ++i) {
            const int bx = static_cast<int>(i % columns) * kBlock, by = static_cast<int>(i / columns) * kBlock;
            const uint32_t c = palette[i];
            for (int y = 0; y < kBlock; ++y) {
                uint8_t* row = img->pixels + static_cast<size_t>(by + y) * img->rowPitch + static_cast<size_t>(bx) * 4;
                for (int x = 0; x < kBlock; ++x) {
                    row[x * 4 + 0] = static_cast<uint8_t>((c >> 16) & 0xFF);
                    row[x * 4 + 1] = static_cast<uint8_t>((c >> 8) & 0xFF);
                    row[x * 4 + 2] = static_cast<uint8_t>(c & 0xFF);
                    row[x * 4 + 3] = 255;
                }
            }
        }
        const std::filesystem::path folder = std::filesystem::path("Library/VoxelCache");
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        char name[32];
        std::snprintf(name, sizeof(name), "%016llx.png", static_cast<unsigned long long>(std::hash<std::string>{}(cacheKey)));
        const std::filesystem::path atlasPath = folder / name;
        if (FAILED(DirectX::SaveToWICFile(*img, DirectX::WIC_FLAGS_NONE, DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), atlasPath.wstring().c_str()))) {
            return fail("cannot write " + atlasPath.generic_string());
        }
        auto paletteUV = [&](int i) {
            const float u = (static_cast<float>(i % columns) * kBlock + kBlock * 0.5f) / width;
            const float v = (static_cast<float>(i / columns) * kBlock + kBlock * 0.5f) / height;
            return Vector2{ u, v };
        };

        // ---- 立方体の、外から見える面だけ ----
        MeshData mesh;
        mesh.material.textureFilePath = atlasPath.generic_string();
        static const int kNormal[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        auto isFilled = [&](int x, int y, int z) {
            return x >= 0 && y >= 0 && z >= 0 && x < nx && y < ny && z < nz && filled[index(x, y, z)];
        };
        for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
            if (!filled[index(x, y, z)]) continue;
            const Vector2 uv = paletteUV(cellPalette[index(x, y, z)]);
            const Vector3 lo{ origin.x + x * cell.x, origin.y + y * cell.y, origin.z + z * cell.z };
            const Vector3 hi{ lo.x + cell.x, lo.y + cell.y, lo.z + cell.z };
            for (int f = 0; f < 6; ++f) {
                if (isFilled(x + kNormal[f][0], y + kNormal[f][1], z + kNormal[f][2])) continue;
                // 面の 4 つの角 (外から見て時計回り : 左手系・表が時計回り)
                Vector3 c[4];
                switch (f) {
                case 0: c[0] = { hi.x, lo.y, lo.z }; c[1] = { hi.x, hi.y, lo.z }; c[2] = { hi.x, hi.y, hi.z }; c[3] = { hi.x, lo.y, hi.z }; break;
                case 1: c[0] = { lo.x, lo.y, hi.z }; c[1] = { lo.x, hi.y, hi.z }; c[2] = { lo.x, hi.y, lo.z }; c[3] = { lo.x, lo.y, lo.z }; break;
                case 2: c[0] = { lo.x, hi.y, lo.z }; c[1] = { lo.x, hi.y, hi.z }; c[2] = { hi.x, hi.y, hi.z }; c[3] = { hi.x, hi.y, lo.z }; break;
                case 3: c[0] = { lo.x, lo.y, hi.z }; c[1] = { lo.x, lo.y, lo.z }; c[2] = { hi.x, lo.y, lo.z }; c[3] = { hi.x, lo.y, hi.z }; break;
                case 4: c[0] = { hi.x, lo.y, hi.z }; c[1] = { hi.x, hi.y, hi.z }; c[2] = { lo.x, hi.y, hi.z }; c[3] = { lo.x, lo.y, hi.z }; break;
                default: c[0] = { lo.x, lo.y, lo.z }; c[1] = { lo.x, hi.y, lo.z }; c[2] = { hi.x, hi.y, lo.z }; c[3] = { hi.x, lo.y, lo.z }; break;
                }
                const Vector3 normal{ static_cast<float>(kNormal[f][0]), static_cast<float>(kNormal[f][1]), static_cast<float>(kNormal[f][2]) };
                for (int k : { 0, 1, 2, 0, 2, 3 }) {
                    VertexData v;
                    v.position = Vector4{ c[k].x, c[k].y, c[k].z, 1.0f };
                    v.texcoord = uv;
                    v.normal = normal;
                    mesh.vertices.push_back(v);
                }
            }
        }
        out = ModelData{};
        out.meshes.push_back(std::move(mesh));
        return true;
    }

} // namespace Voxelizer
} // namespace EGGEngine
