#include "EGGEngine/Renderer/PBR/MaterialGraph.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <sstream>

namespace EGGEngine::MaterialGraph {

    namespace {

        PinDef P(const char* name, int dim, std::array<float, 4> def = { 0.0f, 0.0f, 0.0f, 0.0f }, uint8_t flags = 0) {
            return PinDef{ name, dim, def, flags };
        }
        PinDef Out(const char* name, int dim) { return PinDef{ name, dim, { 0.0f, 0.0f, 0.0f, 0.0f }, 0 }; }

        const std::array<float, 4> k0{ 0.0f, 0.0f, 0.0f, 0.0f };
        const std::array<float, 4> k1{ 1.0f, 1.0f, 1.0f, 1.0f };

        const std::vector<NodeDef>& Defs() {
            static const std::vector<NodeDef> defs = {
                { Kind::Output, "Output", "マテリアル出力", "",
                    { P("下地の色", 3, { 0.8f, 0.8f, 0.8f, 1.0f }, kPinColor), P("不透明度", 1, k1), P("金属", 1, k0), P("粗さ", 1, { 0.5f, 0.5f, 0.5f, 0.5f }),
                      P("発光", 3, { 0.0f, 0.0f, 0.0f, 1.0f }, kPinColor), P("発光の強さ", 1, k1), P("法線", 3, { 0.0f, 0.0f, 1.0f, 0.0f }, kPinOnlyConnected),
                      P("遮蔽", 1, k1) },
                    {}, "ここに入れた値で描く。法線は凹凸 (接空間。ノーマルマップの色)。つないだときだけ使う。遮蔽 = くぼみの暗さ (1 = 暗くしない)" },

                // ---- 入力 ----
                { Kind::Float, "Float", "値", "入力", {}, { Out("値", 1) }, "1 つの数" },
                { Kind::Color, "Color", "色", "入力", {}, { Out("色", 3), Out("A", 1) }, "色 (エディタの色と同じ sRGB で選ぶ)" },
                { Kind::Time, "Time", "時間", "入力", {}, { Out("秒", 1), Out("sin(秒)", 1) }, "経過時間 (秒)。点滅・スクロールなどに" },
                { Kind::UV, "UV", "UV", "入力", {}, { Out("UV", 2) }, "モデルの UV (Material の tiling / offset 込み)" },
                { Kind::ModelColor, "ModelColor", "モデルの色", "入力", { P("UV", 2, k0, kPinDefaultUV) }, { Out("色", 3), Out("A", 1) },
                    "モデル自身の画像 × モデルの色 × Material の baseColor" },
                { Kind::Texture, "Texture", "画像", "入力", { P("UV", 2, k0, kPinDefaultUV) }, { Out("色", 3), Out("R", 1), Out("G", 1), Out("B", 1), Out("A", 1) },
                    "画像を読む (4 枚まで)。色 = 色の画像、データ = 粗さ・金属などの白黒の画像、ノーマル = 凹凸の画像 (-1〜1 に直す)" },
                { Kind::Position, "Position", "位置 (ワールド)", "入力", {}, { Out("位置", 3) }, "描いている所のワールド座標" },
                { Kind::Normal, "Normal", "法線 (ワールド)", "入力", {}, { Out("法線", 3) }, "面の向き (ワールド)" },
                { Kind::ViewDirection, "ViewDirection", "カメラへの向き", "入力", {}, { Out("向き", 3) }, "描いている所からカメラへの向き" },
                { Kind::Fresnel, "Fresnel", "フレネル (ふち)", "入力", { P("鋭さ", 1, { 5.0f, 5.0f, 5.0f, 5.0f }) }, { Out("値", 1) },
                    "正面 = 0、ふち (横から見た所) = 1。ふちだけ光らせるのに。鋭さが大きいほど、ふちだけになる" },
                { Kind::Noise, "Noise", "ノイズ", "入力", { P("UV", 2, k0, kPinDefaultUV), P("細かさ", 1, { 10.0f, 10.0f, 10.0f, 10.0f }) }, { Out("値", 1) },
                    "なめらかなまだら模様 (0〜1)" },

                // ---- 計算 ----
                { Kind::Add, "Add", "足す (+)", "計算", { P("A", 0, k0), P("B", 0, k0) }, { Out("結果", 0) }, "A + B" },
                { Kind::Subtract, "Subtract", "引く (-)", "計算", { P("A", 0, k0), P("B", 0, k0) }, { Out("結果", 0) }, "A - B" },
                { Kind::Multiply, "Multiply", "掛ける (×)", "計算", { P("A", 0, k1), P("B", 0, k1) }, { Out("結果", 0) }, "A × B (色を明るさで変える、など)" },
                { Kind::Divide, "Divide", "割る (÷)", "計算", { P("A", 0, k1), P("B", 0, k1) }, { Out("結果", 0) }, "A ÷ B" },
                { Kind::Lerp, "Lerp", "混ぜる (Lerp)", "計算", { P("A", 0, k0), P("B", 0, k1), P("T", 0, { 0.5f, 0.5f, 0.5f, 0.5f }) }, { Out("結果", 0) },
                    "T = 0 で A、1 で B、間は混ぜる" },
                { Kind::OneMinus, "OneMinus", "1 - x", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "反転 (0 ⇔ 1)" },
                { Kind::Negate, "Negate", "-x", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "符号を反対にする" },
                { Kind::Abs, "Abs", "絶対値", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "|x|" },
                { Kind::Fract, "Fract", "小数部分", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "x - floor(x) (0〜1 をくり返す)" },
                { Kind::Sin, "Sin", "sin", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "sin(x)" },
                { Kind::Cos, "Cos", "cos", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "cos(x)" },
                { Kind::Saturate, "Saturate", "0〜1 に収める", "計算", { P("x", 0, k0) }, { Out("結果", 0) }, "saturate(x)" },
                { Kind::Power, "Power", "べき乗", "計算", { P("A", 0, k1), P("B", 0, { 2.0f, 2.0f, 2.0f, 2.0f }) }, { Out("結果", 0) }, "A の B 乗 (A がマイナスなら 0 として計算)" },
                { Kind::Min, "Min", "小さい方", "計算", { P("A", 0, k0), P("B", 0, k1) }, { Out("結果", 0) }, "min(A, B)" },
                { Kind::Max, "Max", "大きい方", "計算", { P("A", 0, k0), P("B", 0, k1) }, { Out("結果", 0) }, "max(A, B)" },
                { Kind::Clamp, "Clamp", "範囲に収める", "計算", { P("x", 0, k0), P("最小", 0, k0), P("最大", 0, k1) }, { Out("結果", 0) }, "clamp(x, 最小, 最大)" },
                { Kind::Step, "Step", "しきい値", "計算", { P("しきい値", 0, { 0.5f, 0.5f, 0.5f, 0.5f }), P("x", 0, k0) }, { Out("結果", 0) },
                    "x がしきい値以上なら 1、未満なら 0" },
                { Kind::Smoothstep, "Smoothstep", "なめらかなしきい値", "計算", { P("下", 0, k0), P("上", 0, k1), P("x", 0, { 0.5f, 0.5f, 0.5f, 0.5f }) }, { Out("結果", 0) },
                    "x が 下 → 上 の間で、0 → 1 へなめらかに変わる" },
                { Kind::Remap, "Remap", "範囲を変える", "計算",
                    { P("x", 0, { 0.5f, 0.5f, 0.5f, 0.5f }), P("元の最小", 0, k0), P("元の最大", 0, k1), P("新しい最小", 0, k0), P("新しい最大", 0, k1) }, { Out("結果", 0) },
                    "元の最小〜最大 を 新しい最小〜最大 に直す" },
                { Kind::Dot, "Dot", "内積", "計算", { P("A", 0, k0), P("B", 0, k0) }, { Out("結果", 1) }, "dot(A, B)" },
                { Kind::Length, "Length", "長さ", "計算", { P("x", 0, k0) }, { Out("結果", 1) }, "length(x)" },
                { Kind::Normalize, "Normalize", "正規化", "計算", { P("x", 0, k1) }, { Out("結果", 0) }, "長さを 1 にする" },

                // ---- ベクトル・UV ----
                { Kind::Split, "Split", "分ける (XYZW)", "ベクトル・UV", { P("入力", 0, k0) }, { Out("X / R", 1), Out("Y / G", 1), Out("Z / B", 1), Out("W / A", 1) },
                    "成分ごとに分ける" },
                { Kind::Combine, "Combine", "まとめる (XYZW)", "ベクトル・UV", { P("X", 1, k0), P("Y", 1, k0), P("Z", 1, k0), P("W", 1, k1) },
                    { Out("XY", 2), Out("XYZ", 3), Out("XYZW", 4) }, "成分をまとめてベクトル・色にする" },
                { Kind::TilingOffset, "TilingOffset", "UV のくり返し・ずらし", "ベクトル・UV",
                    { P("UV", 2, k0, kPinDefaultUV), P("くり返し", 2, { 1.0f, 1.0f, 1.0f, 1.0f }), P("ずらし", 2, k0) }, { Out("UV", 2) }, "UV × くり返し + ずらし" },
                { Kind::Panner, "Panner", "UV スクロール", "ベクトル・UV", { P("UV", 2, k0, kPinDefaultUV), P("速さ", 2, { 0.1f, 0.0f, 0.0f, 0.0f }) }, { Out("UV", 2) },
                    "UV + 速さ × 時間 (流れる模様に)" },
            };
            return defs;
        }

        const char* TypeName(int dim) {
            switch (dim) {
            case 2: return "float2";
            case 3: return "float3";
            case 4: return "float4";
            default: return "float";
            }
        }

        // expr (from 次元) を to 次元にする (HLSL と同じ考え)
        std::string Cast(const std::string& expr, int from, int to) {
            if (from == to) return expr;
            if (from == 1) {
                static const char* kBroadcast[] = { "", ".x", ".xx", ".xxx", ".xxxx" };
                return "(" + expr + ")" + kBroadcast[to];
            }
            if (from > to) {
                static const char* kTruncate[] = { "", ".x", ".xy", ".xyz" };
                return "(" + expr + ")" + kTruncate[to];
            }
            if (from == 2 && to == 3) return "float3(" + expr + ", 0.0f)";
            if (from == 2 && to == 4) return "float4(" + expr + ", 0.0f, 1.0f)";
            return "float4(" + expr + ", 1.0f)";   // 3 → 4
        }

        uint64_t Fnv1a(const std::string& text) {
            uint64_t h = 1469598103934665603ull;
            for (unsigned char c : text) { h ^= c; h *= 1099511628211ull; }
            return h;
        }

        const char* const kTextureNames[kMaxTextures] = { "gNormalMap", "gMetallicRoughnessMap", "gOcclusionMap", "gEmissionMap" };

    } // namespace

    float SrgbToLinear(float c) {
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

    const NodeDef& GetDef(Kind kind) {
        const auto& defs = Defs();
        for (const NodeDef& d : defs) if (d.kind == kind) return d;
        return defs.front();
    }

    bool KindFromId(const std::string& id, Kind& out) {
        for (const NodeDef& d : Defs()) {
            if (id == d.id) { out = d.kind; return true; }
        }
        return false;
    }

    const std::vector<Kind>& AddableKinds() {
        static const std::vector<Kind> kinds = [] {
            std::vector<Kind> list;
            for (const NodeDef& d : Defs()) if (d.kind != Kind::Output) list.push_back(d.kind);
            return list;
        }();
        return kinds;
    }

    const std::vector<std::string>& TextureModeNames() {
        static const std::vector<std::string> names = { "色", "データ (白黒・リニア)", "ノーマル (OpenGL)", "ノーマル (DirectX)" };
        return names;
    }

    // ============================================================
    // Graph
    // ============================================================
    Node* Graph::Find(uint32_t id) {
        for (Node& n : nodes) if (n.id == id) return &n;
        return nullptr;
    }

    const Node* Graph::Find(uint32_t id) const {
        for (const Node& n : nodes) if (n.id == id) return &n;
        return nullptr;
    }

    const Node* Graph::FindOutput() const {
        for (const Node& n : nodes) if (n.kind == Kind::Output) return &n;
        return nullptr;
    }

    uint32_t Graph::AddNode(Kind kind, float x, float y) {
        Node n;
        n.id = nextId++;
        n.kind = kind;
        n.x = x;
        n.y = y;
        const NodeDef& def = GetDef(kind);
        for (size_t i = 0; i < def.inputs.size() && i < static_cast<size_t>(kMaxInputs); ++i) n.inputs[i] = def.inputs[i].def;
        if (kind == Kind::Color) n.value = { 1.0f, 1.0f, 1.0f, 1.0f };
        if (kind == Kind::Float) n.value = { 1.0f, 0.0f, 0.0f, 0.0f };
        nodes.push_back(n);
        return n.id;
    }

    void Graph::RemoveNode(uint32_t id) {
        const Node* n = Find(id);
        if (!n || n->kind == Kind::Output) return;
        links.erase(std::remove_if(links.begin(), links.end(),
            [id](const Link& l) { return l.fromNode == id || l.toNode == id; }), links.end());
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [id](const Node& x) { return x.id == id; }), nodes.end());
    }

    bool Graph::Reaches(uint32_t from, uint32_t to) const {
        // from の出力を辿る (from → … → to)
        std::vector<uint32_t> stack{ from };
        std::set<uint32_t> seen;
        while (!stack.empty()) {
            const uint32_t id = stack.back();
            stack.pop_back();
            if (id == to) return true;
            if (!seen.insert(id).second) continue;
            for (const Link& l : links) if (l.fromNode == id) stack.push_back(l.toNode);
        }
        return false;
    }

    bool Graph::Connect(uint32_t fromNode, int fromPin, uint32_t toNode, int toPin) {
        const Node* from = Find(fromNode);
        const Node* to = Find(toNode);
        if (!from || !to || fromNode == toNode) return false;
        const NodeDef& fromDef = GetDef(from->kind);
        const NodeDef& toDef = GetDef(to->kind);
        if (fromPin < 0 || fromPin >= static_cast<int>(fromDef.outputs.size())) return false;
        if (toPin < 0 || toPin >= static_cast<int>(toDef.inputs.size())) return false;
        if (Reaches(toNode, fromNode)) return false;     // ループになる
        links.erase(std::remove_if(links.begin(), links.end(),
            [&](const Link& l) { return l.toNode == toNode && l.toPin == toPin; }), links.end());
        Link l;
        l.id = nextId++;
        l.fromNode = fromNode;
        l.fromPin = fromPin;
        l.toNode = toNode;
        l.toPin = toPin;
        links.push_back(l);
        return true;
    }

    void Graph::RemoveLink(uint32_t id) {
        links.erase(std::remove_if(links.begin(), links.end(), [id](const Link& l) { return l.id == id; }), links.end());
    }

    const Link* Graph::LinkInto(uint32_t node, int pin) const {
        for (const Link& l : links) if (l.toNode == node && l.toPin == pin) return &l;
        return nullptr;
    }

    Graph Graph::MakeDefault() {
        Graph g;
        const uint32_t output = g.AddNode(Kind::Output, 360.0f, 40.0f);
        const uint32_t color = g.AddNode(Kind::ModelColor, 40.0f, 60.0f);
        g.Connect(color, 0, output, 0);
        g.Connect(color, 1, output, 1);
        return g;
    }

    nlohmann::json Graph::ToJson() const {
        nlohmann::json j;
        j["version"] = 1;
        j["nextId"] = nextId;
        nlohmann::json ns = nlohmann::json::array();
        for (const Node& n : nodes) {
            const NodeDef& def = GetDef(n.kind);
            nlohmann::json o;
            o["id"] = n.id;
            o["type"] = def.id;
            o["x"] = n.x;
            o["y"] = n.y;
            if (!def.inputs.empty()) {
                nlohmann::json inputs = nlohmann::json::array();
                for (size_t i = 0; i < def.inputs.size(); ++i) {
                    const auto& v = n.inputs[i];
                    inputs.push_back({ v[0], v[1], v[2], v[3] });
                }
                o["inputs"] = inputs;
            }
            if (n.kind == Kind::Float || n.kind == Kind::Color) o["value"] = { n.value[0], n.value[1], n.value[2], n.value[3] };
            if (n.kind == Kind::Texture) {
                o["texture"] = n.texture;
                o["textureMode"] = n.textureMode;
            }
            ns.push_back(o);
        }
        j["nodes"] = ns;
        nlohmann::json ls = nlohmann::json::array();
        for (const Link& l : links) {
            ls.push_back({ { "id", l.id }, { "from", l.fromNode }, { "fromPin", l.fromPin }, { "to", l.toNode }, { "toPin", l.toPin } });
        }
        j["links"] = ls;
        return j;
    }

    bool Graph::FromJson(const nlohmann::json& j, Graph& out, std::string& error) {
        out = Graph{};
        if (!j.is_object()) { error = "マテリアルグラフの形ではありません"; return false; }
        auto readFloat4 = [](const nlohmann::json& v, std::array<float, 4>& dst) {
            if (!v.is_array()) return;
            for (size_t k = 0; k < 4 && k < v.size(); ++k) if (v[k].is_number()) dst[k] = v[k].get<float>();
        };
        uint32_t maxId = 0;
        if (j.contains("nodes") && j["nodes"].is_array()) {
            for (const auto& o : j["nodes"]) {
                if (!o.is_object() || !o.contains("type") || !o["type"].is_string()) continue;
                Kind kind;
                if (!KindFromId(o["type"].get<std::string>(), kind)) continue;     // 知らない種類は読まない
                Node n;
                n.kind = kind;
                n.id = o.value("id", 0u);
                n.x = o.value("x", 0.0f);
                n.y = o.value("y", 0.0f);
                const NodeDef& def = GetDef(kind);
                for (size_t i = 0; i < def.inputs.size() && i < static_cast<size_t>(kMaxInputs); ++i) n.inputs[i] = def.inputs[i].def;
                if (o.contains("inputs") && o["inputs"].is_array()) {
                    const auto& inputs = o["inputs"];
                    for (size_t i = 0; i < inputs.size() && i < def.inputs.size(); ++i) readFloat4(inputs[i], n.inputs[i]);
                }
                if (o.contains("value")) readFloat4(o["value"], n.value);
                if (o.contains("texture") && o["texture"].is_string()) n.texture = o["texture"].get<std::string>();
                n.textureMode = (std::clamp)(o.value("textureMode", 0), 0, 3);
                if (n.id == 0 || out.Find(n.id)) continue;
                maxId = (std::max)(maxId, n.id);
                out.nodes.push_back(n);
            }
        }
        if (j.contains("links") && j["links"].is_array()) {
            for (const auto& o : j["links"]) {
                if (!o.is_object()) continue;
                Link l;
                l.id = o.value("id", 0u);
                l.fromNode = o.value("from", 0u);
                l.fromPin = o.value("fromPin", 0);
                l.toNode = o.value("to", 0u);
                l.toPin = o.value("toPin", 0);
                const Node* from = out.Find(l.fromNode);
                const Node* to = out.Find(l.toNode);
                if (!from || !to) continue;
                if (l.fromPin < 0 || l.fromPin >= static_cast<int>(GetDef(from->kind).outputs.size())) continue;
                if (l.toPin < 0 || l.toPin >= static_cast<int>(GetDef(to->kind).inputs.size())) continue;
                if (out.LinkInto(l.toNode, l.toPin)) continue;
                maxId = (std::max)(maxId, l.id);
                out.links.push_back(l);
            }
        }
        out.nextId = (std::max)(j.value("nextId", 1u), maxId + 1);
        if (!out.FindOutput()) out.AddNode(Kind::Output, 360.0f, 40.0f);
        return true;
    }

    // ============================================================
    // Generate : グラフ → HLSL
    // ============================================================
    Generated Generate(const Graph& graph) {
        Generated result;
        const Node* output = graph.FindOutput();
        if (!output) { result.error = "マテリアル出力ノードがありません"; return result; }

        // ---- 使うノード (マテリアル出力から辿れる物) を、入力が先になる順に並べる ----
        std::vector<const Node*> order;
        std::map<uint32_t, int> state;      // 1 = 調べている途中、2 = 済み
        bool cycle = false;
        std::function<void(const Node*)> visit = [&](const Node* n) {
            int& s = state[n->id];
            if (s == 2) return;
            if (s == 1) { cycle = true; return; }
            s = 1;
            const NodeDef& def = GetDef(n->kind);
            for (size_t i = 0; i < def.inputs.size(); ++i) {
                if (const Link* l = graph.LinkInto(n->id, static_cast<int>(i))) {
                    if (const Node* from = graph.Find(l->fromNode)) visit(from);
                }
            }
            state[n->id] = 2;
            order.push_back(n);
        };
        visit(output);
        if (cycle) { result.error = "ノードのつながりがループになっています"; return result; }

        // ---- 出力の形 (次元) ----
        std::map<uint32_t, std::vector<int>> outDims;
        auto sourceDim = [&](const Link& l) {
            auto it = outDims.find(l.fromNode);
            if (it == outDims.end() || l.fromPin >= static_cast<int>(it->second.size())) return 1;
            return it->second[l.fromPin];
        };
        std::map<uint32_t, int> dynamicDim;
        for (const Node* n : order) {
            const NodeDef& def = GetDef(n->kind);
            int d = 1;
            for (size_t i = 0; i < def.inputs.size(); ++i) {
                if (def.inputs[i].dim != 0) continue;
                if (const Link* l = graph.LinkInto(n->id, static_cast<int>(i))) d = (std::max)(d, sourceDim(*l));
            }
            dynamicDim[n->id] = d;
            std::vector<int> dims;
            for (const PinDef& o : def.outputs) dims.push_back(o.dim == 0 ? d : o.dim);
            outDims[n->id] = dims;
        }

        // ---- 画像ノードの番号 ----
        std::map<uint32_t, int> textureIndex;
        for (const Node* n : order) {
            if (n->kind != Kind::Texture) continue;
            if (static_cast<int>(result.textureNodes.size()) >= kMaxTextures) {
                result.error = "画像ノードは " + std::to_string(kMaxTextures) + " つまでです";
                return result;
            }
            textureIndex[n->id] = static_cast<int>(result.textureNodes.size());
            result.textureNodes.push_back(n->id);
        }

        // ---- 定数バッファの番号 ----
        auto addSlot = [&](uint32_t node, int input, bool color) -> int {
            result.slots.push_back(SlotBinding{ node, input, color });
            return static_cast<int>(result.slots.size()) - 1;
        };

        std::ostringstream body;
        auto var = [](uint32_t node, int pin) { return "n" + std::to_string(node) + "_" + std::to_string(pin); };
        auto slotRef = [](int slot) { return "gGraph.v[" + std::to_string(slot) + "]"; };

        // ノード n の入力 i を、want 次元の式にする
        auto input = [&](const Node* n, int i, int want) -> std::string {
            const NodeDef& def = GetDef(n->kind);
            const PinDef& pin = def.inputs[i];
            if (const Link* l = graph.LinkInto(n->id, i)) return Cast(var(l->fromNode, l->fromPin), sourceDim(*l), want);
            if (pin.flags & kPinDefaultUV) return Cast("uv", 2, want);
            const int slot = addSlot(n->id, i, (pin.flags & kPinColor) != 0);
            if (pin.dim == 0) return Cast(slotRef(slot) + ".x", 1, want);       // つないでいない「合わせる」入力は 1 つの値
            static const char* kSwizzle[] = { "", ".x", ".xy", ".xyz", "" };
            return Cast(slotRef(slot) + kSwizzle[pin.dim], pin.dim, want);
        };
        auto declare = [&](const Node* n, int pin, int dim, const std::string& expr) {
            body << "    " << TypeName(dim) << " " << var(n->id, pin) << " = " << expr << ";\n";
        };

        for (const Node* n : order) {
            const int d = dynamicDim[n->id];
            // 「合わせる」入力は、先に左から順に式にしておく (定数バッファの番号が、いつも同じ順になるように)
            std::vector<std::string> dyn;
            {
                const NodeDef& def = GetDef(n->kind);
                for (size_t i = 0; i < def.inputs.size(); ++i) dyn.push_back(def.inputs[i].dim == 0 ? input(n, static_cast<int>(i), d) : std::string());
            }
            auto in = [&](int i) { return dyn[static_cast<size_t>(i)]; };
            body << "    // " << GetDef(n->kind).id << " (" << n->id << ")\n";
            switch (n->kind) {
            case Kind::Output: {
                body << "    PBRSurface surface;\n";
                body << "    surface.baseColor = " << input(n, 0, 3) << ";\n";
                body << "    surface.alpha = " << input(n, 1, 1) << ";\n";
                body << "    surface.metallic = " << input(n, 2, 1) << ";\n";
                body << "    surface.roughness = " << input(n, 3, 1) << ";\n";
                {
                    const std::string emission = input(n, 4, 3);
                    const std::string strength = input(n, 5, 1);
                    body << "    surface.emission = " << emission << " * " << strength << ";\n";
                }
                if (graph.LinkInto(n->id, 6)) {
                    body << "    surface.normalTS = " << input(n, 6, 3) << ";\n";
                    body << "    surface.hasNormal = 1;\n";
                } else {
                    body << "    surface.normalTS = float3(0.0f, 0.0f, 1.0f);\n";
                    body << "    surface.hasNormal = 0;\n";
                }
                body << "    surface.occlusion = " << input(n, 7, 1) << ";\n";
                body << "    return surface;\n";
                break;
            }
            case Kind::Float: {
                const int slot = addSlot(n->id, -1, false);
                declare(n, 0, 1, slotRef(slot) + ".x");
                break;
            }
            case Kind::Color: {
                const int slot = addSlot(n->id, -1, true);
                declare(n, 0, 3, slotRef(slot) + ".xyz");
                declare(n, 1, 1, slotRef(slot) + ".w");
                break;
            }
            case Kind::Time:
                result.usesTime = true;
                declare(n, 0, 1, "gGraph.time.x");
                declare(n, 1, 1, "gGraph.time.y");
                break;
            case Kind::UV:
                declare(n, 0, 2, "uv");
                break;
            case Kind::ModelColor: {
                const std::string s = "s" + std::to_string(n->id);
                body << "    float4 " << s << " = gBaseMap.Sample(gSampler, " << input(n, 0, 2) << ") * gMaterial.baseColor;\n";
                declare(n, 0, 3, s + ".rgb");
                declare(n, 1, 1, s + ".a");
                break;
            }
            case Kind::Texture: {
                const std::string s = "s" + std::to_string(n->id);
                const char* texture = kTextureNames[textureIndex[n->id]];
                body << "    float4 " << s << " = " << texture << ".Sample(gSampler, " << input(n, 0, 2) << ");\n";
                const TextureMode mode = static_cast<TextureMode>(n->textureMode);
                if (mode == TextureMode::NormalOpenGL || mode == TextureMode::NormalDirectX) {
                    // -1〜1 に直す。PBR.PS.hlsl と同じく、OpenGL 形式 (緑が上) は緑を反転して、この接空間に合わせる
                    body << "    " << s << ".xyz = " << s << ".xyz * 2.0f - 1.0f;\n";
                    if (mode == TextureMode::NormalOpenGL) body << "    " << s << ".y = -" << s << ".y;\n";
                }
                declare(n, 0, 3, s + ".rgb");
                declare(n, 1, 1, s + ".r");
                declare(n, 2, 1, s + ".g");
                declare(n, 3, 1, s + ".b");
                declare(n, 4, 1, s + ".a");
                break;
            }
            case Kind::Position: declare(n, 0, 3, "input.worldPosition"); break;
            case Kind::Normal: declare(n, 0, 3, "normalize(input.normal)"); break;
            case Kind::ViewDirection: declare(n, 0, 3, "normalize(gCamera.worldPosition - input.worldPosition)"); break;
            case Kind::Fresnel:
                declare(n, 0, 1, "pow(1.0f - saturate(dot(normalize(input.normal), normalize(gCamera.worldPosition - input.worldPosition))), max("
                    + input(n, 0, 1) + ", 0.0001f))");
                break;
            case Kind::Noise: {
                const std::string uvIn = input(n, 0, 2);
                const std::string scale = input(n, 1, 1);
                declare(n, 0, 1, "MaterialGraphNoise(" + uvIn + " * " + scale + ")");
                break;
            }
            case Kind::Add: declare(n, 0, d, in(0) + " + " + in(1)); break;
            case Kind::Subtract: declare(n, 0, d, in(0) + " - " + in(1)); break;
            case Kind::Multiply: declare(n, 0, d, in(0) + " * " + in(1)); break;
            case Kind::Divide: declare(n, 0, d, in(0) + " / " + in(1)); break;
            case Kind::Lerp: declare(n, 0, d, "lerp(" + in(0) + ", " + in(1) + ", " + in(2) + ")"); break;
            case Kind::OneMinus: declare(n, 0, d, "1.0f - " + in(0)); break;
            case Kind::Negate: declare(n, 0, d, "-" + in(0)); break;
            case Kind::Abs: declare(n, 0, d, "abs(" + in(0) + ")"); break;
            case Kind::Fract: declare(n, 0, d, "frac(" + in(0) + ")"); break;
            case Kind::Sin: declare(n, 0, d, "sin(" + in(0) + ")"); break;
            case Kind::Cos: declare(n, 0, d, "cos(" + in(0) + ")"); break;
            case Kind::Saturate: declare(n, 0, d, "saturate(" + in(0) + ")"); break;
            case Kind::Power: declare(n, 0, d, "pow(max(" + in(0) + ", 0.0f), " + in(1) + ")"); break;
            case Kind::Min: declare(n, 0, d, "min(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Max: declare(n, 0, d, "max(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Clamp: declare(n, 0, d, "clamp(" + in(0) + ", " + in(1) + ", " + in(2) + ")"); break;
            case Kind::Step: declare(n, 0, d, "step(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Smoothstep: declare(n, 0, d, "smoothstep(" + in(0) + ", " + in(1) + ", " + in(2) + ")"); break;
            case Kind::Remap: {
                const std::string x = in(0), a = in(1), b = in(2), c = in(3), e = in(4);
                declare(n, 0, d, c + " + (" + x + " - " + a + ") * (" + e + " - " + c + ") / (" + b + " - " + a + ")");
                break;
            }
            case Kind::Dot: declare(n, 0, 1, "dot(" + in(0) + ", " + in(1) + ")"); break;
            case Kind::Length: declare(n, 0, 1, "length(" + in(0) + ")"); break;
            case Kind::Normalize: declare(n, 0, d, d == 1 ? "sign(" + in(0) + ")" : "normalize(" + in(0) + ")"); break;
            case Kind::Split: {
                const std::string s = "v" + std::to_string(n->id);
                body << "    float4 " << s << " = " << input(n, 0, 4) << ";\n";
                declare(n, 0, 1, s + ".x");
                declare(n, 1, 1, s + ".y");
                declare(n, 2, 1, s + ".z");
                declare(n, 3, 1, s + ".w");
                break;
            }
            case Kind::Combine: {
                const std::string x = input(n, 0, 1), y = input(n, 1, 1), z = input(n, 2, 1), w = input(n, 3, 1);
                declare(n, 0, 2, "float2(" + x + ", " + y + ")");
                declare(n, 1, 3, "float3(" + x + ", " + y + ", " + z + ")");
                declare(n, 2, 4, "float4(" + x + ", " + y + ", " + z + ", " + w + ")");
                break;
            }
            case Kind::TilingOffset: {
                const std::string uvIn = input(n, 0, 2);
                const std::string tiling = input(n, 1, 2);
                const std::string offset = input(n, 2, 2);
                declare(n, 0, 2, uvIn + " * " + tiling + " + " + offset);
                break;
            }
            case Kind::Panner: {
                result.usesTime = true;
                const std::string uvIn = input(n, 0, 2);
                const std::string speed = input(n, 1, 2);
                declare(n, 0, 2, uvIn + " + " + speed + " * gGraph.time.x");
                break;
            }
            default:
                break;
            }
        }

        if (static_cast<int>(result.slots.size()) > kMaxSlots) {
            result.error = "値が多すぎます (" + std::to_string(result.slots.size()) + " / " + std::to_string(kMaxSlots) + ")";
            return result;
        }

        std::ostringstream code;
        code << "// マテリアルグラフから作ったピクセルシェーダー (MaterialGraph::Generate)\n";
        code << "#include \"PBRLighting.hlsli\"\n\n";
        code << "struct MaterialGraphConstants\n{\n    float32_t4 time;\n    float32_t4 v[" << kMaxSlots << "];\n};\n";
        code << "ConstantBuffer<MaterialGraphConstants> gGraph : register(b6);\n\n";
        code << "float MaterialGraphHash(float2 p)\n{\n"
                "    p = frac(p * float2(123.34f, 456.21f));\n"
                "    p += dot(p, p + 45.32f);\n"
                "    return frac(p.x * p.y);\n}\n\n";
        code << "float MaterialGraphNoise(float2 p)\n{\n"
                "    float2 i = floor(p);\n"
                "    float2 f = frac(p);\n"
                "    float a = MaterialGraphHash(i);\n"
                "    float b = MaterialGraphHash(i + float2(1.0f, 0.0f));\n"
                "    float c = MaterialGraphHash(i + float2(0.0f, 1.0f));\n"
                "    float d = MaterialGraphHash(i + float2(1.0f, 1.0f));\n"
                "    float2 u = f * f * (3.0f - 2.0f * f);\n"
                "    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);\n}\n\n";
        code << "PBRSurface EvaluateMaterialGraph(VertexShaderOutput input, float32_t2 uv)\n{\n";
        code << body.str();
        code << "}\n\n";
        code << "PixelShaderOutput main(VertexShaderOutput input)\n{\n";
        code << "    float32_t2 uv = PBRMaterialUV(input);\n";
        code << "    return ShadePBR(input, EvaluateMaterialGraph(input, uv), uv);\n";
        code << "}\n";
        result.code = code.str();
        result.hash = Fnv1a(result.code);
        result.ok = true;
        return result;
    }

    void FillConstants(const Graph& graph, const Generated& generated, Constants& constants) {
        const size_t count = (std::min)(generated.slots.size(), static_cast<size_t>(kMaxSlots));
        for (size_t s = 0; s < count; ++s) {
            const SlotBinding& b = generated.slots[s];
            const Node* n = graph.Find(b.node);
            float* dst = constants.v[s];
            if (!n) { dst[0] = dst[1] = dst[2] = dst[3] = 0.0f; continue; }
            const std::array<float, 4>& src = b.input < 0 ? n->value : n->inputs[(std::min)(b.input, kMaxInputs - 1)];
            for (int k = 0; k < 4; ++k) dst[k] = src[k];
            if (b.color) for (int k = 0; k < 3; ++k) dst[k] = SrgbToLinear((std::max)(0.0f, dst[k]));
        }
    }

} // namespace EGGEngine::MaterialGraph
