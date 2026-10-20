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

        // ---- 設定の部品 ----
        ParamDef Length(const char* key, const char* label, float value, const char* help) {
            return { key, label, Kind::Float, value, 0.001f, 1000.0f, 0.01f, help };
        }
        ParamDef Count(const char* key, const char* label, float value, float min, float max, const char* help) {
            return { key, label, Kind::Int, value, min, max, 0.2f, help };
        }
        ParamDef Flag(const char* key, const char* label, bool value, const char* help) {
            return { key, label, Kind::Bool, value ? 1.0f : 0.0f, 0.0f, 1.0f, 0.0f, help };
        }
        const char* kDoubleSidedHelp = "裏からも見えるようにする (裏側にも面を作る)";
        const char* kPivotBottomHelp = "原点を底にする (地面に置きやすい)。オフなら真ん中";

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
            // 今までの面に、裏向きの面を足す
            void AddBackFaces() {
                const size_t vertexCount = mesh.positions.size();
                const size_t triangleCount = mesh.triangles.size();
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
            // y の高さの円 (ふた)。up = 上向き
            void Disc(float y, float radius, int segments, bool up) {
                const Vector3 n{ 0.0f, up ? 1.0f : -1.0f, 0.0f };
                const uint32_t center = Vertex(Vector3{ 0.0f, y, 0.0f }, n, Vector2{ 0.5f, 0.5f });
                std::vector<uint32_t> ring;
                for (int i = 0; i < segments; ++i) {
                    const float a = 2.0f * kPi * i / segments;
                    const float c = std::cos(a), s = std::sin(a);
                    ring.push_back(Vertex(Vector3{ radius * c, y, radius * s }, n, Vector2{ 0.5f + 0.5f * c, 0.5f + 0.5f * s }));
                }
                for (int i = 0; i < segments; ++i) Triangle(center, ring[i], ring[(i + 1) % segments]);
            }
        };

        Vector3 Normalize(const Vector3& v) {
            const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return l > 1e-9f ? Vector3{ v.x / l, v.y / l, v.z / l } : Vector3{ 0.0f, 1.0f, 0.0f };
        }

        int AsInt(float v) { return static_cast<int>(std::lround(v)); }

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
            b.Disc(0.0f, s.Get("radius"), AsInt(s.Get("segments")), true);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        void BuildRing(Builder& b, const Spec& s) {
            const float outer = s.Get("outerRadius"), inner = s.Get("innerRadius");
            const int n = AsInt(s.Get("segments"));
            std::vector<uint32_t> o, in;
            for (int i = 0; i <= n; ++i) {
                const float a = 2.0f * kPi * i / n, c = std::cos(a), sn = std::sin(a), u = static_cast<float>(i) / n;
                o.push_back(b.Vertex(Vector3{ outer * c, 0.0f, outer * sn }, Vector3{ 0.0f, 1.0f, 0.0f }, Vector2{ u, 1.0f }));
                in.push_back(b.Vertex(Vector3{ inner * c, 0.0f, inner * sn }, Vector3{ 0.0f, 1.0f, 0.0f }, Vector2{ u, 0.0f }));
            }
            for (int i = 0; i < n; ++i) b.Quad(in[i], o[i], o[i + 1], in[i + 1]);
            if (s.Get("doubleSided") > 0.5f) b.AddBackFaces();
        }

        void BuildSphere(Builder& b, const Spec& s) {
            const float r = s.Get("radius");
            const int seg = AsInt(s.Get("segments")), rings = AsInt(s.Get("rings"));
            std::vector<uint32_t> grid;
            for (int j = 0; j <= rings; ++j) {
                const float th = kPi * j / rings;
                for (int i = 0; i <= seg; ++i) {
                    const float ph = 2.0f * kPi * i / seg;
                    const Vector3 n{ std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph) };
                    grid.push_back(b.Vertex(Vector3{ r * n.x, r * n.y, r * n.z }, n,
                        Vector2{ static_cast<float>(i) / seg, 1.0f - static_cast<float>(j) / rings }));
                }
            }
            auto at = [&](int i, int j) { return grid[static_cast<size_t>(j) * (seg + 1) + i]; };
            for (int j = 0; j < rings; ++j) for (int i = 0; i < seg; ++i) {
                // 極の行は 1 枚だけ (もう 1 枚はつぶれるので Triangle が捨てる)
                b.Triangle(at(i, j), at(i + 1, j), at(i + 1, j + 1));
                b.Triangle(at(i, j), at(i + 1, j + 1), at(i, j + 1));
            }
        }

        void BuildTorus(Builder& b, const Spec& s) {
            const float R = s.Get("radius"), r = s.Get("tube");
            const int seg = AsInt(s.Get("segments")), sides = AsInt(s.Get("sides"));
            std::vector<uint32_t> grid;
            for (int j = 0; j <= sides; ++j) {
                const float t = 2.0f * kPi * j / sides;
                for (int i = 0; i <= seg; ++i) {
                    const float p = 2.0f * kPi * i / seg;
                    const Vector3 n{ std::cos(t) * std::cos(p), std::sin(t), std::cos(t) * std::sin(p) };
                    const Vector3 pos{ (R + r * std::cos(t)) * std::cos(p), r * std::sin(t), (R + r * std::cos(t)) * std::sin(p) };
                    grid.push_back(b.Vertex(pos, n, Vector2{ static_cast<float>(i) / seg, static_cast<float>(j) / sides }));
                }
            }
            auto at = [&](int i, int j) { return grid[static_cast<size_t>(j) * (seg + 1) + i]; };
            for (int j = 0; j < sides; ++j) for (int i = 0; i < seg; ++i) b.Quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
        }

        void BuildCylinder(Builder& b, const Spec& s) {
            const float r = s.Get("radius"), h = s.Get("height");
            const int seg = AsInt(s.Get("segments"));
            const float y0 = s.Get("pivotBottom") > 0.5f ? 0.0f : -0.5f * h, y1 = y0 + h;
            std::vector<uint32_t> bottom, top;
            for (int i = 0; i <= seg; ++i) {
                const float a = 2.0f * kPi * i / seg, u = static_cast<float>(i) / seg;
                const Vector3 n{ std::cos(a), 0.0f, std::sin(a) };
                bottom.push_back(b.Vertex(Vector3{ r * n.x, y0, r * n.z }, n, Vector2{ u, 0.0f }));
                top.push_back(b.Vertex(Vector3{ r * n.x, y1, r * n.z }, n, Vector2{ u, 1.0f }));
            }
            for (int i = 0; i < seg; ++i) b.Quad(bottom[i], bottom[i + 1], top[i + 1], top[i]);
            if (s.Get("caps") > 0.5f) {
                b.Disc(y1, r, seg, true);
                b.Disc(y0, r, seg, false);
            }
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

        void BuildBox(Builder& b, const Spec& s) {
            const float hx = 0.5f * s.Get("width"), hy = 0.5f * s.Get("height"), hz = 0.5f * s.Get("depth");
            const float cy = s.Get("pivotBottom") > 0.5f ? hy : 0.0f;
            // 面ごとに : 法線・面の右向き・面の上向き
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
    }

    // ============================================================
    // 形と設定の一覧 (初期値は、どれも 1 マス (1 x 1 x 1) くらいに収まる大きさ)
    // ============================================================
    const std::vector<TypeDef>& Types() {
        static const std::vector<TypeDef> types = {
            { "Plane", "Plane (平面)", "XZ 平面 (上向き) の板",
              { Length("width", "Width (幅 X)", 1.0f, "X 方向の長さ"),
                Length("depth", "Depth (奥行き Z)", 1.0f, "Z 方向の長さ"),
                Count("subdivisions", "Subdivisions (分割)", 1.0f, 1.0f, 64.0f, "1 辺を何マスに分けるか"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Circle", "Circle (円)", "XZ 平面 (上向き) の円板",
              { Length("radius", "Radius (半径)", 0.5f, "円の半径"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "円周を何本の辺で作るか (3 で三角形、6 で六角形)"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Ring", "Ring (リング)", "XZ 平面 (上向き) の、中が空いた円",
              { Length("outerRadius", "Outer Radius (外側の半径)", 0.5f, "外側の円の半径"),
                Length("innerRadius", "Inner Radius (内側の半径)", 0.25f, "穴の半径 (外側より小さく)"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "円周を何本の辺で作るか"),
                Flag("doubleSided", "Double Sided (両面)", true, kDoubleSidedHelp) } },
            { "Sphere", "Sphere (球)", "原点が中心の球",
              { Length("radius", "Radius (半径)", 0.5f, "球の半径"),
                Count("segments", "Segments (横の分割)", 32.0f, 3.0f, 256.0f, "経線の数 (横にぐるっと何分割するか)"),
                Count("rings", "Rings (縦の分割)", 16.0f, 2.0f, 128.0f, "緯線の数 (上から下まで何分割するか)") } },
            { "Torus", "Torus (トーラス)", "Y 軸のまわりのドーナツ形",
              { Length("radius", "Radius (輪の半径)", 0.35f, "中心から、太さの真ん中までの半径"),
                Length("tube", "Tube (太さの半径)", 0.15f, "輪の太さの半径 (外側の半径 = Radius + Tube)"),
                Count("segments", "Segments (輪の分割)", 48.0f, 3.0f, 256.0f, "輪をぐるっと何分割するか"),
                Count("sides", "Sides (太さの分割)", 24.0f, 3.0f, 128.0f, "太さの断面の円を何分割するか") } },
            { "Cylinder", "Cylinder (円柱)", "Y 方向に立った円柱",
              { Length("radius", "Radius (半径)", 0.5f, "底面の半径"),
                Length("height", "Height (高さ)", 1.0f, "Y 方向の高さ"),
                Count("segments", "Segments (分割)", 48.0f, 3.0f, 256.0f, "円周を何分割するか (6 で六角柱)"),
                Flag("caps", "Caps (ふた)", true, "上と下のふたを付ける (オフでパイプ)"),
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
            { "Box", "Box (直方体)", "箱",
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
                    if (out.values.count(key)) out.values[key] = static_cast<float>(std::atof(pair.substr(equal + 1).c_str()));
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
        for (const auto& p : def->params) {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.4f", spec.Get(p.key));
            // 末尾の 0 を消す (1.5000 → 1.5、2.0000 → 2)
            std::string value = buffer;
            while (!value.empty() && value.back() == '0') value.pop_back();
            if (!value.empty() && value.back() == '.') value.pop_back();
            if (value == "-0") value = "0";
            path += separator;
            path += p.key;
            path += '=';
            path += value;
            separator = '&';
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
        else if (t == "Cone") BuildCone(b, spec);
        else if (t == "Triangle") BuildTriangle(b, spec);
        else if (t == "Box") BuildBox(b, spec);
        return b.mesh;
    }

    ModelData BuildModelData(const Spec& spec) {
        const RawMesh raw = BuildRaw(spec);
        MeshData mesh;
        mesh.material.textureFilePath = kTexturePath;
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
