#include "EGGEngine/Model/Fracture.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <random>
#include <tuple>
#include <utility>

namespace EGGEngine {
namespace Fracture {

    namespace {
        constexpr const char* kPrefix = "fracture:";
        constexpr const char* kWhiteTexture = "EngineResources/Primitives/white.png";
        constexpr size_t kCacheLimit = 24;

        // ---- 小さな計算 (Vector3 の演算子に頼らず、ここだけで閉じる) ----
        Vector3 Make(float x, float y, float z) { Vector3 v; v.x = x; v.y = y; v.z = z; return v; }
        Vector3 Pos(const VertexData& v) { return Make(v.position.x, v.position.y, v.position.z); }
        Vector3 Sub(const Vector3& a, const Vector3& b) { return Make(a.x - b.x, a.y - b.y, a.z - b.z); }
        Vector3 AddV(const Vector3& a, const Vector3& b) { return Make(a.x + b.x, a.y + b.y, a.z + b.z); }
        Vector3 Scale(const Vector3& a, float s) { return Make(a.x * s, a.y * s, a.z * s); }
        float DotV(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
        Vector3 CrossV(const Vector3& a, const Vector3& b) {
            return Make(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
        }
        float LengthV(const Vector3& a) { return std::sqrt(DotV(a, a)); }
        Vector3 NormalizeV(const Vector3& a, const Vector3& fallback) {
            const float l = LengthV(a);
            return l > 1e-12f ? Scale(a, 1.0f / l) : fallback;
        }

        VertexData LerpVertex(const VertexData& a, const VertexData& b, float t) {
            VertexData v{};
            v.position.x = a.position.x + (b.position.x - a.position.x) * t;
            v.position.y = a.position.y + (b.position.y - a.position.y) * t;
            v.position.z = a.position.z + (b.position.z - a.position.z) * t;
            v.position.w = 1.0f;
            v.texcoord.x = a.texcoord.x + (b.texcoord.x - a.texcoord.x) * t;
            v.texcoord.y = a.texcoord.y + (b.texcoord.y - a.texcoord.y) * t;
            const Vector3 n = Make(a.normal.x + (b.normal.x - a.normal.x) * t, a.normal.y + (b.normal.y - a.normal.y) * t,
                a.normal.z + (b.normal.z - a.normal.z) * t);
            const Vector3 nn = NormalizeV(n, Make(a.normal.x, a.normal.y, a.normal.z));
            v.normal.x = nn.x; v.normal.y = nn.y; v.normal.z = nn.z;
            return v;
        }

        using Segment = std::pair<Vector3, Vector3>;

        // 切り口 1 つ : 面の上の多角形 (三角形にするのは最後。途中で何度切っても形が崩れないように)
        struct CapPoly {
            Vector3 planeNormal{ 0.0f, 1.0f, 0.0f };   // 切った面の向き
            Vector3 face{ 0.0f, 1.0f, 0.0f };          // この切り口の表の向き (planeNormal か、その逆)
            std::vector<Vector3> points;               // 輪の点 (順番どおり)
        };

        // 切っている途中の破片 : 元のメッシュごとの三角形 (3 頂点ずつ) と、切り口の多角形
        struct Work {
            std::vector<std::vector<VertexData>> meshes;
            std::vector<CapPoly> caps;
            size_t VertexCount() const {
                size_t n = 0;
                for (const auto& c : caps) n += c.points.size();
                for (const auto& m : meshes) n += m.size();
                return n;
            }
        };

        // 面の上に来た点 (count 個) から、切り口の線を 1 本作る。3 つ以上あるときは一番離れた 2 点
        // (面の近くにある角と、そのすぐ横の交わる点、のような時)
        void AddChord(const Vector3* points, int count, std::vector<Segment>* segments) {
            if (!segments || count < 2) return;
            int best0 = -1, best1 = -1;
            float bestLength = 0.0f;
            for (int i = 0; i < count; ++i) {
                for (int j = i + 1; j < count; ++j) {
                    const float l = LengthV(Sub(points[i], points[j]));
                    if (l > bestLength) { bestLength = l; best0 = i; best1 = j; }
                }
            }
            if (best0 >= 0) segments->push_back({ points[best0], points[best1] });
        }

        // 三角形 1 つを、面の表 (sign = +1) か裏 (sign = -1) の側だけ残して切る。残った形 (3 か 4 角形) を三角形にして out へ
        //   segments があれば、面の上に来た 2 点 (切り口の線) を足す
        void ClipTriangle(const VertexData* tri, const float* d, float sign, float eps,
            std::vector<VertexData>& out, std::vector<Segment>* segments) {
            VertexData poly[4];
            int n = 0;
            Vector3 onPlane[4];
            int on = 0;
            for (int i = 0; i < 3; ++i) {
                const int j = (i + 1) % 3;
                const float dc = sign * d[i];
                const float dn = sign * d[j];
                if (dc >= -eps) {
                    if (n < 4) poly[n++] = tri[i];
                    if (std::fabs(dc) <= eps && on < 4) onPlane[on++] = Pos(tri[i]);
                }
                if ((dc > eps && dn < -eps) || (dc < -eps && dn > eps)) {
                    const float t = dc / (dc - dn);
                    const VertexData v = LerpVertex(tri[i], tri[j], t);
                    if (n < 4) poly[n++] = v;
                    if (on < 4) onPlane[on++] = Pos(v);
                }
            }
            for (int k = 1; k + 1 < n; ++k) {
                out.push_back(poly[0]);
                out.push_back(poly[k]);
                out.push_back(poly[k + 1]);
            }
            AddChord(onPlane, on, segments);
        }

        // 切り口の線を、つながった輪にまとめる
        //   近い点 (weld 以内) は同じ点とみなす。格子に丸めると、すぐ近くの点が別の格子に入って
        //   輪が切れることがあるので、実際の距離で調べる
        std::vector<std::vector<Vector3>> BuildLoops(const std::vector<Segment>& segments, float weld) {
            std::vector<std::vector<Vector3>> loops;
            if (segments.empty()) return loops;
            const float w = (std::max)(weld, 1e-7f);
            // 点をまとめる : 互いに weld 以内の点を、つながりごと 1 つにする (順番に関係なくまとまるよう、つないでからまとめる)
            const size_t pointCount = segments.size() * 2;
            auto pointAt = [&](size_t i) -> const Vector3& { return (i % 2 == 0) ? segments[i / 2].first : segments[i / 2].second; };
            std::vector<size_t> parent(pointCount);
            for (size_t i = 0; i < pointCount; ++i) parent[i] = i;
            auto findRoot = [&](size_t i) {
                while (parent[i] != i) { parent[i] = parent[parent[i]]; i = parent[i]; }
                return i;
            };
            using Cell = std::tuple<long long, long long, long long>;
            auto cell = [w](const Vector3& p) {
                return Cell{ static_cast<long long>(std::floor(p.x / w)), static_cast<long long>(std::floor(p.y / w)),
                    static_cast<long long>(std::floor(p.z / w)) };
            };
            std::map<Cell, std::vector<size_t>> grid;       // 探すのを速くする格子 (隣の格子も見る)
            for (size_t i = 0; i < pointCount; ++i) {
                const Vector3& p = pointAt(i);
                const Cell c = cell(p);
                for (long long dx = -1; dx <= 1; ++dx) for (long long dy = -1; dy <= 1; ++dy) for (long long dz = -1; dz <= 1; ++dz) {
                    const auto it = grid.find(Cell{ std::get<0>(c) + dx, std::get<1>(c) + dy, std::get<2>(c) + dz });
                    if (it == grid.end()) continue;
                    for (size_t j : it->second) {
                        if (LengthV(Sub(pointAt(j), p)) <= w) parent[findRoot(i)] = findRoot(j);
                    }
                }
                grid[c].push_back(i);
            }
            // まとまりごとに番号と、代表の点 (最初の点)
            std::vector<Vector3> reps;
            std::map<size_t, int> rootId;
            auto idOf = [&](size_t i) {
                const size_t root = findRoot(i);
                const auto [it, inserted] = rootId.try_emplace(root, static_cast<int>(reps.size()));
                if (inserted) reps.push_back(pointAt(i));
                return it->second;
            };
            std::vector<std::pair<int, int>> edges;
            edges.reserve(segments.size());
            for (size_t s = 0; s < segments.size(); ++s) {
                const int a = idOf(s * 2), b = idOf(s * 2 + 1);
                if (a != b) edges.push_back({ a, b });          // 長さ 0 の線は使わない
            }
            // 点 → その点に触れている線
            std::vector<std::vector<int>> touching(reps.size());
            for (size_t i = 0; i < edges.size(); ++i) {
                touching[static_cast<size_t>(edges[i].first)].push_back(static_cast<int>(i));
                touching[static_cast<size_t>(edges[i].second)].push_back(static_cast<int>(i));
            }
            std::vector<bool> used(edges.size(), false);
            for (size_t start = 0; start < edges.size(); ++start) {
                if (used[start]) continue;
                used[start] = true;
                std::vector<int> ids{ edges[start].first, edges[start].second };
                const int first = edges[start].first;
                int current = edges[start].second;
                for (size_t guard = 0; guard < edges.size() + 1 && current != first; ++guard) {
                    int next = -1;
                    for (int e : touching[static_cast<size_t>(current)]) if (!used[static_cast<size_t>(e)]) { next = e; break; }
                    if (next < 0) break;            // 閉じていない (板の切り口など)
                    used[static_cast<size_t>(next)] = true;
                    const auto& edge = edges[static_cast<size_t>(next)];
                    current = edge.first == current ? edge.second : edge.first;
                    if (current != first) ids.push_back(current);
                }
                if (ids.size() < 3) continue;
                std::vector<Vector3> loop;
                loop.reserve(ids.size());
                for (int id : ids) loop.push_back(reps[static_cast<size_t>(id)]);
                loops.push_back(std::move(loop));
            }
            return loops;
        }

        // 輪 (面の上の多角形) を三角形にする。結果は三角形の頂点 3 つずつ ((b-a)×(c-a) が normal の向き)
        //   ・出っ張りだけの輪 (箱・球などを切った切り口はいつもこれ) : 輪の真ん中に点を足して扇形にする
        //     輪の点を全部使い、3 点が一直線の所でも面積の無い三角形を作らないので、隣の面と辺がぴったりそろう
        //   ・へこみのある輪 : 耳切り法 (へこみのある形を切ったとき)
        std::vector<Vector3> Triangulate(const std::vector<Vector3>& loopIn, const Vector3& normal, float weld) {
            std::vector<Vector3> out;
            // 重なった点 (輪をつなぐときに同じ点とみなした距離 weld 以内) を外す。細かいジグザグで、出っ張りだけの輪を
            // へこみありと見間違えないように
            std::vector<Vector3> loop;
            for (const Vector3& p : loopIn) {
                if (!loop.empty() && LengthV(Sub(p, loop.back())) <= weld) continue;
                loop.push_back(p);
            }
            while (loop.size() > 1 && LengthV(Sub(loop.front(), loop.back())) <= weld) loop.pop_back();
            const int n = static_cast<int>(loop.size());
            if (n < 3) return out;
            const Vector3 t1 = NormalizeV(std::fabs(normal.y) < 0.9f ? CrossV(Make(0, 1, 0), normal) : CrossV(Make(1, 0, 0), normal), Make(1, 0, 0));
            const Vector3 t2 = CrossV(normal, t1);
            std::vector<float> x(n), y(n);
            for (int i = 0; i < n; ++i) { x[i] = DotV(loop[i], t1); y[i] = DotV(loop[i], t2); }
            float area = 0.0f;
            for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; area += x[i] * y[j] - x[j] * y[i]; }
            std::vector<int> idx;
            idx.reserve(n);
            for (int i = 0; i < n; ++i) idx.push_back(area >= 0.0f ? i : n - 1 - i);    // 左回りにそろえる
            auto cross2 = [&](int a, int b, int c) { return (x[b] - x[a]) * (y[c] - y[a]) - (y[b] - y[a]) * (x[c] - x[a]); };
            auto emit = [&](const Vector3& a, const Vector3& b, const Vector3& c) { out.push_back(a); out.push_back(b); out.push_back(c); };

            // 出っ張りだけか (一直線の所は出っ張り扱い)
            const float tolerance = weld;
            bool convex = true;
            for (int i = 0; i < n && convex; ++i) {
                const int a = idx[(i + n - 1) % n], b = idx[i], c = idx[(i + 1) % n];
                const float len = std::sqrt((x[c] - x[a]) * (x[c] - x[a]) + (y[c] - y[a]) * (y[c] - y[a]));
                if (cross2(a, b, c) < -tolerance * (std::max)(len, weld)) convex = false;
            }
            if (convex) {
                Vector3 center = Make(0, 0, 0);
                for (const Vector3& p : loop) center = AddV(center, p);
                center = Scale(center, 1.0f / static_cast<float>(n));
                for (int i = 0; i < n; ++i) {
                    const int a = idx[i], b = idx[(i + 1) % n];
                    emit(center, loop[a], loop[b]);
                }
                return out;
            }

            // 耳切り法
            auto inside = [&](int p, int a, int b, int c) {
                return cross2(a, b, p) > 0.0f && cross2(b, c, p) > 0.0f && cross2(c, a, p) > 0.0f;
            };
            int guard = 0;
            while (idx.size() > 3 && guard++ < n * n + 8) {
                bool cut = false;
                const int m = static_cast<int>(idx.size());
                for (int i = 0; i < m; ++i) {
                    const int a = idx[(i + m - 1) % m], b = idx[i], c = idx[(i + 1) % m];
                    if (cross2(a, b, c) <= 0.0f) continue;              // へこんでいる角 (と一直線) は耳ではない
                    bool contains = false;
                    for (int k = 0; k < m && !contains; ++k) {
                        const int p = idx[k];
                        if (p == a || p == b || p == c) continue;
                        contains = inside(p, a, b, c);
                    }
                    if (contains) continue;
                    emit(loop[a], loop[b], loop[c]);
                    idx.erase(idx.begin() + i);
                    cut = true;
                    break;
                }
                if (!cut) break;            // 耳が見つからない (自分と交わる輪など) : 残りは扇形で埋める
            }
            for (size_t i = 1; i + 1 < idx.size(); ++i) emit(loop[idx[0]], loop[idx[i]], loop[idx[i + 1]]);
            return out;
        }

        // 切り口の多角形を三角形にする
        void AddCap(const CapPoly& cap, float weld, std::vector<VertexData>& out) {
            const Vector3& planeNormal = cap.planeNormal;
            const Vector3 t1 = NormalizeV(std::fabs(planeNormal.y) < 0.9f ? CrossV(Make(0, 1, 0), planeNormal) : CrossV(Make(1, 0, 0), planeNormal), Make(1, 0, 0));
            const Vector3 t2 = CrossV(planeNormal, t1);
            auto vertex = [&](const Vector3& p) {
                VertexData v{};
                v.position.x = p.x; v.position.y = p.y; v.position.z = p.z; v.position.w = 1.0f;
                v.texcoord.x = DotV(p, t1);
                v.texcoord.y = DotV(p, t2);
                v.normal.x = cap.face.x; v.normal.y = cap.face.y; v.normal.z = cap.face.z;
                return v;
            };
            // Triangulate は (b-a)×(c-a) が planeNormal の向き。エンジンでは「(b-a)×(c-a) が面の外向き」が表なので、
            // face が planeNormal と逆なら全部の三角形を裏返す
            const bool flip = DotV(cap.face, planeNormal) < 0.0f;
            const std::vector<Vector3> tris = Triangulate(cap.points, planeNormal, weld);
            for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                const Vector3& a = tris[i];
                Vector3 b = tris[i + 1];
                Vector3 c = tris[i + 2];
                if (flip) std::swap(b, c);
                out.push_back(vertex(a));
                out.push_back(vertex(b));
                out.push_back(vertex(c));
            }
        }

        // 切り口の多角形を、面の表と裏に分ける。またいでいれば切って、面の上に来た 2 点を切り口の線にする
        void SplitCaps(const std::vector<CapPoly>& caps, const Plane& plane, float eps,
            std::vector<CapPoly>& front, std::vector<CapPoly>& back, std::vector<Segment>& segments) {
            for (const CapPoly& cap : caps) {
                const size_t n = cap.points.size();
                if (n < 3) continue;
                std::vector<float> d(n);
                bool anyFront = false, anyBack = false;
                for (size_t i = 0; i < n; ++i) {
                    d[i] = DotV(Sub(cap.points[i], plane.point), plane.normal);
                    if (d[i] > eps) anyFront = true;
                    if (d[i] < -eps) anyBack = true;
                }
                if (!anyBack) {
                    front.push_back(cap);
                    // 辺が面にぴったり乗っている : その辺も切り口の線
                    for (size_t i = 0; i < n; ++i) {
                        const size_t j = (i + 1) % n;
                        if (anyFront && std::fabs(d[i]) <= eps && std::fabs(d[j]) <= eps) segments.push_back({ cap.points[i], cap.points[j] });
                    }
                    continue;
                }
                if (!anyFront) { back.push_back(cap); continue; }
                CapPoly f = cap, b = cap;
                f.points.clear();
                b.points.clear();
                std::vector<Vector3> onList;
                for (size_t i = 0; i < n; ++i) {
                    const size_t j = (i + 1) % n;
                    const Vector3& p = cap.points[i];
                    const Vector3& q = cap.points[j];
                    if (d[i] >= -eps) f.points.push_back(p);
                    if (d[i] <= eps) b.points.push_back(p);
                    if (std::fabs(d[i]) <= eps) onList.push_back(p);
                    if ((d[i] > eps && d[j] < -eps) || (d[i] < -eps && d[j] > eps)) {
                        const float t = d[i] / (d[i] - d[j]);
                        const Vector3 x = AddV(p, Scale(Sub(q, p), t));
                        f.points.push_back(x);
                        b.points.push_back(x);
                        onList.push_back(x);
                    }
                }
                if (f.points.size() >= 3) front.push_back(std::move(f));
                if (b.points.size() >= 3) back.push_back(std::move(b));
                AddChord(onList.data(), static_cast<int>(onList.size()), &segments);
            }
        }

        // 三角形の列を、面の表と裏に分ける。segments に切り口の線を足す (表側の三角形から集める)
        void SplitList(const std::vector<VertexData>& list, const Plane& plane, float eps,
            std::vector<VertexData>& front, std::vector<VertexData>& back, std::vector<Segment>& segments) {
            for (size_t i = 0; i + 2 < list.size(); i += 3) {
                const VertexData* tri = &list[i];
                float d[3];
                int onCount = 0;
                for (int k = 0; k < 3; ++k) {
                    d[k] = DotV(Sub(Pos(tri[k]), plane.point), plane.normal);
                    if (std::fabs(d[k]) <= eps) ++onCount;
                }
                const bool allFront = d[0] >= -eps && d[1] >= -eps && d[2] >= -eps;
                const bool allBack = d[0] <= eps && d[1] <= eps && d[2] <= eps;
                // 面積の無い三角形 (切り口の 3 点が一直線の所) は形には残すが、切り口の線は出さない
                //   (隣の三角形と同じ線を 2 回出して、切り口の輪をつなぎ間違えるため)
                const float area2 = LengthV(CrossV(Sub(Pos(tri[1]), Pos(tri[0])), Sub(Pos(tri[2]), Pos(tri[0]))));
                std::vector<Segment>* seg = area2 > eps * eps ? &segments : nullptr;
                if (allFront) {
                    front.insert(front.end(), tri, tri + 3);
                    // 辺が面にぴったり乗っている (球の赤道で切ったときなど) : その辺も切り口の線
                    if (onCount == 2 && !allBack && seg) {
                        Vector3 p[2];
                        int c = 0;
                        for (int k = 0; k < 3; ++k) if (std::fabs(d[k]) <= eps) p[c++] = Pos(tri[k]);
                        segments.push_back({ p[0], p[1] });
                    }
                } else if (allBack) {
                    back.insert(back.end(), tri, tri + 3);
                } else {
                    ClipTriangle(tri, d, 1.0f, eps, front, seg);
                    ClipTriangle(tri, d, -1.0f, eps, back, nullptr);
                }
            }
        }

        // 破片 1 つを、面で 2 つに切る。片側が空なら false (切らない)
        bool SplitWork(const Work& in, const Plane& plane, bool cap, float eps, Work& front, Work& back) {
            front.meshes.assign(in.meshes.size(), {});
            back.meshes.assign(in.meshes.size(), {});
            front.caps.clear();
            back.caps.clear();
            std::vector<Segment> segments;
            for (size_t m = 0; m < in.meshes.size(); ++m) SplitList(in.meshes[m], plane, eps, front.meshes[m], back.meshes[m], segments);
            SplitCaps(in.caps, plane, eps, front.caps, back.caps, segments);
            if (front.VertexCount() == 0 || back.VertexCount() == 0) return false;
            if (cap) {
                const float weld = eps * 2.0f;
                for (const std::vector<Vector3>& loop : BuildLoops(segments, weld)) {
                    // 表側の破片の切り口は、裏 (-normal) を向く。裏側の破片は表 (+normal) を向く
                    CapPoly f;
                    f.planeNormal = plane.normal;
                    f.face = Scale(plane.normal, -1.0f);
                    f.points = loop;
                    CapPoly b = f;
                    b.face = plane.normal;
                    front.caps.push_back(std::move(f));
                    back.caps.push_back(std::move(b));
                }
            }
            return true;
        }

        void AppendFloat(std::string& s, float v) {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.6g", static_cast<double>(v));
            s += buffer;
        }

        std::string SettingsString(const Settings& settings) {
            std::string s = settings.cap ? "1;" : "0;";
            const float c[4] = { settings.capColor.x, settings.capColor.y, settings.capColor.z, settings.capColor.w };
            for (int i = 0; i < 4; ++i) { if (i) s += ","; AppendFloat(s, c[i]); }
            s += ";";
            const size_t count = (std::min)(settings.planes.size(), static_cast<size_t>(kMaxPlanes));
            for (size_t i = 0; i < count; ++i) {
                if (i) s += "/";
                const Plane& p = settings.planes[i];
                const float v[6] = { p.point.x, p.point.y, p.point.z, p.normal.x, p.normal.y, p.normal.z };
                for (int k = 0; k < 6; ++k) { if (k) s += ","; AppendFloat(s, v[k]); }
            }
            return s;
        }

        // ',' 区切りの数を count 個読む。読めた数を返す
        int ReadFloats(const char*& p, float* out, int count) {
            int n = 0;
            while (n < count) {
                char* end = nullptr;
                const float v = std::strtof(p, &end);
                if (end == p) break;
                out[n++] = v;
                p = end;
                if (*p == ',') ++p;
                else break;
            }
            return n;
        }

        struct CacheEntry { std::vector<Piece> pieces; };
        std::map<std::string, CacheEntry>& Cache() { static std::map<std::string, CacheEntry> c; return c; }
        std::deque<std::string>& CacheOrder() { static std::deque<std::string> d; return d; }
    }

    // ============================================================
    //  パス
    // ============================================================
    bool IsFracturePath(const std::string& path) { return path.rfind(kPrefix, 0) == 0; }

    std::string MakePiecePath(const std::string& innerPath, const Settings& settings, int piece) {
        return std::string(kPrefix) + "p" + std::to_string(piece) + ";" + SettingsString(settings) + "|" + innerPath;
    }

    std::string MakePreviewPath(const std::string& innerPath, const Settings& settings, float spread) {
        std::string s = std::string(kPrefix) + "v";
        AppendFloat(s, spread);
        return s + ";" + SettingsString(settings) + "|" + innerPath;
    }

    bool ParsePath(const std::string& path, PathInfo& out) {
        if (!IsFracturePath(path)) return false;
        const size_t bar = path.find('|');
        if (bar == std::string::npos) return false;
        out = PathInfo{};
        out.inner = path.substr(bar + 1);
        const std::string head = path.substr(std::strlen(kPrefix), bar - std::strlen(kPrefix));
        const char* p = head.c_str();
        // 破片の番号 / プレビュー
        if (*p == 'p') {
            out.piece = std::atoi(p + 1);
        } else if (*p == 'v') {
            out.piece = -1;
            out.spread = std::strtof(p + 1, nullptr);
        } else {
            return false;
        }
        p = std::strchr(p, ';');
        if (!p) return false;
        ++p;
        out.settings.cap = (*p == '1');
        p = std::strchr(p, ';');
        if (!p) return false;
        ++p;
        float c[4] = { 0, 0, 0, 0 };
        ReadFloats(p, c, 4);
        out.settings.capColor = Vector4{ c[0], c[1], c[2], c[3] };
        p = std::strchr(p, ';');
        if (!p) return false;
        ++p;
        while (*p) {
            float v[6] = { 0, 0, 0, 0, 1, 0 };
            if (ReadFloats(p, v, 6) < 6) break;
            Plane plane;
            plane.point = Make(v[0], v[1], v[2]);
            plane.normal = NormalizeV(Make(v[3], v[4], v[5]), Make(0, 1, 0));
            out.settings.planes.push_back(plane);
            if (*p == '/') ++p;
            else break;
        }
        return true;
    }

    std::string PiecesKey(const std::string& path) {
        if (!IsFracturePath(path)) return path;
        const size_t semicolon = path.find(';');
        if (semicolon == std::string::npos) return path;
        return std::string(kPrefix) + path.substr(semicolon + 1);
    }

    // ============================================================
    //  切る
    // ============================================================
    std::vector<Piece> Build(const Source& source, const Settings& settings) {
        std::vector<Piece> pieces;
        if (!source.data) return pieces;

        // 元の三角形 (Root の行列を焼き込む)
        bool identity = true;
        const Matrix4x4 id = Matrix4x4::MakeIdentity();
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) if (std::fabs(source.root.m[r][c] - id.m[r][c]) > 1e-6f) identity = false;
        const Matrix4x4 normalMatrix = identity ? id : Matrix4x4::Transpose(Matrix4x4::Inverse(source.root));
        Work base;
        base.meshes.resize(source.data->meshes.size());
        Vector3 mn = Make(1e30f, 1e30f, 1e30f), mx = Make(-1e30f, -1e30f, -1e30f);
        for (size_t m = 0; m < source.data->meshes.size(); ++m) {
            const auto& verts = source.data->meshes[m].vertices;
            auto& outVerts = base.meshes[m];
            outVerts.reserve(verts.size() - verts.size() % 3);
            for (size_t i = 0; i + 2 < verts.size(); i += 3) {
                for (int k = 0; k < 3; ++k) {
                    VertexData v = verts[i + k];
                    if (!identity) {
                        const Vector3 p = Matrix4x4::Transform(Pos(v), source.root);
                        const Vector3 n = NormalizeV(Matrix4x4::TransformNormal(Make(v.normal.x, v.normal.y, v.normal.z), normalMatrix),
                            Make(v.normal.x, v.normal.y, v.normal.z));
                        v.position.x = p.x; v.position.y = p.y; v.position.z = p.z; v.position.w = 1.0f;
                        v.normal.x = n.x; v.normal.y = n.y; v.normal.z = n.z;
                    }
                    const Vector3 p = Pos(v);
                    mn = Make((std::min)(mn.x, p.x), (std::min)(mn.y, p.y), (std::min)(mn.z, p.z));
                    mx = Make((std::max)(mx.x, p.x), (std::max)(mx.y, p.y), (std::max)(mx.z, p.z));
                    outVerts.push_back(v);
                }
            }
        }
        if (base.VertexCount() == 0) return pieces;
        const float size = (std::max)(LengthV(Sub(mx, mn)), 1e-4f);
        const float eps = size * 1e-5f;

        // 面を 1 枚ずつ当てる
        std::vector<Work> works{ base };
        const size_t planeCount = (std::min)(settings.planes.size(), static_cast<size_t>(kMaxPlanes));
        for (size_t pi = 0; pi < planeCount; ++pi) {
            Plane plane = settings.planes[pi];
            if (LengthV(plane.normal) < 1e-6f) continue;
            plane.normal = NormalizeV(plane.normal, Make(0, 1, 0));
            std::vector<Work> next;
            next.reserve(works.size() * 2);
            for (const Work& w : works) {
                Work front, back;
                if (SplitWork(w, plane, settings.cap, eps, front, back)) {
                    next.push_back(std::move(front));
                    next.push_back(std::move(back));
                } else {
                    next.push_back(w);
                }
            }
            works = std::move(next);
        }

        // 破片にする (中心を 0 にずらす)
        for (const Work& w : works) {
            if (w.VertexCount() == 0) continue;
            Vector3 pmn = Make(1e30f, 1e30f, 1e30f), pmx = Make(-1e30f, -1e30f, -1e30f);
            auto grow = [&](const std::vector<VertexData>& list) {
                for (const VertexData& v : list) {
                    const Vector3 p = Pos(v);
                    pmn = Make((std::min)(pmn.x, p.x), (std::min)(pmn.y, p.y), (std::min)(pmn.z, p.z));
                    pmx = Make((std::max)(pmx.x, p.x), (std::max)(pmx.y, p.y), (std::max)(pmx.z, p.z));
                }
            };
            // 切り口を三角形にする (ここで初めて)
            std::vector<VertexData> capTriangles;
            for (const CapPoly& cap : w.caps) AddCap(cap, eps * 2.0f, capTriangles);
            for (const auto& m : w.meshes) grow(m);
            grow(capTriangles);
            Piece piece;
            piece.center = Scale(AddV(pmn, pmx), 0.5f);
            piece.halfSize = Scale(Sub(pmx, pmn), 0.5f);
            auto shifted = [&](const std::vector<VertexData>& list) {
                std::vector<VertexData> out = list;
                for (VertexData& v : out) {
                    v.position.x -= piece.center.x;
                    v.position.y -= piece.center.y;
                    v.position.z -= piece.center.z;
                }
                return out;
            };
            for (size_t m = 0; m < w.meshes.size(); ++m) {
                if (w.meshes[m].empty()) continue;
                MeshData mesh;
                mesh.vertices = shifted(w.meshes[m]);
                if (m < source.materials.size()) mesh.material = source.materials[m];
                piece.data.meshes.push_back(std::move(mesh));
                piece.meshSource.push_back(static_cast<int>(m));
            }
            if (!capTriangles.empty()) {
                MeshData mesh;
                mesh.vertices = shifted(capTriangles);
                mesh.material.textureFilePath = kWhiteTexture;
                if (settings.capColor.w > 0.0f) {
                    mesh.material.color = settings.capColor;
                } else if (!source.materials.empty()) {
                    mesh.material.color = source.materials[0].color;     // 元の面と同じ色 (テクスチャは使わない)
                }
                piece.data.meshes.push_back(std::move(mesh));
                piece.meshSource.push_back(-1);
            }
            pieces.push_back(std::move(piece));
        }
        return pieces;
    }

    const std::vector<Piece>& GetPieces(const std::string& key, const Source& source, const Settings& settings) {
        auto& cache = Cache();
        auto it = cache.find(key);
        if (it != cache.end()) return it->second.pieces;
        auto& order = CacheOrder();
        while (cache.size() >= kCacheLimit && !order.empty()) {
            cache.erase(order.front());
            order.pop_front();
        }
        CacheEntry entry;
        entry.pieces = Build(source, settings);
        order.push_back(key);
        return cache.emplace(key, std::move(entry)).first->second.pieces;
    }

    void ClearCache() {
        Cache().clear();
        CacheOrder().clear();
    }

    ModelData BuildPreview(const std::vector<Piece>& pieces, float spread) {
        ModelData out;
        if (pieces.empty()) return out;
        // 全体の中心と大きさ
        Vector3 mn = Make(1e30f, 1e30f, 1e30f), mx = Make(-1e30f, -1e30f, -1e30f);
        for (const Piece& p : pieces) {
            const Vector3 a = Sub(p.center, p.halfSize), b = AddV(p.center, p.halfSize);
            mn = Make((std::min)(mn.x, a.x), (std::min)(mn.y, a.y), (std::min)(mn.z, a.z));
            mx = Make((std::max)(mx.x, b.x), (std::max)(mx.y, b.y), (std::max)(mx.z, b.z));
        }
        const Vector3 whole = Scale(AddV(mn, mx), 0.5f);
        const float size = LengthV(Sub(mx, mn)) * 0.5f;
        // 元のメッシュの番号 (と切り口) ごとに 1 つのメッシュにまとめる
        std::map<int, size_t> slot;
        for (const Piece& p : pieces) {
            const Vector3 away = NormalizeV(Sub(p.center, whole), Make(0, 0, 0));
            const Vector3 offset = AddV(p.center, Scale(away, spread * size));
            for (size_t m = 0; m < p.data.meshes.size(); ++m) {
                const int source = m < p.meshSource.size() ? p.meshSource[m] : 0;
                auto [it, inserted] = slot.try_emplace(source, out.meshes.size());
                if (inserted) {
                    MeshData mesh;
                    mesh.material = p.data.meshes[m].material;
                    out.meshes.push_back(std::move(mesh));
                }
                auto& dst = out.meshes[it->second].vertices;
                for (VertexData v : p.data.meshes[m].vertices) {
                    v.position.x += offset.x;
                    v.position.y += offset.y;
                    v.position.z += offset.z;
                    dst.push_back(v);
                }
            }
        }
        return out;
    }

    std::vector<Plane> RandomPlanes(int count, const Vector3& center, float jitter, unsigned int seed) {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        std::vector<Plane> planes;
        for (int i = 0; i < count; ++i) {
            Vector3 n;
            do { n = Make(u(rng), u(rng), u(rng)); } while (DotV(n, n) > 1.0f || DotV(n, n) < 1e-4f);
            Plane p;
            p.normal = NormalizeV(n, Make(0, 1, 0));
            p.point = AddV(center, Make(u(rng) * jitter, u(rng) * jitter, u(rng) * jitter));
            planes.push_back(p);
        }
        return planes;
    }

} // namespace Fracture
} // namespace EGGEngine
