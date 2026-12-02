#pragma once
// ============================================================================
//  AnimClip.h : Unity の AnimationClip / AnimatorController にあたるデータ (再生・編集の共通部品)
//
//  ■アニメーションクリップ (*.anim.json)
//    ・トラック = 「どのオブジェクトの (path)」「どの値を (prop)」動かすか + キーの列
//        path : Animator が付いているオブジェクトから見た子の名前の道 ("BossBaseUpper/BossArm1")。空 = Animator のオブジェクト自身
//        prop : Position (ローカルの位置) / Rotation (ローカルの回転。クォータニオンで補間) / Scale / Active (表示・非表示)
//    ・キーの interp は「そのキーから次のキーまで」の動き方 : Linear (一定) / Smooth (ゆっくり始まりゆっくり止まる) / Step (次のキーで切り替わる)
//    ・回転はクォータニオンの Slerp なので、隣のキーとの差が 180 度を超える回転は近い方へ回る (大きく回すときはキーを足す)
//    ・events : その時間になったら、Animator のオブジェクトのコンポーネント (スクリプト) の OnEvent(name, sender) を呼ぶ
//    ・length : クリップの長さ (秒)。loop : 最後まで行ったら最初に戻る
//
//  ■アニメーターコントローラー (*.controller.json)
//    ・states : 名前とクリップ (と速さ)。defaultState から始まる
//    ・parameters : Float / Int / Bool / Trigger (Trigger は遷移に使われたら自動で戻る)
//    ・transitions : from ("" = Any State、どのステートからでも) → to。
//        hasExitTime なら、from のクリップが exitTime (0〜1。1 = 最後) まで進んだら。conditions が全部満たされたら。
//        duration (秒) でクロスフェードする
// ============================================================================
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Quaternion/Quaternion.h"

namespace EGGEngine::Anim {

    constexpr const char* kClipExtension = ".anim.json";
    constexpr const char* kControllerExtension = ".controller.json";
    constexpr const char* kDefaultFolder = "resources/Animations";

    enum class Prop { Position = 0, Rotation, Scale, Active, Count };
    enum class Interp { Linear = 0, Smooth, Step };

    inline const char* PropName(Prop p) {
        switch (p) {
        case Prop::Position: return "Position";
        case Prop::Rotation: return "Rotation";
        case Prop::Scale: return "Scale";
        case Prop::Active: return "Active";
        default: return "";
        }
    }
    inline Prop PropFromName(const std::string& s) {
        if (s == "Position") return Prop::Position;
        if (s == "Rotation") return Prop::Rotation;
        if (s == "Scale") return Prop::Scale;
        if (s == "Active") return Prop::Active;
        return Prop::Count;
    }
    inline const char* InterpName(Interp i) { return i == Interp::Smooth ? "Smooth" : i == Interp::Step ? "Step" : "Linear"; }
    inline Interp InterpFromName(const std::string& s) { return s == "Smooth" ? Interp::Smooth : s == "Step" ? Interp::Step : Interp::Linear; }

    // 値 : Position / Scale は x y z、Rotation はクォータニオン x y z w、Active は x (0 / 1)
    struct Value {
        float v[4]{ 0.0f, 0.0f, 0.0f, 1.0f };
        static Value FromVector(const Vector3& a) { Value r; r.v[0] = a.x; r.v[1] = a.y; r.v[2] = a.z; r.v[3] = 0.0f; return r; }
        static Value FromQuat(const Quaternion& q) { Value r; r.v[0] = q.x; r.v[1] = q.y; r.v[2] = q.z; r.v[3] = q.w; return r; }
        static Value FromBool(bool b) { Value r; r.v[0] = b ? 1.0f : 0.0f; r.v[1] = r.v[2] = r.v[3] = 0.0f; return r; }
        Vector3 AsVector() const { return Vector3{ v[0], v[1], v[2] }; }
        Quaternion AsQuat() const { return Quaternion(v[0], v[1], v[2], v[3]); }
        bool AsBool() const { return v[0] > 0.5f; }
    };

    // 回転のキーの値が同じか (q と -q は同じ回転)
    inline bool SameValue(Prop prop, const Value& a, const Value& b, float eps = 1.0e-4f) {
        if (prop == Prop::Active) return a.AsBool() == b.AsBool();
        if (prop == Prop::Rotation) {
            const float d = a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2] + a.v[3] * b.v[3];
            return std::fabs(d) > 1.0f - eps * 0.1f;
        }
        return std::fabs(a.v[0] - b.v[0]) < eps && std::fabs(a.v[1] - b.v[1]) < eps && std::fabs(a.v[2] - b.v[2]) < eps;
    }

    // q0 → q1 を t で (近い方を回る)
    inline Quaternion SlerpShortest(const Quaternion& a, Quaternion b, float t) {
        float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if (d < 0.0f) { b = Quaternion(-b.x, -b.y, -b.z, -b.w); d = -d; }
        float wa, wb;
        if (d > 0.9995f) { wa = 1.0f - t; wb = t; } else {
            const float th = std::acos((std::min)(d, 1.0f));
            const float s = std::sin(th);
            wa = std::sin((1.0f - t) * th) / s;
            wb = std::sin(t * th) / s;
        }
        Quaternion r(a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb);
        const float n = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        if (n > 0.0f) { r.x /= n; r.y /= n; r.z /= n; r.w /= n; } else r = Quaternion();
        return r;
    }

    inline Value Blend(Prop prop, const Value& a, const Value& b, float t) {
        if (prop == Prop::Rotation) return Value::FromQuat(SlerpShortest(a.AsQuat(), b.AsQuat(), t));
        if (prop == Prop::Active) return t < 0.5f ? a : b;
        Value r;
        for (int i = 0; i < 4; ++i) r.v[i] = a.v[i] + (b.v[i] - a.v[i]) * t;
        return r;
    }

    struct Key {
        float time = 0.0f;                          // 秒
        Value value;
        Interp interp = Interp::Linear;             // このキーから次のキーまでの動き方
        Vector3 euler{ 0.0f, 0.0f, 0.0f };          // 回転のキー : 表示用の角度 (度。入れた数字を覚えておく)
        uint32_t uid = 0;                           // エディタで選ぶ用 (保存しない)
    };

    struct Track {
        std::string path;
        Prop prop = Prop::Rotation;
        std::vector<Key> keys;                      // time の順

        void Sort() { std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.time < b.time; }); }

        // 時刻 t の値 (キーが無ければ false)。範囲の外は端のキー
        bool Sample(float t, Value& out) const {
            if (keys.empty()) return false;
            if (t <= keys.front().time || keys.size() == 1) { out = keys.front().value; return true; }
            if (t >= keys.back().time) { out = keys.back().value; return true; }
            size_t i = 0;
            while (i + 1 < keys.size() && keys[i + 1].time <= t) ++i;
            const Key& a = keys[i];
            const Key& b = keys[i + 1];
            const float span = b.time - a.time;
            float u = span > 1.0e-6f ? (t - a.time) / span : 1.0f;
            if (a.interp == Interp::Step) u = 0.0f;
            else if (a.interp == Interp::Smooth) u = u * u * (3.0f - 2.0f * u);
            out = Blend(prop, a.value, b.value, u);
            return true;
        }
    };

    struct Event {
        float time = 0.0f;
        std::string name;
        uint32_t uid = 0;
    };

    inline uint32_t NextUid() { static uint32_t n = 0; return ++n; }

    struct Clip {
        float length = 1.0f;                        // 秒
        float frameRate = 60.0f;                    // エディタのコマ (キーはこの間隔にそろう)
        bool loop = true;
        std::vector<Track> tracks;
        std::vector<Event> events;

        Track* Find(const std::string& path, Prop prop) {
            for (auto& t : tracks) if (t.path == path && t.prop == prop) return &t;
            return nullptr;
        }
        const Track* Find(const std::string& path, Prop prop) const {
            for (const auto& t : tracks) if (t.path == path && t.prop == prop) return &t;
            return nullptr;
        }
        Track& Ensure(const std::string& path, Prop prop) {
            if (Track* t = Find(path, prop)) return *t;
            Track t; t.path = path; t.prop = prop;
            tracks.push_back(std::move(t));
            return tracks.back();
        }
        // 同じ時刻 (半コマ以内) にキーがあれば値を書き換え、無ければ足す。そのキーの uid を返す
        uint32_t SetKey(const std::string& path, Prop prop, float time, const Value& value, Interp interp = Interp::Smooth,
            const Vector3* euler = nullptr) {
            Track& t = Ensure(path, prop);
            const float eps = 0.5f / (std::max)(frameRate, 1.0f);
            for (auto& k : t.keys) {
                if (std::fabs(k.time - time) < eps) {
                    k.value = value;
                    if (euler) k.euler = *euler; else if (prop == Prop::Rotation) k.euler = Quaternion::ToEulerDegrees(value.AsQuat());
                    return k.uid;
                }
            }
            Key k; k.time = time; k.value = value; k.interp = interp; k.uid = NextUid();
            if (euler) k.euler = *euler; else if (prop == Prop::Rotation) k.euler = Quaternion::ToEulerDegrees(value.AsQuat());
            t.keys.push_back(k);
            t.Sort();
            return k.uid;
        }
        // 一番後ろのキーの時刻
        float LastKeyTime() const {
            float m = 0.0f;
            for (const auto& t : tracks) if (!t.keys.empty()) m = (std::max)(m, t.keys.back().time);
            return m;
        }
        void RemoveEmptyTracks() {
            tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](const Track& t) { return t.keys.empty(); }), tracks.end());
        }
        // 時間をコマにそろえる
        float Snap(float t) const {
            const float fr = (std::max)(frameRate, 1.0f);
            return std::round(t * fr) / fr;
        }

        // ---------------- JSON ----------------
        nlohmann::json ToJson() const {
            using nlohmann::json;
            json j;
            j["version"] = 1;
            j["length"] = length;
            j["frameRate"] = frameRate;
            j["loop"] = loop;
            json tr = json::array();
            for (const auto& t : tracks) {
                json tj;
                tj["path"] = t.path;
                tj["property"] = PropName(t.prop);
                json keys = json::array();
                for (const auto& k : t.keys) {
                    json kj;
                    kj["t"] = k.time;
                    if (t.prop == Prop::Rotation) {
                        kj["q"] = json::array({ k.value.v[0], k.value.v[1], k.value.v[2], k.value.v[3] });
                        kj["euler"] = json::array({ k.euler.x, k.euler.y, k.euler.z });
                    } else if (t.prop == Prop::Active) {
                        kj["v"] = k.value.AsBool();
                    } else {
                        kj["v"] = json::array({ k.value.v[0], k.value.v[1], k.value.v[2] });
                    }
                    if (k.interp != Interp::Linear) kj["interp"] = InterpName(k.interp);
                    keys.push_back(std::move(kj));
                }
                tj["keys"] = std::move(keys);
                tr.push_back(std::move(tj));
            }
            j["tracks"] = std::move(tr);
            json ev = json::array();
            for (const auto& e : events) ev.push_back(json{ { "t", e.time }, { "name", e.name } });
            j["events"] = std::move(ev);
            return j;
        }

        static Clip FromJson(const nlohmann::json& j) {
            Clip c;
            if (!j.is_object()) return c;
            auto num = [](const nlohmann::json& a, size_t i, float d) { return (a.is_array() && a.size() > i && a[i].is_number()) ? a[i].get<float>() : d; };
            c.length = j.value("length", 1.0f);
            c.frameRate = j.value("frameRate", 60.0f);
            c.loop = j.value("loop", true);
            if (j.contains("tracks") && j["tracks"].is_array()) {
                for (const auto& tj : j["tracks"]) {
                    if (!tj.is_object()) continue;
                    Track t;
                    t.path = tj.value("path", std::string());
                    t.prop = PropFromName(tj.value("property", std::string("Rotation")));
                    if (t.prop == Prop::Count) continue;
                    if (tj.contains("keys") && tj["keys"].is_array()) {
                        for (const auto& kj : tj["keys"]) {
                            if (!kj.is_object()) continue;
                            Key k;
                            k.uid = NextUid();
                            k.time = kj.value("t", 0.0f);
                            k.interp = InterpFromName(kj.value("interp", std::string("Linear")));
                            if (t.prop == Prop::Rotation) {
                                if (kj.contains("q")) {
                                    const auto& q = kj["q"];
                                    k.value.v[0] = num(q, 0, 0.0f); k.value.v[1] = num(q, 1, 0.0f); k.value.v[2] = num(q, 2, 0.0f); k.value.v[3] = num(q, 3, 1.0f);
                                    if (kj.contains("euler")) {
                                        const auto& e = kj["euler"];
                                        k.euler = Vector3{ num(e, 0, 0.0f), num(e, 1, 0.0f), num(e, 2, 0.0f) };
                                    } else k.euler = Quaternion::ToEulerDegrees(k.value.AsQuat());
                                } else if (kj.contains("euler")) {          // 手で書いたファイル : 角度だけでもよい
                                    const auto& e = kj["euler"];
                                    k.euler = Vector3{ num(e, 0, 0.0f), num(e, 1, 0.0f), num(e, 2, 0.0f) };
                                    k.value = Value::FromQuat(Quaternion::MakeFromEulerDegrees(k.euler));
                                }
                            } else if (t.prop == Prop::Active) {
                                const auto it = kj.find("v");
                                k.value = Value::FromBool(it != kj.end() && ((it->is_boolean() && it->get<bool>()) || (it->is_number() && it->get<float>() > 0.5f)));
                            } else {
                                const auto it = kj.find("v");
                                const float d = t.prop == Prop::Scale ? 1.0f : 0.0f;
                                if (it != kj.end()) k.value = Value::FromVector(Vector3{ num(*it, 0, d), num(*it, 1, d), num(*it, 2, d) });
                                else k.value = Value::FromVector(Vector3{ d, d, d });
                            }
                            t.keys.push_back(k);
                        }
                    }
                    t.Sort();
                    c.tracks.push_back(std::move(t));
                }
            }
            if (j.contains("events") && j["events"].is_array()) {
                for (const auto& ej : j["events"]) {
                    if (!ej.is_object()) continue;
                    Event e; e.time = ej.value("t", 0.0f); e.name = ej.value("name", std::string()); e.uid = NextUid();
                    c.events.push_back(std::move(e));
                }
                std::stable_sort(c.events.begin(), c.events.end(), [](const Event& a, const Event& b) { return a.time < b.time; });
            }
            return c;
        }
    };

    // ---------------- コントローラー ----------------
    enum class ParamType { Float = 0, Int, Bool, Trigger };
    inline const char* ParamTypeName(ParamType t) {
        switch (t) { case ParamType::Int: return "Int"; case ParamType::Bool: return "Bool"; case ParamType::Trigger: return "Trigger"; default: return "Float"; }
    }
    inline ParamType ParamTypeFromName(const std::string& s) {
        return s == "Int" ? ParamType::Int : s == "Bool" ? ParamType::Bool : s == "Trigger" ? ParamType::Trigger : ParamType::Float;
    }

    enum class CondMode { If = 0, IfNot, Greater, Less, Equals, NotEqual };
    inline const char* CondModeName(CondMode m) {
        switch (m) {
        case CondMode::IfNot: return "IfNot"; case CondMode::Greater: return "Greater"; case CondMode::Less: return "Less";
        case CondMode::Equals: return "Equals"; case CondMode::NotEqual: return "NotEqual"; default: return "If";
        }
    }
    inline CondMode CondModeFromName(const std::string& s) {
        if (s == "IfNot") return CondMode::IfNot;
        if (s == "Greater") return CondMode::Greater;
        if (s == "Less") return CondMode::Less;
        if (s == "Equals") return CondMode::Equals;
        if (s == "NotEqual") return CondMode::NotEqual;
        return CondMode::If;
    }

    struct Param { std::string name; ParamType type = ParamType::Trigger; float defaultValue = 0.0f; };
    struct Condition { std::string param; CondMode mode = CondMode::If; float threshold = 0.0f; };
    struct Transition {
        std::string from;                           // "" = Any State
        std::string to;
        bool hasExitTime = false;
        float exitTime = 1.0f;                      // from のクリップの進み具合 (0〜1)
        float duration = 0.15f;                     // クロスフェードの秒数
        std::vector<Condition> conditions;
    };
    struct State { std::string name; std::string clip; float speed = 1.0f; };

    struct Controller {
        std::string defaultState;
        std::vector<State> states;
        std::vector<Param> parameters;
        std::vector<Transition> transitions;

        int FindState(const std::string& name) const {
            for (size_t i = 0; i < states.size(); ++i) if (states[i].name == name) return static_cast<int>(i);
            return -1;
        }
        const Param* FindParam(const std::string& name) const {
            for (const auto& p : parameters) if (p.name == name) return &p;
            return nullptr;
        }

        nlohmann::json ToJson() const {
            using nlohmann::json;
            json j;
            j["version"] = 1;
            j["defaultState"] = defaultState;
            json st = json::array();
            for (const auto& s : states) st.push_back(json{ { "name", s.name }, { "clip", s.clip }, { "speed", s.speed } });
            j["states"] = std::move(st);
            json pa = json::array();
            for (const auto& p : parameters) pa.push_back(json{ { "name", p.name }, { "type", ParamTypeName(p.type) }, { "default", p.defaultValue } });
            j["parameters"] = std::move(pa);
            json tr = json::array();
            for (const auto& t : transitions) {
                json c = json::array();
                for (const auto& k : t.conditions) c.push_back(json{ { "param", k.param }, { "mode", CondModeName(k.mode) }, { "threshold", k.threshold } });
                tr.push_back(json{ { "from", t.from }, { "to", t.to }, { "hasExitTime", t.hasExitTime }, { "exitTime", t.exitTime },
                    { "duration", t.duration }, { "conditions", std::move(c) } });
            }
            j["transitions"] = std::move(tr);
            return j;
        }

        static Controller FromJson(const nlohmann::json& j) {
            Controller c;
            if (!j.is_object()) return c;
            c.defaultState = j.value("defaultState", std::string());
            if (j.contains("states") && j["states"].is_array())
                for (const auto& s : j["states"]) if (s.is_object())
                    c.states.push_back(State{ s.value("name", std::string()), s.value("clip", std::string()), s.value("speed", 1.0f) });
            if (j.contains("parameters") && j["parameters"].is_array())
                for (const auto& p : j["parameters"]) if (p.is_object())
                    c.parameters.push_back(Param{ p.value("name", std::string()), ParamTypeFromName(p.value("type", std::string("Trigger"))), p.value("default", 0.0f) });
            if (j.contains("transitions") && j["transitions"].is_array()) {
                for (const auto& t : j["transitions"]) {
                    if (!t.is_object()) continue;
                    Transition tr;
                    tr.from = t.value("from", std::string());
                    tr.to = t.value("to", std::string());
                    tr.hasExitTime = t.value("hasExitTime", false);
                    tr.exitTime = t.value("exitTime", 1.0f);
                    tr.duration = t.value("duration", 0.15f);
                    if (t.contains("conditions") && t["conditions"].is_array())
                        for (const auto& k : t["conditions"]) if (k.is_object())
                            tr.conditions.push_back(Condition{ k.value("param", std::string()), CondModeFromName(k.value("mode", std::string("If"))), k.value("threshold", 0.0f) });
                    c.transitions.push_back(std::move(tr));
                }
            }
            if (c.defaultState.empty() && !c.states.empty()) c.defaultState = c.states.front().name;
            return c;
        }
    };

    // ---------------- ファイル ----------------
    inline bool LoadJsonFile(const std::string& path, nlohmann::json& out) {
        std::ifstream f(std::filesystem::path(path), std::ios::binary);
        if (!f) return false;
        out = nlohmann::json::parse(f, nullptr, false);
        return !out.is_discarded();
    }
    inline bool SaveJsonFile(const std::string& path, const nlohmann::json& j) {
        std::error_code ec;
        const std::filesystem::path p = std::filesystem::path(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << j.dump(2);
        return static_cast<bool>(f);
    }
    inline bool LoadClip(const std::string& path, Clip& out) {
        nlohmann::json j;
        if (!LoadJsonFile(path, j)) return false;
        out = Clip::FromJson(j);
        return true;
    }
    inline bool SaveClip(const std::string& path, const Clip& c) { return SaveJsonFile(path, c.ToJson()); }
    inline bool LoadController(const std::string& path, Controller& out) {
        nlohmann::json j;
        if (!LoadJsonFile(path, j)) return false;
        out = Controller::FromJson(j);
        return true;
    }
    inline bool SaveController(const std::string& path, const Controller& c) { return SaveJsonFile(path, c.ToJson()); }

    inline bool EndsWith(const std::string& s, const char* tail) {
        const std::string t(tail);
        if (s.size() < t.size()) return false;
        for (size_t i = 0; i < t.size(); ++i) {
            char a = s[s.size() - t.size() + i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (a != t[i]) return false;
        }
        return true;
    }
    inline bool IsClipFile(const std::string& path) { return EndsWith(path, kClipExtension); }
    inline bool IsControllerFile(const std::string& path) { return EndsWith(path, kControllerExtension); }

} // namespace EGGEngine::Anim
