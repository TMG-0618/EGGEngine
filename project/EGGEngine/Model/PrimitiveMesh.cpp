#include "EGGEngine/Model/PrimitiveMesh.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace EGGEngine {
namespace PrimitiveMesh {

    namespace {
        using Kind = ParamDef::Kind;
        constexpr float kPi = 3.14159265358979f;
        constexpr float kDegToRad = kPi / 180.0f;

        // ---- 設定の部品 ----
        ParamDef Length(const char* key, const char* label, float value, const char* help) {
            return { key, label, Kind::Float, value, 0.001f, 1000.0f, 0.01f, help };
        }
        ParamDef Angle(const char* key, const char* label, float value, float min, float max, const char* help) {
            return { key, label, Kind::Float, value, min, max, 1.0f, help };
        }
        ParamDef Count(const char* key, const char* label, float value, float min, float max, const char* help) {
            return { key, label, Kind::Int, value, min, max, 0.2f, help };
        }
        ParamDef Ratio(const char* key, const char* label, float value, const char* help) {
            return { key, label, Kind::Float, value, 0.0f, 1.0f, 0.005f, help };
        }
        ParamDef Flag(const char* key, const char* label, bool value, const char* help) {
            return { key, label, Kind::Bool, value ? 1.0f : 0.0f, 0.0f, 1.0f, 0.0f, help };
        }
        const char* kDoubleSidedHelp = "裏からも見えるようにする (裏側にも面を作る)";
        const char* kPivotBottomHelp = "原点を底にする (地面に置きやすい)。オフなら真ん中";
        const char* kArcHelp = "ぐるっと何度分作るか (360 で一周。180 で半分、90 で 4 分の 1 の扇形)";
        const char* kStartHelp = "扇形を始める角度 (arc が 360 未満のとき、どこから作るか)";

        // ---- 形を組み立てる ----
        struct Builder {
            RawMesh mesh;
            uint32_t Vertex(const Vector3& p, const Vector3& n, const Vector2& uv) {
                mesh.positions.push_back(p);
                mesh.normals.push_back(n);
                mesh.texcoords.push_back(uv);
                return static_cast<uint32_t>(mesh.positions.size() - 1);
            }
            // 三角形。頂点の法線と面の向きが合うように、頂点の順を自動で決める (左回りが表)
            void Triangle(uint32_t a, uint32_t b, uint32_t c) {
                const Vector3& pa = mesh.positions[a];
                const Vector3& pb = mesh.positions[b];
                const Vector3& pc = mesh.positions[c];
                const Vector3 u{ pb.x - pa.x, pb.y - pa.y, pb.z - pa.z };
                const Vector3 w{ pc.x - pa.x, pc.y - pa.y, pc.z - pa.z };
                const Vector3 face{ u.y * w.z - u.z * w.y, u.z * w.x - u.x * w.z, u.x * w.y - u.y * w.x };
                if (face.x * face.x + face.y * face.y + face.z * face.z < 1e-14f) return;     // つぶれた三角形は作らない
                const Vector3& na = mesh.normals[a];
                const Vector3& nb = mesh.normals[b];
                const Vector3& nc = mesh.normals[c];
                const float facing = face.x * (na.x + nb.x + nc.x) + face.y * (na.y + nb.y + nc.y) + face.z * (na.z + nb.z + nc.z);
                mesh.triangles.push_back(a);
                mesh.triangles.push_back(facing >= 0.0f ? b : c);
                mesh.triangles.push_back(facing >= 0.0f ? c : b);
            }
            void Quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { Triangle(a, b, c); Triangle(a, c, d); }
            // 今までの面に、裏向きの面を足す (テクスチャが裏から見ても左右反転しないよう、U を反転する)
            void AddBackFaces() {
                const size_t vertexCount = mesh.positions.size();
                const size_t triangleCount = mesh.triangles.size();
                mesh.frontTriangleCount = triangleCount / 3;
                for (size_t i = 0; i < vertexCount; ++i) {
                    const Vector3 p = mesh.positions[i];
                    const Vector3 n = mesh.normals[i];
                    const Vector2 uv = mesh.texcoords[i];
                    Vertex(p, Vector3{ -n.x, -n.y, -n.z }, Vector2{ 1.0f - uv.x, uv.y });
                }
                const uint32_t offset = static_cast<uint32_t>(vertexCount);
                for (size_t i = 0; i < triangleCount; i += 3) {
                    mesh.triangles.push_back(mesh.triangles[i] + offset);
                    mesh.triangles.push_back(mesh.triangles[i + 2] + offset);
                    mesh.triangles.push_back(mesh.triangles[i + 1] + offset);
                }
            }
            // y の高さの円 (ふた)。up = 上向き。UV は上から見た平面 (X が U、奥 (-Z) が V)
            void Disc(float y, float radius, int segments, bool up, float start = 0.0f, float arc = 2.0f * kPi) {
                const Vector3 n{ 0.0f, up ? 1.0f : -1.0f, 0.0f };
                const uint32_t center = Vertex(Vector3{ 0.0f, y, 0.0f }, n, Vector2{ 0.5f, 0.5f });
                const bool full = arc >= 2.0f * kPi - 1e-4f;
                const int points = full ? segments : segments + 1;
                std::vector<uint32_t> ring;
                for (int i = 0; i < points; ++i) {
                    const float a = start + arc * i / segments;
                    const float c = std::cos(a), s = std::sin(a);
                    ring.push_back(Vertex(Vector3{ radius * c, y, radius * s }, n, Vector2{ 0.5f + 0.5f * c, 0.5f - 0.5f * s }));
                }
                for (int i = 0; i < segments; ++i) Triangle(center, ring[i], ring[(i + 1) % points]);
            }
        };

        Vector3 Normalize(const Vector3& v) {
            const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return l > 1e-9f ? Vector3{ v.x / l, v.y / l, v.z / l } : Vector3{ 0.0f, 1.0f, 0.0f };
        }

        int AsInt(float v) { return static_cast<int>(std::lround(v)); }

        // 扇形の分割数 : 一周の分割数を、arc の割合だけ使う (最低 1)
        int ArcSegments(int segments, float arcDegrees) {
            return (std::max)(1, static_cast<int>(std::lround(segments * arcDegrees / 360.0f)));
        }

        // ---- 形ごと ----
        void BuildPlane(Builder& b, const Spec& s) {
            const float w = s.Get("width"), d = s.Get("depth");
            const int n = AsInt(s.Get("subdivisions"));
            std::vector<uint32_t> grid;
            for (int j = 0; j <= n; ++j) for (int i = 0; i <= n; ++i) {
                const float u = static_cast<float>(i) / n, v = static_cast<float>(j) / n;
                grid.push_back(b.Vertex(Vector3{ -0.5f * w + w * u, 0.0f, 0.5f * d - d * v }, Vector3{ 0.0f, 1.0f, 0.0f }, Vector2{ u, v }));
            }
            auto at = [&](int i, int j) { return grid[static_cast<size_t>(j) * (n + 1) + i]; };
            for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) b.Quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        void BuildCircle(Builder& b, const Spec& s) {
            const float arc = s.Get("arc");
            b.Disc(0.0f, s.Get("radius"), ArcSegments(AsInt(s.Get("segments")), arc), true, s.Get("startAngle") * kDegToRad, arc * kDegToRad);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        // Ring : U = 円周に沿って 0〜1、V = 内側 0 〜 外側 1 (横長のグラデーション画像で衝撃波の輪になる)
        void BuildRing(Builder& b, const Spec& s) {
            const float outer = s.Get("outerRadius"), inner = s.Get("innerRadius");
            const float arc = s.Get("arc") * kDegToRad, start = s.Get("startAngle") * kDegToRad;
            const int n = ArcSegments(AsInt(s.Get("segments")), s.Get("arc"));
            std::vector<uint32_t> o, in;
            for (int i = 0; i <= n; ++i) {
                const float a = start + arc * i / n, c = std::cos(a), sn = std::sin(a), u = static_cast<float>(i) / n;
                o.push_back(b.Vertex(Vector3{ outer * c, 0.0f, outer * sn }, Vector3{ 0.0f, 1.0f, 0.0f }, Vector2{ u, 1.0f }));
                in.push_back(b.Vertex(Vector3{ inner * c, 0.0f, inner * sn }, Vector3{ 0.0f, 1.0f, 0.0f }, Vector2{ u, 0.0f }));
            }
            for (int i = 0; i < n; ++i) b.Quad(in[i], o[i], o[i + 1], in[i + 1]);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        // Sphere : U = 経度 0〜1、V = 下 0 〜 上 1 (正距円筒図法の画像がそのまま貼れる)
        void BuildSphere(Builder& b, const Spec& s) {
            const float r = s.Get("radius");
            const float arc = s.Get("arc") * kDegToRad, start = s.Get("startAngle") * kDegToRad;
            const float coverage = s.Get("coverage") * kDegToRad;     // 上から何度まで作るか (180 で全部、90 で上半分)
            const int seg = ArcSegments(AsInt(s.Get("segments")), s.Get("arc"));
            const int rings = (std::max)(1, static_cast<int>(std::lround(AsInt(s.Get("rings")) * s.Get("coverage") / 180.0f)));
            std::vector<uint32_t> grid;
            for (int j = 0; j <= rings; ++j) {
                const float th = coverage * j / rings;
                for (int i = 0; i <= seg; ++i) {
                    const float ph = start + arc * i / seg;
                    const Vector3 n{ std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph) };
                    grid.push_back(b.Vertex(Vector3{ r * n.x, r * n.y, r * n.z }, n,
                        Vector2{ static_cast<float>(i) / seg, 1.0f - th / kPi }));
                }
            }
            auto at = [&](int i, int j) { return grid[static_cast<size_t>(j) * (seg + 1) + i]; };
            for (int j = 0; j < rings; ++j) for (int i = 0; i < seg; ++i) {
                // 極の行は 1 枚だけ (もう 1 枚はつぶれるので Triangle が捨てる)
                b.Triangle(at(i, j), at(i + 1, j), at(i + 1, j + 1));
                b.Triangle(at(i, j), at(i + 1, j + 1), at(i, j + 1));
            }
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        void BuildTorus(Builder& b, const Spec& s) {
            const float R = s.Get("radius"), r = s.Get("tube");
            const float arc = s.Get("arc") * kDegToRad, start = s.Get("startAngle") * kDegToRad;
            const int seg = ArcSegments(AsInt(s.Get("segments")), s.Get("arc")), sides = AsInt(s.Get("sides"));
            std::vector<uint32_t> grid;
            for (int j = 0; j <= sides; ++j) {
                const float t = 2.0f * kPi * j / sides;
                for (int i = 0; i <= seg; ++i) {
                    const float p = start + arc * i / seg;
                    const Vector3 n{ std::cos(t) * std::cos(p), std::sin(t), std::cos(t) * std::sin(p) };
                    const Vector3 pos{ (R + r * std::cos(t)) * std::cos(p), r * std::sin(t), (R + r * std::cos(t)) * std::sin(p) };
                    grid.push_back(b.Vertex(pos, n, Vector2{ static_cast<float>(i) / seg, static_cast<float>(j) / sides }));
                }
            }
            auto at = [&](int i, int j) { return grid[static_cast<size_t>(j) * (seg + 1) + i]; };
            for (int j = 0; j < sides; ++j) for (int i = 0; i < seg; ++i) b.Quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
        }

        // 側面 (上下で半径が違ってよい)。U = 円周に沿って 0〜1、V = 下 0 〜 上 1
        void Side(Builder& b, float bottomRadius, float topRadius, float y0, float y1, int seg, float start, float arc) {
            const float slope = (bottomRadius - topRadius) / (std::max)(y1 - y0, 1e-5f);
            std::vector<uint32_t> bottom, top;
            for (int i = 0; i <= seg; ++i) {
                const float a = start + arc * i / seg, u = static_cast<float>(i) / seg;
                const float c = std::cos(a), sn = std::sin(a);
                const Vector3 n = Normalize(Vector3{ c, slope, sn });
                bottom.push_back(b.Vertex(Vector3{ bottomRadius * c, y0, bottomRadius * sn }, n, Vector2{ u, 0.0f }));
                top.push_back(b.Vertex(Vector3{ topRadius * c, y1, topRadius * sn }, n, Vector2{ u, 1.0f }));
            }
            for (int i = 0; i < seg; ++i) b.Quad(bottom[i], bottom[i + 1], top[i + 1], top[i]);
        }

        void BuildCylinder(Builder& b, const Spec& s) {
            const float r = s.Get("radius"), h = s.Get("height");
            const int seg = AsInt(s.Get("segments"));
            const float y0 = s.Get("pivotBottom") > 0.5f ? 0.0f : -0.5f * h, y1 = y0 + h;
            Side(b, r, r, y0, y1, seg, 0.0f, 2.0f * kPi);
            if (s.Get("caps") > 0.5f) {
                b.Disc(y1, r, seg, true);
                b.Disc(y0, r, seg, false);
            }
        }

        void BuildTube(Builder& b, const Spec& s) {
            const float h = s.Get("height");
            const float y0 = s.Get("pivotBottom") > 0.5f ? 0.0f : -0.5f * h, y1 = y0 + h;
            Side(b, s.Get("bottomRadius"), s.Get("topRadius"), y0, y1, ArcSegments(AsInt(s.Get("segments")), s.Get("arc")),
                s.Get("startAngle") * kDegToRad, s.Get("arc") * kDegToRad);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        void BuildCone(Builder& b, const Spec& s) {
            const float r = s.Get("radius"), h = s.Get("height");
            const int seg = AsInt(s.Get("segments"));
            const float y0 = s.Get("pivotBottom") > 0.5f ? 0.0f : -0.5f * h, y1 = y0 + h;
            const float slope = r / h;     // 側面の法線の傾き
            std::vector<uint32_t> base;
            for (int i = 0; i <= seg; ++i) {
                const float a = 2.0f * kPi * i / seg;
                base.push_back(b.Vertex(Vector3{ r * std::cos(a), y0, r * std::sin(a) },
                    Normalize(Vector3{ std::cos(a), slope, std::sin(a) }), Vector2{ static_cast<float>(i) / seg, 0.0f }));
            }
            for (int i = 0; i < seg; ++i) {
                // 先端は面ごとに別の頂点 (法線をその面の真ん中の向きにして、なめらかに見せる)
                const float a = 2.0f * kPi * (i + 0.5f) / seg;
                const uint32_t apex = b.Vertex(Vector3{ 0.0f, y1, 0.0f }, Normalize(Vector3{ std::cos(a), slope, std::sin(a) }),
                    Vector2{ (i + 0.5f) / seg, 1.0f });
                b.Triangle(base[i], base[i + 1], apex);
            }
            if (s.Get("cap") > 0.5f) b.Disc(y0, r, seg, false);
        }

        void BuildTriangle(Builder& b, const Spec& s) {
            const float w = s.Get("width"), h = s.Get("height");
            const Vector3 n{ 0.0f, 0.0f, 1.0f };
            const uint32_t a = b.Vertex(Vector3{ -0.5f * w, -h / 3.0f, 0.0f }, n, Vector2{ 0.0f, 0.0f });
            const uint32_t c = b.Vertex(Vector3{ 0.5f * w, -h / 3.0f, 0.0f }, n, Vector2{ 1.0f, 0.0f });
            const uint32_t t = b.Vertex(Vector3{ 0.0f, 2.0f * h / 3.0f, 0.0f }, n, Vector2{ 0.5f, 1.0f });
            b.Triangle(a, c, t);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        // Cross : 縦の板を、Y 軸のまわりに等間隔で count 枚組む (草・炎・光の柱など。どこから見ても板が見える)
        void BuildCross(Builder& b, const Spec& s) {
            const float w = s.Get("width"), h = s.Get("height");
            const int count = AsInt(s.Get("count"));
            const float y0 = s.Get("pivotBottom") > 0.5f ? 0.0f : -0.5f * h, y1 = y0 + h;
            for (int k = 0; k < count; ++k) {
                const float a = kPi * k / count;       // 180 度を count 等分 (両面なので半周で全方向)
                const float c = std::cos(a), sn = std::sin(a);
                const Vector3 n{ -sn, 0.0f, c };       // 板の向き (+Z を Y まわりに回したもの)
                const Vector3 right{ c, 0.0f, sn };
                const uint32_t v0 = b.Vertex(Vector3{ -0.5f * w * right.x, y0, -0.5f * w * right.z }, n, Vector2{ 0.0f, 0.0f });
                const uint32_t v1 = b.Vertex(Vector3{ 0.5f * w * right.x, y0, 0.5f * w * right.z }, n, Vector2{ 1.0f, 0.0f });
                const uint32_t v2 = b.Vertex(Vector3{ 0.5f * w * right.x, y1, 0.5f * w * right.z }, n, Vector2{ 1.0f, 1.0f });
                const uint32_t v3 = b.Vertex(Vector3{ -0.5f * w * right.x, y1, -0.5f * w * right.z }, n, Vector2{ 0.0f, 1.0f });
                b.Quad(v0, v1, v2, v3);
            }
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        // Crescent : XY 平面 (+Z 向き) に立つ、三日月の帯。円弧に沿って、両端が細く真ん中 (bias の所) が太い
        //   U = 弧に沿って 0 (始まり) 〜 1 (終わり)、V = 内側 0 〜 外側 1
        void BuildCrescent(Builder& b, const Spec& s) {
            const float radius = s.Get("radius"), width = s.Get("width"), taper = s.Get("taper");
            const float arc = s.Get("arc") * kDegToRad, start = s.Get("startAngle") * kDegToRad;
            const float depth = s.Get("depth");
            const int seg = (std::max)(2, AsInt(s.Get("segments")));
            // 一番太い所を bias に寄せる (0.5 = 真ん中)。t を曲げてから sin で太さを作る
            const float bias = (std::clamp)(s.Get("bias"), 0.05f, 0.95f);
            const float power = std::log(0.5f) / std::log(bias);
            std::vector<uint32_t> inner, outer;
            for (int i = 0; i <= seg; ++i) {
                const float t = static_cast<float>(i) / seg;
                const float shaped = std::sin(kPi * std::pow(t, power));
                const float w = width * (taper + (1.0f - taper) * shaped);
                const float a = start + arc * t;
                const float c = std::cos(a), sn = std::sin(a);
                const float z = depth * (t - 0.5f);         // 奥行きのねじれ (斜めにえぐれた形)
                const Vector3 n{ 0.0f, 0.0f, 1.0f };
                inner.push_back(b.Vertex(Vector3{ (radius - 0.5f * w) * c, (radius - 0.5f * w) * sn, z }, n, Vector2{ t, 0.0f }));
                outer.push_back(b.Vertex(Vector3{ (radius + 0.5f * w) * c, (radius + 0.5f * w) * sn, z }, n, Vector2{ t, 1.0f }));
            }
            for (int i = 0; i < seg; ++i) b.Quad(inner[i], inner[i + 1], outer[i + 1], outer[i]);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        void BuildBox(Builder& b, const Spec& s) {
            const float hx = 0.5f * s.Get("width"), hy = 0.5f * s.Get("height"), hz = 0.5f * s.Get("depth");
            const float cy = s.Get("pivotBottom") > 0.5f ? hy : 0.0f;
            // 面ごとに : 法線・面の右向き・面の上向き (どの面も、外から見てテクスチャが正しい向きになる)
            const Vector3 faces[6][3] = {
                { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } }, { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
                { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } }, { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
                { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } }, { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } },
            };
            for (const auto& f : faces) {
                const Vector3& n = f[0];
                const Vector3& r = f[1];
                const Vector3& u = f[2];
                uint32_t v[4];
                const float su[4] = { -1, 1, 1, -1 }, sv[4] = { -1, -1, 1, 1 };
                for (int k = 0; k < 4; ++k) {
                    const Vector3 p{ (n.x + r.x * su[k] + u.x * sv[k]) * hx, (n.y + r.y * su[k] + u.y * sv[k]) * hy + cy,
                                     (n.z + r.z * su[k] + u.z * sv[k]) * hz };
                    v[k] = b.Vertex(p, n, Vector2{ 0.5f + 0.5f * su[k], 0.5f + 0.5f * sv[k] });
                }
                b.Quad(v[0], v[1], v[2], v[3]);
            }
        }

        // ---- modelPath の文字のエスケープ (テクスチャのパスに & ? = % が入っていても壊れないように) ----
        std::string Escape(const std::string& text) {
            std::string out;
            for (char c : text) {
                if (c == '&' || c == '?' || c == '=' || c == '%' || c == ',') {
                    char buffer[4];
                    std::snprintf(buffer, sizeof(buffer), "%%%02X", static_cast<unsigned char>(c));
                    out += buffer;
                } else {
                    out += c;
                }
            }
            return out;
        }
        std::string Unescape(const std::string& text) {
            std::string out;
            for (size_t i = 0; i < text.size(); ++i) {
                if (text[i] == '%' && i + 2 < text.size()) {
                    out += static_cast<char>(std::strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
                    i += 2;
                } else {
                    out += text[i];
                }
            }
            return out;
        }

        std::string FormatNumber(float v) {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.4f", v);
            // 末尾の 0 を消す (1.5000 → 1.5、2.0000 → 2)
            std::string value = buffer;
            while (!value.empty() && value.back() == '0') value.pop_back();
            if (!value.empty() && value.back() == '.') value.pop_back();
            if (value == "-0") value = "0";
            return value;
        }

        // "1,0.5,0.2" → 数の並び (足りない分はそのまま)
        void ParseNumbers(const std::string& text, float* out, int count) {
            size_t start = 0;
            for (int i = 0; i < count && start <= text.size(); ++i) {
                size_t end = text.find(',', start);
                if (end == std::string::npos) end = text.size();
                if (end > start) out[i] = static_cast<float>(std::atof(text.substr(start, end - start).c_str()));
                start = end + 1;
            }
        }
        std::string JoinNumbers(const float* values, int count) {
            std::string out;
            for (int i = 0; i < count; ++i) { if (i) out += ','; out += FormatNumber(values[i]); }
            return out;
        }
    }

    const std::vector<std::string>& BlendNames() {
        static const std::vector<std::string> names = { "Opaque", "Alpha", "Add", "Multiply", "Screen", "Subtract" };
        return names;
    }

    // ============================================================
    // 形と設定の一覧 (初期値は、どれも 1 マス (1 x 1 x 1) くらいに収まる大きさ)
    // ============================================================
    const std::vector<TypeDef>& Types() {
        static const std::vector<TypeDef> types = {
            { "Plane", "Plane (平面)", "XZ 平面 (上向き) の板。UV は上から見た向き",
              { Length("width", "Width (幅 X)", 1.0f, "X 方向の長さ"),
                Length("depth", "Depth (奥行き Z)", 1.0f, "Z 方向の長さ"),
                Count("subdivisions", "Subdivisions (分割)", 1.0f, 1.0f, 64.0f, "1 辺を何マスに分けるか"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Circle", "Circle (円)", "XZ 平面 (上向き) の円板。arc で扇形。UV は上から見た向き",
              { Length("radius", "Radius (半径)", 0.5f, "円の半径"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "一周を何本の辺で作るか (3 で三角形、6 で六角形)"),
                Angle("arc", "Arc (角度)", 360.0f, 1.0f, 360.0f, kArcHelp),
                Angle("startAngle", "Start Angle (始まり)", 0.0f, -360.0f, 360.0f, kStartHelp),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Ring", "Ring (リング)", "XZ 平面 (上向き) の、中が空いた円。U = 円周、V = 内側 0 〜 外側 1 (衝撃波・魔法陣)",
              { Length("outerRadius", "Outer Radius (外側の半径)", 0.5f, "外側の円の半径"),
                Length("innerRadius", "Inner Radius (内側の半径)", 0.25f, "穴の半径 (外側より小さく)"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "一周を何本の辺で作るか"),
                Angle("arc", "Arc (角度)", 360.0f, 1.0f, 360.0f, kArcHelp),
                Angle("startAngle", "Start Angle (始まり)", 0.0f, -360.0f, 360.0f, kStartHelp),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Sphere", "Sphere (球)", "原点が中心の球。coverage 90 で半球 (ドーム)。U = 経度、V = 下 0 〜 上 1",
              { Length("radius", "Radius (半径)", 0.5f, "球の半径"),
                Count("segments", "Segments (横の分割)", 32.0f, 3.0f, 256.0f, "経線の数 (横にぐるっと何分割するか)"),
                Count("rings", "Rings (縦の分割)", 16.0f, 2.0f, 128.0f, "緯線の数 (上から下まで何分割するか)"),
                Angle("arc", "Arc (横の角度)", 360.0f, 1.0f, 360.0f, kArcHelp),
                Angle("startAngle", "Start Angle (始まり)", 0.0f, -360.0f, 360.0f, kStartHelp),
                Angle("coverage", "Coverage (縦の角度)", 180.0f, 1.0f, 180.0f, "上から何度まで作るか (180 で球、90 で上半分のドーム)"),
                Flag("doubleSided", "Double Sided (両面)", false, "内側からも見えるようにする (ドームの中から見るエフェクトなど)") } },
            { "Torus", "Torus (トーラス)", "Y 軸のまわりのドーナツ形。arc で一部だけ",
              { Length("radius", "Radius (輪の半径)", 0.35f, "中心から、太さの真ん中までの半径"),
                Length("tube", "Tube (太さの半径)", 0.15f, "輪の太さの半径 (外側の半径 = Radius + Tube)"),
                Count("segments", "Segments (輪の分割)", 48.0f, 3.0f, 256.0f, "輪をぐるっと何分割するか"),
                Count("sides", "Sides (太さの分割)", 24.0f, 3.0f, 128.0f, "太さの断面の円を何分割するか"),
                Angle("arc", "Arc (角度)", 360.0f, 1.0f, 360.0f, kArcHelp),
                Angle("startAngle", "Start Angle (始まり)", 0.0f, -360.0f, 360.0f, kStartHelp) } },
            { "Cylinder", "Cylinder (円柱)", "Y 方向に立った円柱",
              { Length("radius", "Radius (半径)", 0.5f, "底面の半径"),
                Length("height", "Height (高さ)", 1.0f, "Y 方向の高さ"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "円周を何分割するか (6 で六角柱)"),
                Flag("caps", "Caps (ふた)", true, "上と下のふたを付ける (オフでパイプ)"),
                Flag("pivotBottom", "Pivot Bottom (原点を底に)", false, kPivotBottomHelp) } },
            { "Tube", "Tube (筒・エフェクト)", "ふた無しの筒。上下の半径を変えるとすり鉢・竜巻、arc で斬撃の帯。U = 円周、V = 下 0 〜 上 1",
              { Length("bottomRadius", "Bottom Radius (下の半径)", 0.5f, "下の端の半径"),
                Length("topRadius", "Top Radius (上の半径)", 0.5f, "上の端の半径 (下と変えると、すり鉢・竜巻の形)"),
                Length("height", "Height (高さ)", 0.5f, "Y 方向の高さ (低くすると帯・王冠の形)"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "一周を何分割するか"),
                Angle("arc", "Arc (角度)", 360.0f, 1.0f, 360.0f, kArcHelp),
                Angle("startAngle", "Start Angle (始まり)", 0.0f, -360.0f, 360.0f, kStartHelp),
                Flag("doubleSided", "Double Sided (両面)", true, "内側からも見えるようにする"),
                Flag("pivotBottom", "Pivot Bottom (原点を底に)", false, kPivotBottomHelp) } },
            { "Cone", "Cone (円錐)", "とがった方が上の円錐",
              { Length("radius", "Radius (底の半径)", 0.5f, "底面の半径"),
                Length("height", "Height (高さ)", 1.0f, "底から先端までの高さ"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "円周を何分割するか (4 で四角錐)"),
                Flag("cap", "Cap (底のふた)", true, "底のふたを付ける"),
                Flag("pivotBottom", "Pivot Bottom (原点を底に)", false, kPivotBottomHelp) } },
            { "Triangle", "Triangle (三角形)", "XY 平面に立った二等辺三角形 (初期値は正三角形)。原点は重心",
              { Length("width", "Width (底辺)", 1.0f, "底辺の長さ"),
                Length("height", "Height (高さ)", 0.8660254f, "底辺から頂点までの高さ (0.866 で正三角形)"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Cross", "Cross (十字の板・エフェクト)", "縦の板を十字に組んだもの。どこから見ても板が見える (草・炎・光の柱)。板ごとに UV 0〜1",
              { Length("width", "Width (幅)", 1.0f, "板の幅"),
                Length("height", "Height (高さ)", 1.0f, "板の高さ"),
                Count("count", "Count (枚数)", 2.0f, 1.0f, 8.0f, "組む板の枚数 (2 で十字、3 で米印)"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp),
                Flag("pivotBottom", "Pivot Bottom (原点を底に)", true, kPivotBottomHelp) } },
            { "Crescent", "Crescent (三日月の帯・エフェクト)", "XY 平面に立つ、両端が細い弧の帯 (ひっかき・斬撃の跡)。原点は弧の中心。U = 弧に沿って、V = 内側 0 〜 外側 1",
              { Length("radius", "Radius (弧の半径)", 0.5f, "帯の真ん中の線の半径 (大きいほどゆるい弧)"),
                Length("width", "Width (太さ)", 0.14f, "一番太い所の太さ"),
                Angle("arc", "Arc (角度)", 140.0f, 1.0f, 360.0f, "弧の長さ (度)。大きいほど長く曲がる"),
                Angle("startAngle", "Start Angle (始まり)", 20.0f, -360.0f, 360.0f, "弧を始める角度 (0 = 右、90 = 上)"),
                Ratio("bias", "Bias (太い所)", 0.6f, "一番太い所の位置 (0.5 = 真ん中、大きいほど終わりの方が太い)"),
                Ratio("taper", "Taper (端の太さ)", 0.0f, "両端の太さ (一番太い所に対する割合。0 で先がとがる)"),
                ParamDef{ "depth", "Depth (ねじれ)", Kind::Float, 0.0f, -10.0f, 10.0f, 0.01f, "始まりから終わりまでに Z (奥行き) をずらす量 (マイナスで逆)。斜めから見た立体感" },
                Count("segments", "Segments (分割)", 24.0f, 2.0f, 128.0f, "弧を何分割するか"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Box", "Box (直方体)", "箱。どの面も UV 0〜1",
              { Length("width", "Width (幅 X)", 1.0f, "X 方向の長さ"),
                Length("height", "Height (高さ Y)", 1.0f, "Y 方向の長さ"),
                Length("depth", "Depth (奥行き Z)", 1.0f, "Z 方向の長さ"),
                Flag("pivotBottom", "Pivot Bottom (原点を底に)", false, kPivotBottomHelp) } },
        };
        return types;
    }

    const TypeDef* FindType(const std::string& type) {
        for (const auto& t : Types()) if (type == t.type) return &t;
        return nullptr;
    }

    float Spec::Get(const char* key) const {
        auto it = values.find(key);
        if (it != values.end()) return it->second;
        if (const TypeDef* def = FindType(type)) {
            for (const auto& p : def->params) if (std::string(p.key) == key) return p.defaultValue;
        }
        return 0.0f;
    }

    bool IsPrimitivePath(const std::string& path) {
        return path.rfind(kPathPrefix, 0) == 0;
    }

    Spec MakeDefault(const std::string& type) {
        Spec spec;
        spec.type = type;
        if (const TypeDef* def = FindType(type)) {
            for (const auto& p : def->params) spec.values[p.key] = p.defaultValue;
        }
        return spec;
    }

    void Validate(Spec& spec) {
        const TypeDef* def = FindType(spec.type);
        if (!def) return;
        for (const auto& p : def->params) {
            float& v = spec.values[p.key];
            if (!std::isfinite(v)) v = p.defaultValue;
            v = (std::clamp)(v, p.min, p.max);
            if (p.kind != Kind::Float) v = static_cast<float>(std::lround(v));
        }
        if (spec.type == "Ring") {
            float& inner = spec.values["innerRadius"];
            inner = (std::min)(inner, spec.values["outerRadius"] * 0.999f);
        }
        MaterialSpec& m = spec.material;
        if (std::find(BlendNames().begin(), BlendNames().end(), m.blend) == BlendNames().end()) m.blend = "Opaque";
        for (float& c : m.color) c = (std::clamp)(std::isfinite(c) ? c : 1.0f, 0.0f, 1.0f);
    }

    bool Parse(const std::string& path, Spec& out) {
        if (!IsPrimitivePath(path)) return false;
        const std::string body = path.substr(std::string(kPathPrefix).size());
        const size_t question = body.find('?');
        const std::string type = body.substr(0, question);
        if (!FindType(type)) return false;
        out = MakeDefault(type);
        if (question != std::string::npos) {
            const std::string query = body.substr(question + 1);
            size_t start = 0;
            while (start < query.size()) {
                size_t end = query.find('&', start);
                if (end == std::string::npos) end = query.size();
                const std::string pair = query.substr(start, end - start);
                const size_t equal = pair.find('=');
                if (equal != std::string::npos) {
                    const std::string key = pair.substr(0, equal);
                    const std::string value = pair.substr(equal + 1);
                    MaterialSpec& m = out.material;
                    if (key == "tex") m.texture = Unescape(value);
                    else if (key == "blend") m.blend = value;
                    else if (key == "lit") m.lighting = std::atof(value.c_str()) > 0.5;
                    else if (key == "color") ParseNumbers(value, m.color, 4);
                    else if (key == "uv") { float uv[4] = { m.uvScale[0], m.uvScale[1], m.uvOffset[0], m.uvOffset[1] };
                        ParseNumbers(value, uv, 4); m.uvScale[0] = uv[0]; m.uvScale[1] = uv[1]; m.uvOffset[0] = uv[2]; m.uvOffset[1] = uv[3]; }
                    else if (out.values.count(key)) out.values[key] = static_cast<float>(std::atof(value.c_str()));
                }
                start = end + 1;
            }
        }
        Validate(out);
        return true;
    }

    std::string ToPath(const Spec& spec) {
        std::string path = std::string(kPathPrefix) + spec.type;
        const TypeDef* def = FindType(spec.type);
        if (!def) return path;
        char separator = '?';
        auto add = [&](const std::string& key, const std::string& value) {
            path += separator;
            path += key;
            path += '=';
            path += value;
            separator = '&';
        };
        for (const auto& p : def->params) add(p.key, FormatNumber(spec.Get(p.key)));
        // マテリアルは初期値と違うものだけ書く
        const MaterialSpec& m = spec.material;
        const MaterialSpec d;
        if (!m.texture.empty()) add("tex", Escape(m.texture));
        if (m.blend != d.blend) add("blend", m.blend);
        if (m.lighting != d.lighting) add("lit", m.lighting ? "1" : "0");
        if (m.color[0] != 1.0f || m.color[1] != 1.0f || m.color[2] != 1.0f || m.color[3] != 1.0f) add("color", JoinNumbers(m.color, 4));
        if (m.uvScale[0] != 1.0f || m.uvScale[1] != 1.0f || m.uvOffset[0] != 0.0f || m.uvOffset[1] != 0.0f) {
            const float uv[4] = { m.uvScale[0], m.uvScale[1], m.uvOffset[0], m.uvOffset[1] };
            add("uv", JoinNumbers(uv, 4));
        }
        return path;
    }

    RawMesh BuildRaw(const Spec& input) {
        Spec spec = input;
        Validate(spec);
        Builder b;
        const std::string& t = spec.type;
        if (t == "Plane") BuildPlane(b, spec);
        else if (t == "Circle") BuildCircle(b, spec);
        else if (t == "Ring") BuildRing(b, spec);
        else if (t == "Sphere") BuildSphere(b, spec);
        else if (t == "Torus") BuildTorus(b, spec);
        else if (t == "Cylinder") BuildCylinder(b, spec);
        else if (t == "Tube") BuildTube(b, spec);
        else if (t == "Cone") BuildCone(b, spec);
        else if (t == "Triangle") BuildTriangle(b, spec);
        else if (t == "Cross") BuildCross(b, spec);
        else if (t == "Crescent") BuildCrescent(b, spec);
        else if (t == "Box") BuildBox(b, spec);
        if (b.mesh.frontTriangleCount == 0) b.mesh.frontTriangleCount = b.mesh.triangles.size() / 3;
        return b.mesh;
    }

    ModelData BuildModelData(const Spec& spec) {
        const RawMesh raw = BuildRaw(spec);
        MeshData mesh;
        mesh.material.textureFilePath = spec.material.texture.empty() ? std::string(kTexturePath) : spec.material.texture;
        mesh.material.color = { 1.0f, 1.0f, 1.0f, 1.0f };
        mesh.vertices.reserve(raw.triangles.size());
        auto convert = [&](uint32_t i) {
            // OBJ (右手系) → エンジン : X を反転、V を反転 (OBJ を読み込むときと同じ)
            VertexData v{};
            const Vector3& p = raw.positions[i];
            const Vector3& n = raw.normals[i];
            const Vector2& uv = raw.texcoords[i];
            v.position = { -p.x, p.y, p.z, 1.0f };
            v.normal = { -n.x, n.y, n.z };
            v.texcoord = { uv.x, 1.0f - uv.y };
            return v;
        };
        for (size_t i = 0; i + 2 < raw.triangles.size(); i += 3) {
            // X を反転すると表裏が逆になるので、頂点の順も逆にする
            mesh.vertices.push_back(convert(raw.triangles[i]));
            mesh.vertices.push_back(convert(raw.triangles[i + 2]));
            mesh.vertices.push_back(convert(raw.triangles[i + 1]));
        }
        ModelData data;
        data.meshes.push_back(std::move(mesh));
        return data;
    }

} // namespace PrimitiveMesh
} // namespace EGGEngine
