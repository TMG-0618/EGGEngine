#include "ScriptBindings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <new>
#include <random>
#include <set>
#include <sstream>

#include <angelscript.h>
#include "externals/angelscript/add_on/scriptstdstring/scriptstdstring.h"
#include "externals/angelscript/add_on/scriptarray/scriptarray.h"
#include "externals/angelscript/add_on/scripthandle/scripthandle.h"
#include "externals/angelscript/add_on/scriptdictionary/scriptdictionary.h"
#include "EGGEngine/Component/CameraRigComponents.h"
#include "EGGEngine/Math/Quaternion/Quaternion.h"
#include "EGGEngine/Core/GameData.h"

namespace EGGEngine::ScriptApi {

    namespace {

        Backend* g_backend = nullptr;
        asIScriptEngine* g_engine = nullptr;
        TimeState g_time;

        constexpr float kPi = 3.14159265358979323846f;
        constexpr float kDeg2Rad = kPi / 180.0f;
        constexpr float kRad2Deg = 180.0f / kPi;

        // ============================================================
        // Vector3 / Vector2 / Color
        // ============================================================
        Vec3 V3(float x, float y, float z) { return Vec3{ x, y, z }; }
        float Len3(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
        Vec3 Norm3(const Vec3& v) {
            const float l = Len3(v);
            return l > 1e-6f ? V3(v.x / l, v.y / l, v.z / l) : V3(0.0f, 0.0f, 0.0f);
        }
        std::string Num(float f) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.2f", f);
            return buf;
        }

        void Vec3Default(Vec3* self) { new (self) Vec3{ 0.0f, 0.0f, 0.0f }; }
        void Vec3Init(float x, float y, float z, Vec3* self) { new (self) Vec3{ x, y, z }; }
        void Vec3Init2(float x, float y, Vec3* self) { new (self) Vec3{ x, y, 0.0f }; }
        Vec3 Vec3Add(const Vec3& a, const Vec3& b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
        Vec3 Vec3Sub(const Vec3& a, const Vec3& b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
        Vec3 Vec3Mul(const Vec3& a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
        Vec3 Vec3Div(const Vec3& a, float s) { return s != 0.0f ? V3(a.x / s, a.y / s, a.z / s) : V3(0.0f, 0.0f, 0.0f); }
        Vec3 Vec3Neg(const Vec3& a) { return V3(-a.x, -a.y, -a.z); }
        Vec3& Vec3AddAssign(const Vec3& b, Vec3& a) { a = Vec3Add(a, b); return a; }
        Vec3& Vec3SubAssign(const Vec3& b, Vec3& a) { a = Vec3Sub(a, b); return a; }
        Vec3& Vec3MulAssign(float s, Vec3& a) { a = Vec3Mul(a, s); return a; }
        Vec3& Vec3DivAssign(float s, Vec3& a) { a = Vec3Div(a, s); return a; }
        bool Vec3Equals(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
        float Vec3Magnitude(const Vec3& a) { return Len3(a); }
        float Vec3SqrMagnitude(const Vec3& a) { return a.x * a.x + a.y * a.y + a.z * a.z; }
        Vec3 Vec3Normalized(const Vec3& a) { return Norm3(a); }
        void Vec3Normalize(Vec3& a) { a = Norm3(a); }
        std::string Vec3ToString(const Vec3& a) { return "(" + Num(a.x) + ", " + Num(a.y) + ", " + Num(a.z) + ")"; }

        // ---- Quaternion (回転)。計算はエンジンの Quaternion クラスでする ----
        ::Quaternion ToQ(const Quat& q) { return ::Quaternion(q.x, q.y, q.z, q.w); }
        Quat FromQ(const ::Quaternion& q) { return Quat{ q.x, q.y, q.z, q.w }; }
        ::Vector3 ToV(const Vec3& v) { return ::Vector3{ v.x, v.y, v.z }; }
        Vec3 FromV(const ::Vector3& v) { return Vec3{ v.x, v.y, v.z }; }
        const Quat kQIdentity{ 0.0f, 0.0f, 0.0f, 1.0f };
        void QuatDefault(Quat* self) { new (self) Quat{ 0.0f, 0.0f, 0.0f, 1.0f }; }
        void QuatInit(float x, float y, float z, float w, Quat* self) { new (self) Quat{ x, y, z, w }; }
        Quat QuatMul(const Quat& a, const Quat& b) { return FromQ(::Quaternion::Multiply(ToQ(a), ToQ(b))); }
        Vec3 QuatMulVec(const Quat& q, const Vec3& v) { return FromV(::Quaternion::RotateVector(ToV(v), ToQ(q))); }
        Quat& QuatMulAssign(const Quat& b, Quat& self) { self = QuatMul(self, b); return self; }
        bool QuatEquals(const Quat& a, const Quat& b) { return ::Quaternion::SameRotation(ToQ(a), ToQ(b), 1.0e-6f); }
        Vec3 QuatEuler(const Quat& q) { return FromV(::Quaternion::ToEulerDegrees(ToQ(q))); }
        Quat QuatInverse(const Quat& q) { return FromQ(::Quaternion::Inverse(ToQ(q))); }
        Quat QuatNormalized(const Quat& q) { return FromQ(::Quaternion::Normalize(ToQ(q))); }
        std::string QuatToString(const Quat& q) { return "(" + Num(q.x) + ", " + Num(q.y) + ", " + Num(q.z) + ", " + Num(q.w) + ")"; }
        std::string QuatAddStr(const std::string& s, const Quat& q) { return QuatToString(q) + s; }
        std::string QuatAddStrR(const std::string& s, const Quat& q) { return s + QuatToString(q); }
        Quat QEuler(float x, float y, float z) { return FromQ(::Quaternion::MakeFromEulerDegrees(::Vector3{ x, y, z })); }
        Quat QEulerV(const Vec3& e) { return QEuler(e.x, e.y, e.z); }
        Quat QAngleAxis(float angle, const Vec3& axis) { return FromQ(::Quaternion::MakeRotateAxisAngleQuaternion(ToV(axis), angle * kDeg2Rad)); }
        Quat QLookRotation(const Vec3& forward) { return FromQ(::Quaternion::LookRotation(ToV(forward))); }
        Quat QLookRotationUp(const Vec3& forward, const Vec3& up) { return FromQ(::Quaternion::LookRotation(ToV(forward), ToV(up))); }
        Quat QFromTo(const Vec3& from, const Vec3& to) {
            return FromQ(::Quaternion::DirectionToDirection(::Vector3::Normalize(ToV(from)), ::Vector3::Normalize(ToV(to))));
        }
        Quat QSlerp(const Quat& a, const Quat& b, float t) { return FromQ(::Quaternion::Slerp(ToQ(a), ToQ(b), (std::clamp)(t, 0.0f, 1.0f))); }
        Quat QSlerpUnclamped(const Quat& a, const Quat& b, float t) { return FromQ(::Quaternion::Slerp(ToQ(a), ToQ(b), t)); }
        float QDot(const Quat& a, const Quat& b) { return ::Quaternion::Dot(ToQ(a), ToQ(b)); }
        // 2 つの回転の間の角度 (度)
        float QAngle(const Quat& a, const Quat& b) {
            const float d = (std::min)(1.0f, std::fabs(::Quaternion::Dot(::Quaternion::Normalize(ToQ(a)), ::Quaternion::Normalize(ToQ(b)))));
            return 2.0f * std::acos(d) * kRad2Deg;
        }
        // from から to へ、最大 maxDegrees 度だけ近づける
        Quat QRotateTowards(const Quat& from, const Quat& to, float maxDegrees) {
            const float angle = QAngle(from, to);
            if (angle <= 1.0e-4f) return to;
            return QSlerp(from, to, (std::min)(1.0f, maxDegrees / angle));
        }
        std::string Vec3AddStr(const std::string& s, const Vec3& a) { return Vec3ToString(a) + s; }
        std::string Vec3AddStrR(const std::string& s, const Vec3& a) { return s + Vec3ToString(a); }
        float Vec3Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
        Vec3 Vec3Cross(const Vec3& a, const Vec3& b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
        float Vec3Distance(const Vec3& a, const Vec3& b) { return Len3(Vec3Sub(a, b)); }
        Vec3 Vec3Lerp(const Vec3& a, const Vec3& b, float t) {
            t = (std::clamp)(t, 0.0f, 1.0f);
            return V3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
        }
        Vec3 Vec3MoveTowards(const Vec3& a, const Vec3& b, float maxDelta) {
            const Vec3 d = Vec3Sub(b, a);
            const float l = Len3(d);
            if (l <= maxDelta || l < 1e-6f) return b;
            return Vec3Add(a, Vec3Mul(d, maxDelta / l));
        }
        Vec3 Vec3Scale(const Vec3& a, const Vec3& b) { return V3(a.x * b.x, a.y * b.y, a.z * b.z); }
        float Vec3Angle(const Vec3& a, const Vec3& b) {
            const float l = Len3(a) * Len3(b);
            if (l < 1e-6f) return 0.0f;
            return std::acos((std::clamp)(Vec3Dot(a, b) / l, -1.0f, 1.0f)) * kRad2Deg;
        }
        Vec3 Vec3ClampMagnitude(const Vec3& a, float maxLength) {
            const float l = Len3(a);
            return l > maxLength && l > 1e-6f ? Vec3Mul(a, maxLength / l) : a;
        }

        Vec2 V2(float x, float y) { return Vec2{ x, y }; }
        void Vec2Default(Vec2* self) { new (self) Vec2{ 0.0f, 0.0f }; }
        void Vec2Init(float x, float y, Vec2* self) { new (self) Vec2{ x, y }; }
        Vec2 Vec2Add(const Vec2& a, const Vec2& b) { return V2(a.x + b.x, a.y + b.y); }
        Vec2 Vec2Sub(const Vec2& a, const Vec2& b) { return V2(a.x - b.x, a.y - b.y); }
        Vec2 Vec2Mul(const Vec2& a, float s) { return V2(a.x * s, a.y * s); }
        Vec2 Vec2Div(const Vec2& a, float s) { return s != 0.0f ? V2(a.x / s, a.y / s) : V2(0.0f, 0.0f); }
        Vec2 Vec2Neg(const Vec2& a) { return V2(-a.x, -a.y); }
        Vec2& Vec2AddAssign(const Vec2& b, Vec2& a) { a = Vec2Add(a, b); return a; }
        Vec2& Vec2SubAssign(const Vec2& b, Vec2& a) { a = Vec2Sub(a, b); return a; }
        Vec2& Vec2MulAssign(float s, Vec2& a) { a = Vec2Mul(a, s); return a; }
        bool Vec2Equals(const Vec2& a, const Vec2& b) { return a.x == b.x && a.y == b.y; }
        float Vec2Magnitude(const Vec2& a) { return std::sqrt(a.x * a.x + a.y * a.y); }
        float Vec2SqrMagnitude(const Vec2& a) { return a.x * a.x + a.y * a.y; }
        Vec2 Vec2Normalized(const Vec2& a) {
            const float l = Vec2Magnitude(a);
            return l > 1e-6f ? V2(a.x / l, a.y / l) : V2(0.0f, 0.0f);
        }
        std::string Vec2ToString(const Vec2& a) { return "(" + Num(a.x) + ", " + Num(a.y) + ")"; }
        std::string Vec2AddStr(const std::string& s, const Vec2& a) { return Vec2ToString(a) + s; }
        std::string Vec2AddStrR(const std::string& s, const Vec2& a) { return s + Vec2ToString(a); }
        float Vec2Dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
        float Vec2Distance(const Vec2& a, const Vec2& b) { return Vec2Magnitude(Vec2Sub(a, b)); }
        Vec2 Vec2Lerp(const Vec2& a, const Vec2& b, float t) {
            t = (std::clamp)(t, 0.0f, 1.0f);
            return V2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
        }

        void ColorDefault(Color* self) { new (self) Color{ 1.0f, 1.0f, 1.0f, 1.0f }; }
        void ColorInit(float r, float g, float b, float a, Color* self) { new (self) Color{ r, g, b, a }; }
        bool ColorEquals(const Color& a, const Color& b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }
        Color ColorMul(const Color& a, float s) { return Color{ a.r * s, a.g * s, a.b * s, a.a * s }; }
        Color ColorLerp(const Color& a, const Color& b, float t) {
            t = (std::clamp)(t, 0.0f, 1.0f);
            return Color{ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t };
        }

        // 定数 (Vector3::up など)
        const Vec3 kV3Zero{ 0, 0, 0 }, kV3One{ 1, 1, 1 }, kV3Up{ 0, 1, 0 }, kV3Down{ 0, -1, 0 },
            kV3Left{ -1, 0, 0 }, kV3Right{ 1, 0, 0 }, kV3Forward{ 0, 0, 1 }, kV3Back{ 0, 0, -1 };
        const Vec2 kV2Zero{ 0, 0 }, kV2One{ 1, 1 }, kV2Up{ 0, 1 }, kV2Down{ 0, -1 }, kV2Left{ -1, 0 }, kV2Right{ 1, 0 };
        const Color kWhite{ 1, 1, 1, 1 }, kBlack{ 0, 0, 0, 1 }, kRed{ 1, 0, 0, 1 }, kGreen{ 0, 1, 0, 1 }, kBlue{ 0, 0, 1, 1 },
            kYellow{ 1, 0.92f, 0.016f, 1 }, kCyan{ 0, 1, 1, 1 }, kMagenta{ 1, 0, 1, 1 }, kGray{ 0.5f, 0.5f, 0.5f, 1 }, kClear{ 0, 0, 0, 0 };

        // ============================================================
        // Mathf / Random
        // ============================================================
        float MClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
        int MClampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
        float MClamp01(float v) { return MClamp(v, 0.0f, 1.0f); }
        float MLerp(float a, float b, float t) { return a + (b - a) * MClamp01(t); }
        float MLerpUnclamped(float a, float b, float t) { return a + (b - a) * t; }
        float MInverseLerp(float a, float b, float v) { return a != b ? MClamp01((v - a) / (b - a)) : 0.0f; }
        float MMoveTowards(float a, float b, float d) { return std::fabs(b - a) <= d ? b : a + (b > a ? d : -d); }
        float MDeltaAngle(float a, float b) {
            float d = std::fmod(b - a, 360.0f);
            if (d > 180.0f) d -= 360.0f;
            if (d < -180.0f) d += 360.0f;
            return d;
        }
        float MMoveTowardsAngle(float a, float b, float d) { return MMoveTowards(a, a + MDeltaAngle(a, b), d); }
        float MLerpAngle(float a, float b, float t) { return a + MDeltaAngle(a, b) * MClamp01(t); }
        float MSign(float v) { return v < 0.0f ? -1.0f : 1.0f; }
        float MRepeat(float t, float len) { return len != 0.0f ? t - std::floor(t / len) * len : 0.0f; }
        float MPingPong(float t, float len) {
            t = MRepeat(t, len * 2.0f);
            return len - std::fabs(t - len);
        }
        bool MApproximately(float a, float b) { return std::fabs(a - b) < 1e-5f * (std::max)(1.0f, (std::max)(std::fabs(a), std::fabs(b))); }
        float MSmoothStep(float a, float b, float t) {
            t = MClamp01(t);
            t = t * t * (3.0f - 2.0f * t);
            return a + (b - a) * t;
        }
        float MMinF(float a, float b) { return a < b ? a : b; }
        float MMaxF(float a, float b) { return a > b ? a : b; }
        int MMinI(int a, int b) { return a < b ? a : b; }
        int MMaxI(int a, int b) { return a > b ? a : b; }
        float MAbsF(float a) { return std::fabs(a); }
        int MAbsI(int a) { return a < 0 ? -a : a; }
        float MSin(float a) { return std::sin(a); }
        float MCos(float a) { return std::cos(a); }
        float MTan(float a) { return std::tan(a); }
        float MAsin(float a) { return std::asin(a); }
        float MAcos(float a) { return std::acos(a); }
        float MAtan(float a) { return std::atan(a); }
        float MAtan2(float y, float x) { return std::atan2(y, x); }
        float MSqrt(float a) { return std::sqrt(a); }
        float MPow(float a, float b) { return std::pow(a, b); }
        float MExp(float a) { return std::exp(a); }
        float MLog(float a) { return std::log(a); }
        float MFloor(float a) { return std::floor(a); }
        float MCeil(float a) { return std::ceil(a); }
        float MRound(float a) { return std::round(a); }
        int MFloorToInt(float a) { return static_cast<int>(std::floor(a)); }
        int MCeilToInt(float a) { return static_cast<int>(std::ceil(a)); }
        int MRoundToInt(float a) { return static_cast<int>(std::lround(a)); }
        const float kMathPi = kPi, kMathDeg2Rad = kDeg2Rad, kMathRad2Deg = kRad2Deg, kMathEpsilon = 1e-6f, kMathInfinity = 3.4e38f;

        std::mt19937& Rng() {
            static std::mt19937 rng{ std::random_device{}() };
            return rng;
        }
        float RandRange(float lo, float hi) {
            if (hi < lo) std::swap(lo, hi);
            return std::uniform_real_distribution<float>(lo, hi)(Rng());
        }
        // 整数は hi を含まない (Unity と同じ)
        int RandRangeI(int lo, int hi) {
            if (hi <= lo) return lo;
            return std::uniform_int_distribution<int>(lo, hi - 1)(Rng());
        }
        float RandValue() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(Rng()); }
        Vec3 RandInsideSphere() {
            for (;;) {
                const Vec3 v{ RandRange(-1, 1), RandRange(-1, 1), RandRange(-1, 1) };
                if (Vec3SqrMagnitude(v) <= 1.0f) return v;
            }
        }
        Vec2 RandInsideCircle() {
            for (;;) {
                const Vec2 v{ RandRange(-1, 1), RandRange(-1, 1) };
                if (Vec2SqrMagnitude(v) <= 1.0f) return v;
            }
        }
        void RandSeed(int seed) { Rng().seed(static_cast<uint32_t>(seed)); }

        // ============================================================
        // GameObject / Transform
        // ============================================================
        Backend& B() { return *g_backend; }

        void GODefault(ObjectRef* self) { new (self) ObjectRef{ 0 }; }
        bool GOIsValid(const ObjectRef& o) { return o.id != 0 && B().IsValid(o.id); }
        bool GOEquals(const ObjectRef& a, const ObjectRef& b) { return a.id == b.id; }
        uint32_t GOId(const ObjectRef& o) { return o.id; }
        std::string GOName(const ObjectRef& o) { return o.id ? B().GetName(o.id) : std::string(); }
        std::string GOTag(const ObjectRef& o) { return o.id ? B().GetTag(o.id) : std::string(); }
        void GOSetTag(const std::string& tag, const ObjectRef& o) { if (o.id) B().SetTag(o.id, tag); }
        bool GOCompareTag(const std::string& tag, const ObjectRef& o) { return o.id && B().GetTag(o.id) == tag; }
        bool GOActiveSelf(const ObjectRef& o) { return o.id && B().IsActive(o.id); }
        bool GOActiveInHierarchy(const ObjectRef& o) { return o.id && B().IsActiveInHierarchy(o.id); }
        void GOSetActive(bool active, const ObjectRef& o) { if (o.id) B().SetActive(o.id, active); }
        TransformRef* GOTransform(const ObjectRef& o) { return new TransformRef(o.id); }
        ObjectRef GOParent(const ObjectRef& o) { return ObjectRef{ o.id ? B().GetParent(o.id) : 0u }; }
        ObjectRef GOFindChild(const std::string& name, const ObjectRef& o) { return ObjectRef{ o.id ? B().FindInChildren(o.id, name) : 0u }; }
        std::string GOToString(const ObjectRef& o) { return o.id ? B().GetName(o.id) + " (#" + std::to_string(o.id) + ")" : std::string("null"); }
        std::string GOAddStrR(const std::string& s, const ObjectRef& o) { return s + GOToString(o); }
        std::string GOAddStr(const std::string& s, const ObjectRef& o) { return GOToString(o) + s; }

        CScriptHandle GOGetComponent(const std::string& typeName, const ObjectRef& o) {
            CScriptHandle handle;
            if (!o.id) return handle;
            void* found = B().FindScriptObject(o.id, typeName);
            if (found) {
                asIScriptObject* obj = static_cast<asIScriptObject*>(found);
                handle.Set(obj, obj->GetObjectType());
            }
            return handle;
        }

        bool GOExecuteAction(const std::string& label, float value, const ObjectRef& o) {
            return o.id && !label.empty() && B().ExecuteAction(o.id, label, value);
        }
        bool GOPlayAnimation(const std::string& label, const ObjectRef& o) { return GOExecuteAction(label, 1.0f, o); }
        bool GOStopAnimation(const std::string& label, const ObjectRef& o) { return GOExecuteAction(label, -1.0f, o); }
        // サウンドのコンポーネントは「押して、すぐ離す」(次に呼んだときもまた動くように)
        bool GOTriggerSound(const std::string& label, const ObjectRef& o) {
            const bool found = GOExecuteAction(label, 1.0f, o);
            if (found) GOExecuteAction(label, 0.0f, o);
            return found;
        }

        bool GOHasRigidbody(const ObjectRef& o) { return o.id && B().HasRigidbody(o.id); }
        Vec3 GOVelocity(const ObjectRef& o) { return o.id ? B().GetVelocity(o.id) : kV3Zero; }
        void GOSetVelocity(const Vec3& v, const ObjectRef& o) { if (o.id) B().SetVelocity(o.id, v); }
        void GOAddVelocity(const Vec3& v, const ObjectRef& o) { if (o.id) B().SetVelocity(o.id, Vec3Add(B().GetVelocity(o.id), v)); }
        bool GOIsGrounded(const ObjectRef& o) { return o.id && B().IsGrounded(o.id); }
        bool GOIsVisible(const ObjectRef& o) { return o.id && B().IsVisible(o.id); }
        void GOSetColor(const Color& c, const ObjectRef& o) { if (o.id) B().SetModelColor(o.id, c); }
        std::string GOModel(const ObjectRef& o) { return o.id ? B().GetModelPath(o.id) : std::string(); }
        void GOSetModel(const std::string& path, const ObjectRef& o) { if (o.id) B().SetModelPath(o.id, path); }

        CScriptArray* MakeObjectArray(const std::vector<uint32_t>& ids) {
            asITypeInfo* type = g_engine->GetTypeInfoByDecl("array<GameObject>");
            CScriptArray* array = CScriptArray::Create(type, static_cast<asUINT>(ids.size()));
            for (asUINT i = 0; i < ids.size(); ++i) static_cast<ObjectRef*>(array->At(i))->id = ids[i];
            return array;
        }
        CScriptArray* GOChildren(const ObjectRef& o) { return MakeObjectArray(o.id ? B().GetChildren(o.id) : std::vector<uint32_t>{}); }
        ObjectRef FindByName(const std::string& name) { return ObjectRef{ name.empty() ? 0u : B().FindByName(name) }; }
        ObjectRef FindWithTag(const std::string& tag) { return ObjectRef{ tag.empty() ? 0u : B().FindWithTag(tag) }; }
        CScriptArray* FindAllWithTag(const std::string& tag) { return MakeObjectArray(tag.empty() ? std::vector<uint32_t>{} : B().FindAllWithTag(tag)); }

        CScriptArray* FindObjectsOfType(const std::string& typeName) {
            asITypeInfo* type = g_engine->GetTypeInfoByDecl("array<ref@>");
            const std::vector<void*> found = B().FindAllScriptObjects(typeName);
            CScriptArray* array = CScriptArray::Create(type, static_cast<asUINT>(found.size()));
            for (asUINT i = 0; i < found.size(); ++i) {
                asIScriptObject* obj = static_cast<asIScriptObject*>(found[i]);
                static_cast<CScriptHandle*>(array->At(i))->Set(obj, obj->GetObjectType());
            }
            return array;
        }

        ObjectRef Instantiate(ObjectRef original, const Vec3& position) {
            return ObjectRef{ original.id ? B().Instantiate(original.id, position) : 0u };
        }
        ObjectRef InstantiateHere(ObjectRef original) {
            return original.id ? Instantiate(original, B().GetWorldPosition(original.id)) : ObjectRef{ 0 };
        }
        void Destroy(ObjectRef target) { if (target.id) B().Destroy(target.id); }
        void SetActiveCamera(int index) { B().SetActiveCamera(index); }

        // ---- CameraRig (カメラのパターン・隠れたときの見せ方を、スクリプトから切り替える) ----
        CameraRigControl& Rig() { return CameraRigControl::Get(); }
        void RigSetPattern(const std::string& pattern) { Rig().pattern = pattern; ++Rig().version; }
        void RigClearPattern() { Rig().pattern.clear(); Rig().hasFixedPose = false; Rig().hasLookAtPosition = false; ++Rig().version; }
        void RigSetFixedPose(const Vec3& position, const Vec3& euler) {
            Rig().hasFixedPose = true;
            Rig().fixedPosition = Vector3{ position.x, position.y, position.z };
            Rig().fixedRotation = Vector3{ euler.x, euler.y, euler.z };
            Rig().pattern = "Fixed";
            ++Rig().version;
        }
        void RigSetLookAtPosition(const Vec3& position) {
            Rig().hasLookAtPosition = true;
            Rig().lookAtPosition = Vector3{ position.x, position.y, position.z };
            Rig().pattern = "LookAt";
            ++Rig().version;
        }
        void RigSetTarget(ObjectRef target) { Rig().target = target.id; }
        void RigSetFollowOffset(const Vec3& offset) { Rig().hasFollowOffset = true; Rig().followOffset = Vector3{ offset.x, offset.y, offset.z }; }
        void RigSetDistanceScale(float scale) { Rig().distanceScale = scale; }
        void RigSetFov(float degrees) { Rig().fov = degrees > 0.0f ? degrees : -1.0f; }
        void RigSetBlendTime(float seconds) { Rig().blendTime = seconds; }
        void RigSetAreasEnabled(bool enabled) { Rig().areasEnabled = enabled ? 1 : 0; ++Rig().version; }
        void RigSetSilhouette(bool on) { Rig().silhouette = on ? 1 : 0; }
        void RigSetSilhouetteColor(const Color& c) { Rig().hasSilhouetteColor = true; Rig().silhouetteColor = Vector4{ c.r, c.g, c.b, c.a }; }
        void RigSetCutout(bool on) { Rig().cutout = on ? 1 : 0; }
        void RigSetDissolve(bool on) { Rig().dissolve = on ? 1 : 0; }
        void RigSetPushIn(bool on) { Rig().pushIn = on ? 1 : 0; }
        void RigReset() { Rig().Reset(); }
        void RaiseEvent(const std::string& name, ObjectRef sender) { if (!name.empty()) B().RaiseEvent(name, sender.id); }

        TransformRef* TRFactory() { return new TransformRef(0); }
        void TRAddRef(TransformRef* t) { ++t->refCount; }
        void TRRelease(TransformRef* t) { if (--t->refCount == 0) delete t; }
        TransformRef& TRAssign(const TransformRef& other, TransformRef& self) { self.id = other.id; return self; }
        ObjectRef TRGameObject(const TransformRef& t) { return ObjectRef{ t.id }; }
        Vec3 TRPosition(const TransformRef& t) { return t.id ? B().GetWorldPosition(t.id) : kV3Zero; }
        void TRSetPosition(const Vec3& v, const TransformRef& t) { if (t.id) B().SetWorldPosition(t.id, v); }
        Vec3 TRLocalPosition(const TransformRef& t) { return t.id ? B().GetLocalPosition(t.id) : kV3Zero; }
        void TRSetLocalPosition(const Vec3& v, const TransformRef& t) { if (t.id) B().SetLocalPosition(t.id, v); }
        Vec3 TREuler(const TransformRef& t) { return t.id ? B().GetRotation(t.id) : kV3Zero; }
        void TRSetEuler(const Vec3& v, const TransformRef& t) { if (t.id) B().SetRotation(t.id, v); }
        Vec3 TRScale(const TransformRef& t) { return t.id ? B().GetScale(t.id) : kV3One; }
        void TRSetScale(const Vec3& v, const TransformRef& t) { if (t.id) B().SetScale(t.id, v); }
        Vec3 TRRight(const TransformRef& t) { return t.id ? B().GetAxis(t.id, 0) : kV3Right; }
        Vec3 TRUp(const TransformRef& t) { return t.id ? B().GetAxis(t.id, 1) : kV3Up; }
        Vec3 TRForward(const TransformRef& t) { return t.id ? B().GetAxis(t.id, 2) : kV3Forward; }
        void TRTranslate(const Vec3& d, const TransformRef& t) { if (t.id) B().SetLocalPosition(t.id, Vec3Add(B().GetLocalPosition(t.id), d)); }
        void TRTranslate3(float x, float y, float z, const TransformRef& t) { TRTranslate(V3(x, y, z), t); }
        // ---- 回転 (クォータニオン) ----
        //   ワールドの回転 = 親のワールドの回転 * ローカルの回転。ワールドの回転は、ワールドの軸 (GetAxis) から作る
        ::Quaternion WorldRotation(uint32_t id) {
            const Vec3 right = B().GetAxis(id, 0), up = B().GetAxis(id, 1), forward = B().GetAxis(id, 2);
            Matrix4x4 m = Matrix4x4::MakeIdentity();
            m.m[0][0] = right.x; m.m[0][1] = right.y; m.m[0][2] = right.z;
            m.m[1][0] = up.x; m.m[1][1] = up.y; m.m[1][2] = up.z;
            m.m[2][0] = forward.x; m.m[2][1] = forward.y; m.m[2][2] = forward.z;
            return ::Quaternion::MakeFromRotationMatrix(m);
        }
        Quat TRRotation(const TransformRef& t) { return t.id ? FromQ(WorldRotation(t.id)) : kQIdentity; }
        void TRSetRotation(const Quat& q, const TransformRef& t) {
            if (!t.id) return;
            const uint32_t parent = B().GetParent(t.id);
            ::Quaternion local = ToQ(q);
            if (parent) local = ::Quaternion::Multiply(::Quaternion::Inverse(WorldRotation(parent)), local);
            B().SetRotationQuat(t.id, FromQ(local));
        }
        Quat TRLocalRotation(const TransformRef& t) { return t.id ? B().GetRotationQuat(t.id) : kQIdentity; }
        void TRSetLocalRotation(const Quat& q, const TransformRef& t) { if (t.id) B().SetRotationQuat(t.id, q); }
        // 自分の軸 (ローカル) で回す (Unity の Rotate と同じ)。オイラー角を足すのと違い、どの向きでもジンバルロックしない
        void TRRotate(const Vec3& d, const TransformRef& t) {
            if (t.id) B().SetRotationQuat(t.id, QuatMul(B().GetRotationQuat(t.id), QEulerV(d)));
        }
        void TRRotate3(float x, float y, float z, const TransformRef& t) { TRRotate(V3(x, y, z), t); }
        void TRRotateAxis(const Vec3& axis, float angle, const TransformRef& t) {
            if (t.id) B().SetRotationQuat(t.id, QuatMul(B().GetRotationQuat(t.id), QAngleAxis(angle, axis)));
        }
        // target の方を向く (前 (+Z) を target へ、上はなるべくワールドの上 (+Y) へ)
        void TRLookAt(const Vec3& target, const TransformRef& t) {
            if (!t.id) return;
            const Vec3 d = Vec3Sub(target, B().GetWorldPosition(t.id));
            if (d.x * d.x + d.y * d.y + d.z * d.z < 1e-12f) return;
            TRSetRotation(QLookRotation(d), t);
        }

        void SoundDefault(SoundRef* self) { new (self) SoundRef{ 0 }; }
        bool SoundIsValid(const SoundRef& s) { return s.id != 0; }
        bool SoundIsPlaying(const SoundRef& s) { return s.id != 0 && B().AudioIsPlaying(s.id); }

        void HitDefault(RaycastHit* self) { new (self) RaycastHit{ kV3Zero, kV3Up, 0.0f }; }
        bool PhysicsRaycast(const Vec3& origin, const Vec3& direction, float maxDistance, RaycastHit& hit, ObjectRef ignore) {
            hit = RaycastHit{ kV3Zero, kV3Up, 0.0f };
            const Vec3 dir = Norm3(direction);
            if (Len3(dir) < 0.5f || maxDistance <= 0.0f) return false;
            return B().Raycast(origin, dir, maxDistance, ignore.id, hit);
        }

        // ============================================================
        // Input / Time / Debug / SceneManager / Audio / UI
        // ============================================================
        bool InGetKey(int k) { return B().GetKey(k, 0); }
        bool InGetKeyDown(int k) { return B().GetKey(k, 1); }
        bool InGetKeyUp(int k) { return B().GetKey(k, 2); }
        bool InMouse(int b) { return B().GetMouseButton(b, 0); }
        bool InMouseDown(int b) { return B().GetMouseButton(b, 1); }
        bool InMouseUp(int b) { return B().GetMouseButton(b, 2); }
        bool InPadConnected() { return B().IsGamePadConnected(); }
        bool InButton(int m) { return B().GetPadButton(m, 0); }
        bool InButtonDown(int m) { return B().GetPadButton(m, 1); }
        bool InButtonUp(int m) { return B().GetPadButton(m, 2); }
        // InputPattern (0 = Press 押している間 / 1 = Trigger 押した瞬間 / 2 = Release 離した瞬間) で 1 つにまとめた版
        int Pattern(int p) { return (p < 0 || p > 2) ? 0 : p; }
        bool InGetKeyP(int k, int p) { return B().GetKey(k, Pattern(p)); }
        bool InMouseP(int b, int p) { return B().GetMouseButton(b, Pattern(p)); }
        bool InButtonP(int m, int p) { return B().GetPadButton(m, Pattern(p)); }

        // ---- 演出 (Effects::) ----
        ObjectRef FxShowDamage(ObjectRef prefab, const Vec3& world, int damage, bool strong) {
            return ObjectRef{ prefab.id ? B().ShowDamagePopup(prefab.id, world, damage, strong) : 0u };
        }
        ObjectRef FxShowHit(ObjectRef prefab, const Vec3& world, float angle, bool strong) {
            return ObjectRef{ prefab.id ? B().ShowHitEffect(prefab.id, world, angle, strong) : 0u };
        }
        Vec2 InLeftStick() { return V2(B().GetPadAxis(0), B().GetPadAxis(1)); }
        Vec2 InRightStick() { return V2(B().GetPadAxis(2), B().GetPadAxis(3)); }
        float InLeftTrigger() { return B().GetPadAxis(4); }
        float InRightTrigger() { return B().GetPadAxis(5); }
        Vec2 InMousePosition() { return B().GetMousePosition(); }
        // "Horizontal" / "Vertical" : 矢印キー・WASD・左スティックをまとめた -1〜1
        // "Horizontal2" / "Vertical2" : IJKL・右スティック
        // アクション (Input Actions)。無い名前は false (Console に警告)
        bool InAction(const std::string& n) { return B().GetAction(n, 0); }
        bool InActionDown(const std::string& n) { return B().GetAction(n, 1); }
        bool InActionUp(const std::string& n) { return B().GetAction(n, 2); }
        bool InActionP(const std::string& n, int p) { return B().GetAction(n, Pattern(p)); }
        void InSetVibration(float l, float r) { B().SetVibration(l, r); }
        bool InGetVibrationEnabled() { return B().IsVibrationEnabled(); }
        void InSetVibrationEnabled(bool e) { B().SetVibrationEnabled(e); }

        float InAxis(const std::string& name) {
            // Input Actions に同じ名前の (Axis の) アクションがあれば、そちら
            bool found = false;
            const float action = B().GetActionAxis(name, found);
            if (found) return action;
            constexpr float kDeadZone = 0.2f;
            float value = 0.0f;
            auto key = [](int code) { return B().GetKey(code, 0); };
            auto stick = [&](int axis) {
                const float s = B().GetPadAxis(axis);
                if (std::fabs(s) > kDeadZone) value += s;
            };
            if (name == "Horizontal") {
                if (key(0xCB) || key(0x1E)) value -= 1.0f;
                if (key(0xCD) || key(0x20)) value += 1.0f;
                stick(0);
            } else if (name == "Vertical") {
                if (key(0xD0) || key(0x1F)) value -= 1.0f;
                if (key(0xC8) || key(0x11)) value += 1.0f;
                stick(1);
            } else if (name == "Horizontal2") {
                if (key(0x24)) value -= 1.0f;
                if (key(0x26)) value += 1.0f;
                stick(2);
            } else if (name == "Vertical2") {
                if (key(0x25)) value -= 1.0f;
                if (key(0x17)) value += 1.0f;
                stick(3);
            }
            return MClamp(value, -1.0f, 1.0f);
        }

        void DebugLog(const std::string& s) { B().Log(0, s); }
        void DebugLogWarning(const std::string& s) { B().Log(1, s); }
        void DebugLogError(const std::string& s) { B().Log(2, s); }

        void LoadScene(const std::string& name) { if (!name.empty()) B().LoadScene(name, std::string()); }
        void LoadSceneWith(const std::string& name, const std::string& transition) { if (!name.empty()) B().LoadScene(name, transition); }
        void ReloadScene() { B().ReloadScene(std::string()); }
        void ReloadSceneWith(const std::string& transition) { B().ReloadScene(transition); }

        SoundRef AudioPlay(const std::string& clip, const std::string& tag, bool loop, float volume, float pitch, float fadeIn,
            bool keep, bool ignorePause) {
            return SoundRef{ clip.empty() ? 0u : B().AudioPlay(clip, tag, loop, volume, pitch, fadeIn, keep, ignorePause) };
        }
        bool AudioPreload(const std::string& clip) { return !clip.empty() && B().AudioPreload(clip); }
        void AudioStop(SoundRef s, float fade) { if (s.id) B().AudioStop(s.id, fade); }
        void AudioStopTag(const std::string& tag, float fade) { B().AudioStopTag(tag, fade); }
        void AudioStopAll(float fade) { B().AudioStopTag(std::string(), fade); }
        void AudioSetVolume(SoundRef s, float v, float fade) { if (s.id) B().AudioSetVolume(s.id, v, fade); }
        void AudioSetTagVolume(const std::string& tag, float v, float fade) { B().AudioSetTagVolume(tag, v, fade); }
        float AudioGetTagVolume(const std::string& tag) { return B().AudioGetTagVolume(tag); }
        void AudioSetPitch(SoundRef s, float p) { if (s.id) B().AudioSetPitch(s.id, p); }
        void AudioSetTagPitch(const std::string& tag, float p) { B().AudioSetTagPitch(tag, p); }
        void AudioSetPaused(SoundRef s, bool paused) { if (s.id) B().AudioSetPaused(s.id, paused); }
        void AudioPause(const std::string& tag) { B().AudioSetTagPaused(tag, true); }
        void AudioResume(const std::string& tag) { B().AudioSetTagPaused(tag, false); }
        bool AudioIsPlaying(SoundRef s) { return s.id && B().AudioIsPlaying(s.id); }
        bool AudioIsTagPlaying(const std::string& tag) { return B().AudioIsTagPlaying(tag); }
        float AudioMaster() { return B().AudioGetVolume(0); }
        void AudioSetMaster(float v) { B().AudioSetVolumeOf(0, v); }
        float AudioBGM() { return B().AudioGetVolume(1); }
        void AudioSetBGM(float v) { B().AudioSetVolumeOf(1, v); }
        float AudioSE() { return B().AudioGetVolume(2); }
        void AudioSetSE(float v) { B().AudioSetVolumeOf(2, v); }
        bool AudioSave() { return B().AudioSaveVolumeSettings(); }

        // ---- C++ のコンポーネント (Native::) ----
        ScriptApi::NativeValue Access(const ObjectRef& o, const std::string& type, int index, const std::string& name, NativeValue::Kind kind,
            bool write, const NativeValue* input) {
            NativeValue value;
            if (input) value = *input;
            value.kind = kind;
            if (!o.id || !B().NativeProperty(o.id, type, index, name, write, value)) {
                if (!write) {
                    static std::set<std::string> warned;
                    const std::string key = type + "." + name;
                    if (warned.insert(key).second) B().Log(1, "[Script] " + GOName(o) + " に " + type + " (" + std::to_string(index) +
                        " 番目) の " + name + " が見つかりません");
                }
                NativeValue fallback;
                fallback.kind = kind;
                return fallback;
            }
            return value;
        }
        // ---- 画面 (Screen::) ----
        int ScrWidth() { return B().ScreenWidth(); }
        int ScrHeight() { return B().ScreenHeight(); }
        bool ScrFull() { return B().ScreenIsFullscreen(); }
        void ScrSetFull(bool on) { B().ScreenSetResolution(0, 0, on); }
        void ScrSetResolution(int w, int h, bool full) { B().ScreenSetResolution(w, h, full); }
        int ScrModeCount() { return B().ScreenModeCount(); }
        int ScrModeIndex() { return B().ScreenModeIndex(); }
        void ScrSetModeIndex(int i) { B().ScreenSetModeIndex(i); }
        std::string ScrModeName(int i) { return B().ScreenModeName(i); }

        // ---- シーンの描画の設定 (RenderSettings::) ----
        //   Play 中のシーンの環境・平行光源・ポストプロセス。項目名は ScriptEngine.cpp の SceneSetting の表
        NativeValue RSAccess(const std::string& name, NativeValue::Kind kind, bool write, const NativeValue* input) {
            NativeValue value;
            if (input) value = *input;
            value.kind = kind;
            if (!B().SceneSetting(name, write, value)) {
                static std::set<std::string> warned;
                if (warned.insert(name).second) B().Log(1, "[Script] RenderSettings の " + name + " は使えません (名前・型が違うか、Play 中ではない)");
                NativeValue fallback;
                fallback.kind = kind;
                return fallback;
            }
            return value;
        }
        float RSGetFloat(const std::string& n) { return RSAccess(n, NativeValue::Float, false, nullptr).f; }
        bool RSGetBool(const std::string& n) { return RSAccess(n, NativeValue::Bool, false, nullptr).b; }
        std::string RSGetString(const std::string& n) { return RSAccess(n, NativeValue::String, false, nullptr).s; }
        Vec3 RSGetVector3(const std::string& n) { return RSAccess(n, NativeValue::Vector3, false, nullptr).v; }
        Color RSGetColor(const std::string& n) { return RSAccess(n, NativeValue::Color, false, nullptr).c; }
        void RSSetFloat(const std::string& n, float v) { NativeValue x; x.f = v; RSAccess(n, NativeValue::Float, true, &x); }
        void RSSetBool(const std::string& n, bool v) { NativeValue x; x.b = v; RSAccess(n, NativeValue::Bool, true, &x); }
        void RSSetString(const std::string& n, const std::string& v) { NativeValue x; x.s = v; RSAccess(n, NativeValue::String, true, &x); }
        void RSSetVector3(const std::string& n, const Vec3& v) { NativeValue x; x.v = v; RSAccess(n, NativeValue::Vector3, true, &x); }
        void RSSetColor(const std::string& n, const Color& v) { NativeValue x; x.c = v; RSAccess(n, NativeValue::Color, true, &x); }

        bool NHas(ObjectRef o, const std::string& type, int index) { return o.id && index >= 0 && B().NativeCount(o.id, type) > index; }
        int NCount(ObjectRef o, const std::string& type) { return o.id ? B().NativeCount(o.id, type) : 0; }
        float NGetFloat(ObjectRef o, const std::string& t, int i, const std::string& n) { return Access(o, t, i, n, NativeValue::Float, false, nullptr).f; }
        int NGetInt(ObjectRef o, const std::string& t, int i, const std::string& n) { return Access(o, t, i, n, NativeValue::Int, false, nullptr).i; }
        bool NGetBool(ObjectRef o, const std::string& t, int i, const std::string& n) { return Access(o, t, i, n, NativeValue::Bool, false, nullptr).b; }
        std::string NGetString(ObjectRef o, const std::string& t, int i, const std::string& n) { return Access(o, t, i, n, NativeValue::String, false, nullptr).s; }
        Vec3 NGetVector3(ObjectRef o, const std::string& t, int i, const std::string& n) { return Access(o, t, i, n, NativeValue::Vector3, false, nullptr).v; }
        Color NGetColor(ObjectRef o, const std::string& t, int i, const std::string& n) { return Access(o, t, i, n, NativeValue::Color, false, nullptr).c; }
        ObjectRef NGetObject(ObjectRef o, const std::string& t, int i, const std::string& n) { return ObjectRef{ Access(o, t, i, n, NativeValue::Object, false, nullptr).object }; }
        void NSetFloat(ObjectRef o, const std::string& t, int i, const std::string& n, float v) { NativeValue x; x.f = v; Access(o, t, i, n, NativeValue::Float, true, &x); }
        void NSetInt(ObjectRef o, const std::string& t, int i, const std::string& n, int v) { NativeValue x; x.i = v; Access(o, t, i, n, NativeValue::Int, true, &x); }
        void NSetBool(ObjectRef o, const std::string& t, int i, const std::string& n, bool v) { NativeValue x; x.b = v; Access(o, t, i, n, NativeValue::Bool, true, &x); }
        void NSetString(ObjectRef o, const std::string& t, int i, const std::string& n, const std::string& v) { NativeValue x; x.s = v; Access(o, t, i, n, NativeValue::String, true, &x); }
        void NSetVector3(ObjectRef o, const std::string& t, int i, const std::string& n, const Vec3& v) { NativeValue x; x.v = v; Access(o, t, i, n, NativeValue::Vector3, true, &x); }
        void NSetColor(ObjectRef o, const std::string& t, int i, const std::string& n, const Color& v) { NativeValue x; x.c = v; Access(o, t, i, n, NativeValue::Color, true, &x); }
        void NSetObject(ObjectRef o, const std::string& t, int i, const std::string& n, ObjectRef v) { NativeValue x; x.object = v.id; Access(o, t, i, n, NativeValue::Object, true, &x); }

        std::string DiffGet() { return B().GetDifficulty(); }
        void DiffSet(const std::string& name) { B().SetDifficulty(name); }
        int DiffIndex() { return B().GetDifficultyIndex(); }
        CScriptArray* DiffNames() {
            const std::vector<std::string> names = B().GetDifficultyNames();
            CScriptArray* array = CScriptArray::Create(g_engine->GetTypeInfoByDecl("array<string>"), static_cast<asUINT>(names.size()));
            for (asUINT i = 0; i < names.size(); ++i) *static_cast<std::string*>(array->At(i)) = names[i];
            return array;
        }

        // ---- ビヘイビアツリー (AI::) ----
        std::string AIGetIntent(ObjectRef o) { return o.id ? B().AIGetIntent(o.id) : std::string(); }
        void AISetIntent(ObjectRef o, const std::string& intent) { if (o.id) B().AISetIntent(o.id, intent); }
        void AITick(ObjectRef o) { if (o.id) B().AITick(o.id); }
        void AISet(ObjectRef o, const std::string& key, NativeValue& v) { if (o.id && !key.empty()) B().AISetVariable(o.id, key, v); }
        void AISetFloat(ObjectRef o, const std::string& key, float value) { NativeValue v; v.kind = NativeValue::Float; v.f = value; AISet(o, key, v); }
        void AISetInt(ObjectRef o, const std::string& key, int value) { NativeValue v; v.kind = NativeValue::Int; v.i = value; AISet(o, key, v); }
        void AISetBool(ObjectRef o, const std::string& key, bool value) { NativeValue v; v.kind = NativeValue::Bool; v.b = value; AISet(o, key, v); }
        void AISetString(ObjectRef o, const std::string& key, const std::string& value) { NativeValue v; v.kind = NativeValue::String; v.s = value; AISet(o, key, v); }
        void AISetVector3(ObjectRef o, const std::string& key, const Vec3& value) { NativeValue v; v.kind = NativeValue::Vector3; v.v = value; AISet(o, key, v); }
        void AISetObject(ObjectRef o, const std::string& key, ObjectRef value) { NativeValue v; v.kind = NativeValue::Object; v.object = value.id; AISet(o, key, v); }
        NativeValue AIGet(ObjectRef o, const std::string& key, NativeValue::Kind kind) {
            NativeValue v;
            v.kind = kind;
            if (o.id && !key.empty()) B().AIGetVariable(o.id, key, v);
            return v;
        }
        float AIGetFloat(ObjectRef o, const std::string& key) { return AIGet(o, key, NativeValue::Float).f; }
        bool AIGetBool(ObjectRef o, const std::string& key) { return AIGet(o, key, NativeValue::Bool).b; }
        std::string AIGetString(ObjectRef o, const std::string& key) { return AIGet(o, key, NativeValue::String).s; }
        Vec3 AIGetVector3(ObjectRef o, const std::string& key) { return AIGet(o, key, NativeValue::Vector3).v; }
        ObjectRef AIGetObject(ObjectRef o, const std::string& key) { return ObjectRef{ AIGet(o, key, NativeValue::Object).object }; }

        // ---- アニメーター (Animator::) ----
        void AnimSet(ObjectRef o, const std::string& name, NativeValue& v, bool trigger) { if (o.id && !name.empty()) B().AnimSetParam(o.id, name, v, trigger); }
        void AnimSetTrigger(ObjectRef o, const std::string& name) { NativeValue v; v.kind = NativeValue::Bool; v.b = true; AnimSet(o, name, v, true); }
        void AnimResetTrigger(ObjectRef o, const std::string& name) { NativeValue v; v.kind = NativeValue::Bool; v.b = false; AnimSet(o, name, v, true); }
        void AnimSetBool(ObjectRef o, const std::string& name, bool value) { NativeValue v; v.kind = NativeValue::Bool; v.b = value; AnimSet(o, name, v, false); }
        void AnimSetFloat(ObjectRef o, const std::string& name, float value) { NativeValue v; v.kind = NativeValue::Float; v.f = value; AnimSet(o, name, v, false); }
        void AnimSetInt(ObjectRef o, const std::string& name, int value) { NativeValue v; v.kind = NativeValue::Int; v.i = value; AnimSet(o, name, v, false); }
        float AnimGetFloat(ObjectRef o, const std::string& name) { return o.id ? B().AnimGetParam(o.id, name) : 0.0f; }
        bool AnimGetBool(ObjectRef o, const std::string& name) { return AnimGetFloat(o, name) > 0.5f; }
        int AnimGetInt(ObjectRef o, const std::string& name) { return static_cast<int>(std::lround(AnimGetFloat(o, name))); }
        bool AnimPlay(ObjectRef o, const std::string& state, float fade) { return o.id ? B().AnimPlay(o.id, state, fade) : false; }
        std::string AnimGetState(ObjectRef o) { return o.id ? B().AnimGetState(o.id) : std::string(); }
        bool AnimIsInState(ObjectRef o, const std::string& state) { return o.id && B().AnimGetState(o.id) == state; }
        float AnimNormalizedTime(ObjectRef o) { return o.id ? B().AnimGetNormalizedTime(o.id) : 0.0f; }
        bool AnimInTransition(ObjectRef o) { return o.id ? B().AnimIsInTransition(o.id) : false; }
        void AnimSetSpeed(ObjectRef o, float speed) { if (o.id) B().AnimSetSpeed(o.id, speed); }
        float AnimGetSpeed(ObjectRef o) { return o.id ? B().AnimGetSpeed(o.id) : 1.0f; }

        void UISetGauge(const std::string& name, float value, float max) { if (!name.empty()) B().SetGauge(name, value, max); }
        void UISetValue(const std::string& name, float value) { if (!name.empty()) B().SetUIValue(name, value); }
        void UISetValueI(const std::string& name, int value) { if (!name.empty()) B().SetUIValue(name, static_cast<float>(value)); }
        void UISetText(const std::string& name, const std::string& text) { if (!name.empty()) B().SetUIText(name, text); }

        // ---- GameData (シーンをまたぐ。メモリだけ) / SaveData (ファイルに残す)。Which : 0 = GameData / 1 = SaveData ----
        template <int Which> KeyValueStore& Store() { return Which == 0 ? GameData() : SaveData(); }
        template <int Which> void KvSetFloat(const std::string& k, float v) { Store<Which>().SetFloat(k, v); }
        template <int Which> void KvSetInt(const std::string& k, int v) { Store<Which>().SetInt(k, v); }
        template <int Which> void KvSetBool(const std::string& k, bool v) { Store<Which>().SetBool(k, v); }
        template <int Which> void KvSetString(const std::string& k, const std::string& v) { Store<Which>().SetString(k, v); }
        template <int Which> float KvGetFloat(const std::string& k, float d) { return Store<Which>().GetFloat(k, d); }
        template <int Which> int KvGetInt(const std::string& k, int d) { return Store<Which>().GetInt(k, d); }
        template <int Which> bool KvGetBool(const std::string& k, bool d) { return Store<Which>().GetBool(k, d); }
        template <int Which> std::string KvGetString(const std::string& k, const std::string& d) { return Store<Which>().GetString(k, d); }
        template <int Which> bool KvHas(const std::string& k) { return Store<Which>().Has(k); }
        template <int Which> void KvDelete(const std::string& k) { Store<Which>().Delete(k); }
        template <int Which> void KvClear() { Store<Which>().Clear(); }

        // ============================================================
        // 登録の補助
        // ============================================================
        struct Registrar {
            asIScriptEngine* engine;
            std::string error;
            void Check(int r, const char* what) {
                if (r < 0 && error.empty()) error = std::string("AngelScript の登録に失敗 : ") + what + " (" + std::to_string(r) + ")";
            }
            void Namespace(const char* ns) { Check(engine->SetDefaultNamespace(ns), ns); }
            void Global(const char* decl, const asSFuncPtr& f) { Check(engine->RegisterGlobalFunction(decl, f, asCALL_CDECL), decl); }
            void Property(const char* decl, const void* p) { Check(engine->RegisterGlobalProperty(decl, const_cast<void*>(p)), decl); }
            void Method(const char* type, const char* decl, const asSFuncPtr& f, asECallConvTypes conv = asCALL_CDECL_OBJLAST) {
                Check(engine->RegisterObjectMethod(type, decl, f, conv), decl);
            }
            void Behaviour(const char* type, asEBehaviours beh, const char* decl, const asSFuncPtr& f) {
                Check(engine->RegisterObjectBehaviour(type, beh, decl, f, asCALL_CDECL_OBJLAST), decl);
            }
            void Field(const char* type, const char* decl, int offset) { Check(engine->RegisterObjectProperty(type, decl, offset), decl); }
            void Value(const char* type, int size, asQWORD flags) { Check(engine->RegisterObjectType(type, size, flags), type); }
            void Enum(const char* name) { Check(engine->RegisterEnum(name), name); }
            void EnumValue(const char* e, const char* name, int v) { Check(engine->RegisterEnumValue(e, name, v), name); }
        };

        void RegisterKeyCodes(Registrar& r) {
            r.Enum("KeyCode");
            static const std::pair<const char*, int> kKeys[] = {
                { "None", 0 }, { "Escape", 0x01 },
                { "Alpha1", 0x02 }, { "Alpha2", 0x03 }, { "Alpha3", 0x04 }, { "Alpha4", 0x05 }, { "Alpha5", 0x06 },
                { "Alpha6", 0x07 }, { "Alpha7", 0x08 }, { "Alpha8", 0x09 }, { "Alpha9", 0x0A }, { "Alpha0", 0x0B },
                { "Minus", 0x0C }, { "Equals", 0x0D }, { "Backspace", 0x0E }, { "Tab", 0x0F },
                { "Q", 0x10 }, { "W", 0x11 }, { "E", 0x12 }, { "R", 0x13 }, { "T", 0x14 }, { "Y", 0x15 }, { "U", 0x16 },
                { "I", 0x17 }, { "O", 0x18 }, { "P", 0x19 }, { "Return", 0x1C }, { "LeftControl", 0x1D },
                { "A", 0x1E }, { "S", 0x1F }, { "D", 0x20 }, { "F", 0x21 }, { "G", 0x22 }, { "H", 0x23 }, { "J", 0x24 },
                { "K", 0x25 }, { "L", 0x26 }, { "LeftShift", 0x2A },
                { "Z", 0x2C }, { "X", 0x2D }, { "C", 0x2E }, { "V", 0x2F }, { "B", 0x30 }, { "N", 0x31 }, { "M", 0x32 },
                { "RightShift", 0x36 }, { "LeftAlt", 0x38 }, { "Space", 0x39 },
                { "F1", 0x3B }, { "F2", 0x3C }, { "F3", 0x3D }, { "F4", 0x3E }, { "F5", 0x3F }, { "F6", 0x40 },
                { "F7", 0x41 }, { "F8", 0x42 }, { "F9", 0x43 }, { "F10", 0x44 }, { "F11", 0x57 }, { "F12", 0x58 },
                { "RightControl", 0x9D }, { "RightAlt", 0xB8 },
                { "UpArrow", 0xC8 }, { "LeftArrow", 0xCB }, { "RightArrow", 0xCD }, { "DownArrow", 0xD0 },
            };
            for (const auto& [name, value] : kKeys) r.EnumValue("KeyCode", name, value);

            r.Enum("GamePadButton");
            static const std::pair<const char*, int> kButtons[] = {
                { "None", 0 }, { "DPadUp", 0x0001 }, { "DPadDown", 0x0002 }, { "DPadLeft", 0x0004 }, { "DPadRight", 0x0008 },
                { "Start", 0x0010 }, { "Back", 0x0020 }, { "LeftThumb", 0x0040 }, { "RightThumb", 0x0080 },
                { "LeftShoulder", 0x0100 }, { "RightShoulder", 0x0200 },
                { "A", 0x1000 }, { "B", 0x2000 }, { "X", 0x4000 }, { "Y", 0x8000 },
            };
            for (const auto& [name, value] : kButtons) r.EnumValue("GamePadButton", name, value);

            // 入力の調べ方 : Input::GetKey(KeyCode::Space, InputPattern::Trigger) など
            r.Enum("InputPattern");
            r.EnumValue("InputPattern", "Press", 0);     // 押している間
            r.EnumValue("InputPattern", "Trigger", 1);   // 押した瞬間
            r.EnumValue("InputPattern", "Release", 2);   // 離した瞬間
        }

        constexpr asQWORD kVec3Flags = asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLFLOATS;
        constexpr asQWORD kVec2Flags = asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLFLOATS;
        constexpr asQWORD kIdFlags = asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS | asOBJ_APP_CLASS_ALLINTS;

        void RegisterMath(Registrar& r) {
            // ---- 型の宣言 (メソッドで互いを使うので、先に全部) ----
            r.Value("Vector3", sizeof(Vec3), kVec3Flags);
            r.Value("Vector2", sizeof(Vec2), kVec2Flags);
            r.Value("Quaternion", sizeof(Quat), kVec3Flags);
            r.Value("Color", sizeof(Color), kVec3Flags);

            // ---- Vector3 ----
            r.Behaviour("Vector3", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(Vec3Default));
            r.Behaviour("Vector3", asBEHAVE_CONSTRUCT, "void f(float x, float y, float z = 0.0f)", asFUNCTION(Vec3Init));
            r.Field("Vector3", "float x", asOFFSET(Vec3, x));
            r.Field("Vector3", "float y", asOFFSET(Vec3, y));
            r.Field("Vector3", "float z", asOFFSET(Vec3, z));
            r.Method("Vector3", "Vector3 opAdd(const Vector3 &in) const", asFUNCTION(Vec3Add), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 opSub(const Vector3 &in) const", asFUNCTION(Vec3Sub), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 opMul(float) const", asFUNCTION(Vec3Mul), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 opMul_r(float) const", asFUNCTION(Vec3Mul), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 opDiv(float) const", asFUNCTION(Vec3Div), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 opNeg() const", asFUNCTION(Vec3Neg), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 &opAddAssign(const Vector3 &in)", asFUNCTION(Vec3AddAssign));
            r.Method("Vector3", "Vector3 &opSubAssign(const Vector3 &in)", asFUNCTION(Vec3SubAssign));
            r.Method("Vector3", "Vector3 &opMulAssign(float)", asFUNCTION(Vec3MulAssign));
            r.Method("Vector3", "Vector3 &opDivAssign(float)", asFUNCTION(Vec3DivAssign));
            r.Method("Vector3", "bool opEquals(const Vector3 &in) const", asFUNCTION(Vec3Equals), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "float get_magnitude() const property", asFUNCTION(Vec3Magnitude), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "float get_sqrMagnitude() const property", asFUNCTION(Vec3SqrMagnitude), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "Vector3 get_normalized() const property", asFUNCTION(Vec3Normalized), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "void Normalize()", asFUNCTION(Vec3Normalize), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "string ToString() const", asFUNCTION(Vec3ToString), asCALL_CDECL_OBJFIRST);
            r.Method("Vector3", "string opAdd(const string &in) const", asFUNCTION(Vec3AddStr));
            r.Method("Vector3", "string opAdd_r(const string &in) const", asFUNCTION(Vec3AddStrR));
            r.Namespace("Vector3");
            r.Property("const Vector3 zero", &kV3Zero);
            r.Property("const Vector3 one", &kV3One);
            r.Property("const Vector3 up", &kV3Up);
            r.Property("const Vector3 down", &kV3Down);
            r.Property("const Vector3 left", &kV3Left);
            r.Property("const Vector3 right", &kV3Right);
            r.Property("const Vector3 forward", &kV3Forward);
            r.Property("const Vector3 back", &kV3Back);
            r.Global("float Dot(const Vector3 &in a, const Vector3 &in b)", asFUNCTION(Vec3Dot));
            r.Global("Vector3 Cross(const Vector3 &in a, const Vector3 &in b)", asFUNCTION(Vec3Cross));
            r.Global("float Distance(const Vector3 &in a, const Vector3 &in b)", asFUNCTION(Vec3Distance));
            r.Global("Vector3 Lerp(const Vector3 &in a, const Vector3 &in b, float t)", asFUNCTION(Vec3Lerp));
            r.Global("Vector3 MoveTowards(const Vector3 &in current, const Vector3 &in target, float maxDistanceDelta)", asFUNCTION(Vec3MoveTowards));
            r.Global("Vector3 Scale(const Vector3 &in a, const Vector3 &in b)", asFUNCTION(Vec3Scale));
            r.Global("float Angle(const Vector3 &in from, const Vector3 &in to)", asFUNCTION(Vec3Angle));
            r.Global("Vector3 ClampMagnitude(const Vector3 &in v, float maxLength)", asFUNCTION(Vec3ClampMagnitude));
            r.Namespace("");

            // ---- Quaternion (回転。角度はすべて度) ----
            r.Behaviour("Quaternion", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(QuatDefault));
            r.Behaviour("Quaternion", asBEHAVE_CONSTRUCT, "void f(float x, float y, float z, float w)", asFUNCTION(QuatInit));
            r.Field("Quaternion", "float x", asOFFSET(Quat, x));
            r.Field("Quaternion", "float y", asOFFSET(Quat, y));
            r.Field("Quaternion", "float z", asOFFSET(Quat, z));
            r.Field("Quaternion", "float w", asOFFSET(Quat, w));
            r.Method("Quaternion", "Quaternion opMul(const Quaternion &in) const", asFUNCTION(QuatMul), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "Vector3 opMul(const Vector3 &in) const", asFUNCTION(QuatMulVec), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "Quaternion &opMulAssign(const Quaternion &in)", asFUNCTION(QuatMulAssign));
            r.Method("Quaternion", "bool opEquals(const Quaternion &in) const", asFUNCTION(QuatEquals), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "Vector3 get_eulerAngles() const property", asFUNCTION(QuatEuler), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "Quaternion get_inverse() const property", asFUNCTION(QuatInverse), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "Quaternion get_normalized() const property", asFUNCTION(QuatNormalized), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "string ToString() const", asFUNCTION(QuatToString), asCALL_CDECL_OBJFIRST);
            r.Method("Quaternion", "string opAdd(const string &in) const", asFUNCTION(QuatAddStr));
            r.Method("Quaternion", "string opAdd_r(const string &in) const", asFUNCTION(QuatAddStrR));
            r.Namespace("Quaternion");
            r.Property("const Quaternion identity", &kQIdentity);
            r.Global("Quaternion Euler(float x, float y, float z)", asFUNCTION(QEuler));
            r.Global("Quaternion Euler(const Vector3 &in eulerAngles)", asFUNCTION(QEulerV));
            r.Global("Quaternion AngleAxis(float angle, const Vector3 &in axis)", asFUNCTION(QAngleAxis));
            r.Global("Quaternion LookRotation(const Vector3 &in forward)", asFUNCTION(QLookRotation));
            r.Global("Quaternion LookRotation(const Vector3 &in forward, const Vector3 &in up)", asFUNCTION(QLookRotationUp));
            r.Global("Quaternion FromToRotation(const Vector3 &in from, const Vector3 &in to)", asFUNCTION(QFromTo));
            r.Global("Quaternion Slerp(const Quaternion &in a, const Quaternion &in b, float t)", asFUNCTION(QSlerp));
            r.Global("Quaternion SlerpUnclamped(const Quaternion &in a, const Quaternion &in b, float t)", asFUNCTION(QSlerpUnclamped));
            r.Global("Quaternion RotateTowards(const Quaternion &in from, const Quaternion &in to, float maxDegreesDelta)", asFUNCTION(QRotateTowards));
            r.Global("Quaternion Inverse(const Quaternion &in q)", asFUNCTION(QuatInverse));
            r.Global("float Dot(const Quaternion &in a, const Quaternion &in b)", asFUNCTION(QDot));
            r.Global("float Angle(const Quaternion &in a, const Quaternion &in b)", asFUNCTION(QAngle));
            r.Namespace("");

            // ---- Vector2 ----
            r.Behaviour("Vector2", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(Vec2Default));
            r.Behaviour("Vector2", asBEHAVE_CONSTRUCT, "void f(float x, float y)", asFUNCTION(Vec2Init));
            r.Field("Vector2", "float x", asOFFSET(Vec2, x));
            r.Field("Vector2", "float y", asOFFSET(Vec2, y));
            r.Method("Vector2", "Vector2 opAdd(const Vector2 &in) const", asFUNCTION(Vec2Add), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 opSub(const Vector2 &in) const", asFUNCTION(Vec2Sub), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 opMul(float) const", asFUNCTION(Vec2Mul), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 opMul_r(float) const", asFUNCTION(Vec2Mul), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 opDiv(float) const", asFUNCTION(Vec2Div), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 opNeg() const", asFUNCTION(Vec2Neg), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 &opAddAssign(const Vector2 &in)", asFUNCTION(Vec2AddAssign));
            r.Method("Vector2", "Vector2 &opSubAssign(const Vector2 &in)", asFUNCTION(Vec2SubAssign));
            r.Method("Vector2", "Vector2 &opMulAssign(float)", asFUNCTION(Vec2MulAssign));
            r.Method("Vector2", "bool opEquals(const Vector2 &in) const", asFUNCTION(Vec2Equals), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "float get_magnitude() const property", asFUNCTION(Vec2Magnitude), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "float get_sqrMagnitude() const property", asFUNCTION(Vec2SqrMagnitude), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "Vector2 get_normalized() const property", asFUNCTION(Vec2Normalized), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "string ToString() const", asFUNCTION(Vec2ToString), asCALL_CDECL_OBJFIRST);
            r.Method("Vector2", "string opAdd(const string &in) const", asFUNCTION(Vec2AddStr));
            r.Method("Vector2", "string opAdd_r(const string &in) const", asFUNCTION(Vec2AddStrR));
            r.Namespace("Vector2");
            r.Property("const Vector2 zero", &kV2Zero);
            r.Property("const Vector2 one", &kV2One);
            r.Property("const Vector2 up", &kV2Up);
            r.Property("const Vector2 down", &kV2Down);
            r.Property("const Vector2 left", &kV2Left);
            r.Property("const Vector2 right", &kV2Right);
            r.Global("float Dot(const Vector2 &in a, const Vector2 &in b)", asFUNCTION(Vec2Dot));
            r.Global("float Distance(const Vector2 &in a, const Vector2 &in b)", asFUNCTION(Vec2Distance));
            r.Global("Vector2 Lerp(const Vector2 &in a, const Vector2 &in b, float t)", asFUNCTION(Vec2Lerp));
            r.Namespace("");

            // ---- Color ----
            r.Behaviour("Color", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(ColorDefault));
            r.Behaviour("Color", asBEHAVE_CONSTRUCT, "void f(float r, float g, float b, float a = 1.0f)", asFUNCTION(ColorInit));
            r.Field("Color", "float r", asOFFSET(Color, r));
            r.Field("Color", "float g", asOFFSET(Color, g));
            r.Field("Color", "float b", asOFFSET(Color, b));
            r.Field("Color", "float a", asOFFSET(Color, a));
            r.Method("Color", "bool opEquals(const Color &in) const", asFUNCTION(ColorEquals), asCALL_CDECL_OBJFIRST);
            r.Method("Color", "Color opMul(float) const", asFUNCTION(ColorMul), asCALL_CDECL_OBJFIRST);
            r.Namespace("Color");
            r.Property("const Color white", &kWhite);
            r.Property("const Color black", &kBlack);
            r.Property("const Color red", &kRed);
            r.Property("const Color green", &kGreen);
            r.Property("const Color blue", &kBlue);
            r.Property("const Color yellow", &kYellow);
            r.Property("const Color cyan", &kCyan);
            r.Property("const Color magenta", &kMagenta);
            r.Property("const Color gray", &kGray);
            r.Property("const Color clear", &kClear);
            r.Global("Color Lerp(const Color &in a, const Color &in b, float t)", asFUNCTION(ColorLerp));
            r.Namespace("");

            // ---- Mathf ----
            r.Namespace("Mathf");
            r.Property("const float PI", &kMathPi);
            r.Property("const float Deg2Rad", &kMathDeg2Rad);
            r.Property("const float Rad2Deg", &kMathRad2Deg);
            r.Property("const float Epsilon", &kMathEpsilon);
            r.Property("const float Infinity", &kMathInfinity);
            r.Global("float Sin(float radians)", asFUNCTION(MSin));
            r.Global("float Cos(float radians)", asFUNCTION(MCos));
            r.Global("float Tan(float radians)", asFUNCTION(MTan));
            r.Global("float Asin(float value)", asFUNCTION(MAsin));
            r.Global("float Acos(float value)", asFUNCTION(MAcos));
            r.Global("float Atan(float value)", asFUNCTION(MAtan));
            r.Global("float Atan2(float y, float x)", asFUNCTION(MAtan2));
            r.Global("float Sqrt(float value)", asFUNCTION(MSqrt));
            r.Global("float Pow(float value, float power)", asFUNCTION(MPow));
            r.Global("float Exp(float value)", asFUNCTION(MExp));
            r.Global("float Log(float value)", asFUNCTION(MLog));
            r.Global("float Abs(float value)", asFUNCTION(MAbsF));
            r.Global("int Abs(int value)", asFUNCTION(MAbsI));
            r.Global("float Min(float a, float b)", asFUNCTION(MMinF));
            r.Global("int Min(int a, int b)", asFUNCTION(MMinI));
            r.Global("float Max(float a, float b)", asFUNCTION(MMaxF));
            r.Global("int Max(int a, int b)", asFUNCTION(MMaxI));
            r.Global("float Clamp(float value, float min, float max)", asFUNCTION(MClamp));
            r.Global("int Clamp(int value, int min, int max)", asFUNCTION(MClampI));
            r.Global("float Clamp01(float value)", asFUNCTION(MClamp01));
            r.Global("float Lerp(float a, float b, float t)", asFUNCTION(MLerp));
            r.Global("float LerpUnclamped(float a, float b, float t)", asFUNCTION(MLerpUnclamped));
            r.Global("float InverseLerp(float a, float b, float value)", asFUNCTION(MInverseLerp));
            r.Global("float LerpAngle(float a, float b, float t)", asFUNCTION(MLerpAngle));
            r.Global("float MoveTowards(float current, float target, float maxDelta)", asFUNCTION(MMoveTowards));
            r.Global("float MoveTowardsAngle(float current, float target, float maxDelta)", asFUNCTION(MMoveTowardsAngle));
            r.Global("float DeltaAngle(float current, float target)", asFUNCTION(MDeltaAngle));
            r.Global("float SmoothStep(float from, float to, float t)", asFUNCTION(MSmoothStep));
            r.Global("float Sign(float value)", asFUNCTION(MSign));
            r.Global("float Floor(float value)", asFUNCTION(MFloor));
            r.Global("float Ceil(float value)", asFUNCTION(MCeil));
            r.Global("float Round(float value)", asFUNCTION(MRound));
            r.Global("int FloorToInt(float value)", asFUNCTION(MFloorToInt));
            r.Global("int CeilToInt(float value)", asFUNCTION(MCeilToInt));
            r.Global("int RoundToInt(float value)", asFUNCTION(MRoundToInt));
            r.Global("float Repeat(float t, float length)", asFUNCTION(MRepeat));
            r.Global("float PingPong(float t, float length)", asFUNCTION(MPingPong));
            r.Global("bool Approximately(float a, float b)", asFUNCTION(MApproximately));
            r.Namespace("");

            // ---- Random ----
            r.Namespace("Random");
            r.Global("float Range(float min, float max)", asFUNCTION(RandRange));
            r.Global("int Range(int min, int max)", asFUNCTION(RandRangeI));
            r.Global("float get_value() property", asFUNCTION(RandValue));
            r.Global("Vector3 get_insideUnitSphere() property", asFUNCTION(RandInsideSphere));
            r.Global("Vector2 get_insideUnitCircle() property", asFUNCTION(RandInsideCircle));
            r.Global("void InitState(int seed)", asFUNCTION(RandSeed));
            r.Namespace("");
        }

        int engine_RegisterRef(asIScriptEngine* engine, const char* name) { return engine->RegisterObjectType(name, 0, asOBJ_REF); }

        void RegisterObjects(Registrar& r) {
            r.Value("GameObject", sizeof(ObjectRef), kIdFlags);
            r.Check(engine_RegisterRef(r.engine, "Transform"), "Transform");
            r.Value("SoundHandle", sizeof(SoundRef), kIdFlags);
            r.Value("RaycastHit", sizeof(RaycastHit), kVec3Flags);

            // ---- GameObject ----
            const char* go = "GameObject";
            r.Behaviour(go, asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(GODefault));
            r.Method(go, "bool get_isValid() const property", asFUNCTION(GOIsValid), asCALL_CDECL_OBJFIRST);
            r.Method(go, "bool opImplConv() const", asFUNCTION(GOIsValid), asCALL_CDECL_OBJFIRST);
            r.Method(go, "bool opEquals(const GameObject &in) const", asFUNCTION(GOEquals), asCALL_CDECL_OBJFIRST);
            r.Method(go, "uint get_instanceId() const property", asFUNCTION(GOId), asCALL_CDECL_OBJFIRST);
            r.Method(go, "string get_name() const property", asFUNCTION(GOName), asCALL_CDECL_OBJFIRST);
            r.Method(go, "string get_tag() const property", asFUNCTION(GOTag), asCALL_CDECL_OBJFIRST);
            r.Method(go, "void set_tag(const string &in) const property", asFUNCTION(GOSetTag));
            r.Method(go, "bool CompareTag(const string &in tag) const", asFUNCTION(GOCompareTag));
            r.Method(go, "bool get_activeSelf() const property", asFUNCTION(GOActiveSelf), asCALL_CDECL_OBJFIRST);
            r.Method(go, "bool get_activeInHierarchy() const property", asFUNCTION(GOActiveInHierarchy), asCALL_CDECL_OBJFIRST);
            r.Method(go, "void SetActive(bool value) const", asFUNCTION(GOSetActive));
            r.Method(go, "Transform@ get_transform() const property", asFUNCTION(GOTransform), asCALL_CDECL_OBJFIRST);
            r.Method(go, "GameObject get_parent() const property", asFUNCTION(GOParent), asCALL_CDECL_OBJFIRST);
            r.Method(go, "GameObject FindChild(const string &in name) const", asFUNCTION(GOFindChild));
            r.Method(go, "array<GameObject>@ GetChildren() const", asFUNCTION(GOChildren), asCALL_CDECL_OBJFIRST);
            r.Method(go, "ref@ GetComponent(const string &in typeName) const", asFUNCTION(GOGetComponent));
            r.Method(go, "bool ExecuteAction(const string &in label, float value = 1.0f) const", asFUNCTION(GOExecuteAction));
            r.Method(go, "bool PlayAnimation(const string &in label = \"TransformAnimation\") const", asFUNCTION(GOPlayAnimation));
            r.Method(go, "bool StopAnimation(const string &in label = \"TransformAnimation\") const", asFUNCTION(GOStopAnimation));
            r.Method(go, "bool PlaySound(const string &in label = \"PlaySound\") const", asFUNCTION(GOTriggerSound));
            r.Method(go, "bool StopSound(const string &in label = \"StopSound\") const", asFUNCTION(GOTriggerSound));
            r.Method(go, "bool SetSoundVolume(const string &in label = \"SoundVolume\") const", asFUNCTION(GOTriggerSound));
            r.Method(go, "bool get_hasRigidbody() const property", asFUNCTION(GOHasRigidbody), asCALL_CDECL_OBJFIRST);
            r.Method(go, "Vector3 get_velocity() const property", asFUNCTION(GOVelocity), asCALL_CDECL_OBJFIRST);
            r.Method(go, "void set_velocity(const Vector3 &in) const property", asFUNCTION(GOSetVelocity));
            r.Method(go, "void AddVelocity(const Vector3 &in delta) const", asFUNCTION(GOAddVelocity));
            r.Method(go, "bool get_isGrounded() const property", asFUNCTION(GOIsGrounded), asCALL_CDECL_OBJFIRST);
            // 画面に映っているか (前のフレームの視錐台カリングの結果。子・孫のモデルが映っていても true)
            r.Method(go, "bool get_isVisible() const property", asFUNCTION(GOIsVisible), asCALL_CDECL_OBJFIRST);
            r.Method(go, "void SetColor(const Color &in color) const", asFUNCTION(GOSetColor));
            // モデル (パス)。プリミティブの設定 ("primitive:Ring?outerRadius=1&innerRadius=0.8" など) を変えると形が変わる
            //   同じ文字列のモデルは使い回す。毎フレーム違う数字にすると作った形が溜まっていくので、数字は刻んでそろえること
            r.Method(go, "string get_model() const property", asFUNCTION(GOModel), asCALL_CDECL_OBJFIRST);
            r.Method(go, "void set_model(const string &in) const property", asFUNCTION(GOSetModel));
            r.Method(go, "string ToString() const", asFUNCTION(GOToString), asCALL_CDECL_OBJFIRST);
            r.Method(go, "string opAdd(const string &in) const", asFUNCTION(GOAddStr));
            r.Method(go, "string opAdd_r(const string &in) const", asFUNCTION(GOAddStrR));
            r.Namespace("GameObject");
            r.Global("GameObject Find(const string &in name)", asFUNCTION(FindByName));
            r.Global("GameObject FindWithTag(const string &in tag)", asFUNCTION(FindWithTag));
            r.Global("array<GameObject>@ FindGameObjectsWithTag(const string &in tag)", asFUNCTION(FindAllWithTag));
            r.Namespace("");

            // ---- Transform ----
            const char* tr = "Transform";
            r.Check(r.engine->RegisterObjectBehaviour(tr, asBEHAVE_FACTORY, "Transform@ f()", asFUNCTION(TRFactory), asCALL_CDECL), "Transform factory");
            r.Check(r.engine->RegisterObjectBehaviour(tr, asBEHAVE_ADDREF, "void f()", asFUNCTION(TRAddRef), asCALL_CDECL_OBJLAST), "Transform addref");
            r.Check(r.engine->RegisterObjectBehaviour(tr, asBEHAVE_RELEASE, "void f()", asFUNCTION(TRRelease), asCALL_CDECL_OBJLAST), "Transform release");
            r.Method(tr, "Transform &opAssign(const Transform &in)", asFUNCTION(TRAssign));
            r.Method(tr, "GameObject get_gameObject() const property", asFUNCTION(TRGameObject), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "Vector3 get_position() const property", asFUNCTION(TRPosition), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_position(const Vector3 &in) const property", asFUNCTION(TRSetPosition));
            r.Method(tr, "Vector3 get_localPosition() const property", asFUNCTION(TRLocalPosition), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_localPosition(const Vector3 &in) const property", asFUNCTION(TRSetLocalPosition));
            r.Method(tr, "Vector3 get_eulerAngles() const property", asFUNCTION(TREuler), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_eulerAngles(const Vector3 &in) const property", asFUNCTION(TRSetEuler));
            r.Method(tr, "Vector3 get_localEulerAngles() const property", asFUNCTION(TREuler), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_localEulerAngles(const Vector3 &in) const property", asFUNCTION(TRSetEuler));
            r.Method(tr, "Vector3 get_localScale() const property", asFUNCTION(TRScale), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_localScale(const Vector3 &in) const property", asFUNCTION(TRSetScale));
            r.Method(tr, "Vector3 get_right() const property", asFUNCTION(TRRight), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "Vector3 get_up() const property", asFUNCTION(TRUp), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "Vector3 get_forward() const property", asFUNCTION(TRForward), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void Translate(const Vector3 &in delta) const", asFUNCTION(TRTranslate));
            r.Method(tr, "void Translate(float x, float y, float z) const", asFUNCTION(TRTranslate3));
            r.Method(tr, "void Rotate(const Vector3 &in eulerDelta) const", asFUNCTION(TRRotate));
            r.Method(tr, "void Rotate(float x, float y, float z) const", asFUNCTION(TRRotate3));
            r.Method(tr, "void Rotate(const Vector3 &in axis, float angle) const", asFUNCTION(TRRotateAxis));
            r.Method(tr, "Quaternion get_rotation() const property", asFUNCTION(TRRotation), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_rotation(const Quaternion &in) const property", asFUNCTION(TRSetRotation));
            r.Method(tr, "Quaternion get_localRotation() const property", asFUNCTION(TRLocalRotation), asCALL_CDECL_OBJFIRST);
            r.Method(tr, "void set_localRotation(const Quaternion &in) const property", asFUNCTION(TRSetLocalRotation));
            r.Method(tr, "void LookAt(const Vector3 &in target) const", asFUNCTION(TRLookAt));

            // ---- SoundHandle / RaycastHit ----
            r.Behaviour("SoundHandle", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(SoundDefault));
            r.Method("SoundHandle", "bool get_isValid() const property", asFUNCTION(SoundIsValid), asCALL_CDECL_OBJFIRST);
            r.Method("SoundHandle", "bool get_isPlaying() const property", asFUNCTION(SoundIsPlaying), asCALL_CDECL_OBJFIRST);
            r.Behaviour("RaycastHit", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(HitDefault));
            r.Field("RaycastHit", "Vector3 point", asOFFSET(RaycastHit, point));
            r.Field("RaycastHit", "Vector3 normal", asOFFSET(RaycastHit, normal));
            r.Field("RaycastHit", "float distance", asOFFSET(RaycastHit, distance));

            // ---- 生成・削除・イベント ----
            r.Global("GameObject Instantiate(GameObject original, const Vector3 &in position)", asFUNCTION(Instantiate));
            r.Global("GameObject Instantiate(GameObject original)", asFUNCTION(InstantiateHere));
            r.Global("void Destroy(GameObject target)", asFUNCTION(Destroy));
            r.Global("void SetActiveCamera(int cameraIndex)", asFUNCTION(SetActiveCamera));
            r.Global("array<ref@>@ FindObjectsOfType(const string &in typeName)", asFUNCTION(FindObjectsOfType));
            r.Namespace("Events");
            r.Global("void Raise(const string &in eventName, GameObject sender = GameObject())", asFUNCTION(RaiseEvent));
            r.Namespace("");

            // ---- CameraRig : カメラのパターン・隠れたときの見せ方 (CameraRig コンポーネントのカメラに効く) ----
            r.Namespace("CameraRig");
            r.Global("void SetPattern(const string &in pattern)", asFUNCTION(RigSetPattern));
            r.Global("void ClearPattern()", asFUNCTION(RigClearPattern));
            r.Global("void SetFixedPose(const Vector3 &in position, const Vector3 &in eulerAngles)", asFUNCTION(RigSetFixedPose));
            r.Global("void SetLookAtPosition(const Vector3 &in position)", asFUNCTION(RigSetLookAtPosition));
            r.Global("void SetTarget(GameObject target)", asFUNCTION(RigSetTarget));
            r.Global("void SetFollowOffset(const Vector3 &in offset)", asFUNCTION(RigSetFollowOffset));
            r.Global("void SetDistanceScale(float scale)", asFUNCTION(RigSetDistanceScale));
            r.Global("void SetFov(float degrees)", asFUNCTION(RigSetFov));
            r.Global("void SetBlendTime(float seconds)", asFUNCTION(RigSetBlendTime));
            r.Global("void SetAreasEnabled(bool enabled)", asFUNCTION(RigSetAreasEnabled));
            r.Global("void SetSilhouette(bool on)", asFUNCTION(RigSetSilhouette));
            r.Global("void SetSilhouetteColor(const Color &in color)", asFUNCTION(RigSetSilhouetteColor));
            r.Global("void SetCutout(bool on)", asFUNCTION(RigSetCutout));
            r.Global("void SetDissolve(bool on)", asFUNCTION(RigSetDissolve));
            r.Global("void SetPushIn(bool on)", asFUNCTION(RigSetPushIn));
            r.Global("void Reset()", asFUNCTION(RigReset));
            r.Namespace("");

            r.Namespace("Physics");
            r.Global("bool Raycast(const Vector3 &in origin, const Vector3 &in direction, float maxDistance, RaycastHit &out hit, GameObject ignore = GameObject())",
                asFUNCTION(PhysicsRaycast));
            r.Namespace("");
        }

        template <int Which>
        void RegisterKeyValue(Registrar& r, const char* ns) {
            r.Namespace(ns);
            r.Global("void SetFloat(const string &in key, float value)", asFUNCTION(KvSetFloat<Which>));
            r.Global("void SetInt(const string &in key, int value)", asFUNCTION(KvSetInt<Which>));
            r.Global("void SetBool(const string &in key, bool value)", asFUNCTION(KvSetBool<Which>));
            r.Global("void SetString(const string &in key, const string &in value)", asFUNCTION(KvSetString<Which>));
            r.Global("float GetFloat(const string &in key, float defaultValue = 0.0f)", asFUNCTION(KvGetFloat<Which>));
            r.Global("int GetInt(const string &in key, int defaultValue = 0)", asFUNCTION(KvGetInt<Which>));
            r.Global("bool GetBool(const string &in key, bool defaultValue = false)", asFUNCTION(KvGetBool<Which>));
            r.Global("string GetString(const string &in key, const string &in defaultValue = \"\")", asFUNCTION(KvGetString<Which>));
            r.Global("bool Has(const string &in key)", asFUNCTION(KvHas<Which>));
            r.Global("void Delete(const string &in key)", asFUNCTION(KvDelete<Which>));
            r.Global("void Clear()", asFUNCTION(KvClear<Which>));
            r.Namespace("");
        }

        void RegisterServices(Registrar& r) {
            RegisterKeyCodes(r);

            r.Namespace("Input");
            r.Global("bool GetKey(KeyCode key)", asFUNCTION(InGetKey));
            r.Global("bool GetKeyDown(KeyCode key)", asFUNCTION(InGetKeyDown));
            r.Global("bool GetKeyUp(KeyCode key)", asFUNCTION(InGetKeyUp));
            r.Global("bool GetKey(KeyCode key, InputPattern pattern)", asFUNCTION(InGetKeyP));
            r.Global("bool GetMouseButton(int button, InputPattern pattern)", asFUNCTION(InMouseP));
            r.Global("bool GetButton(GamePadButton button, InputPattern pattern)", asFUNCTION(InButtonP));
            r.Global("bool GetMouseButton(int button)", asFUNCTION(InMouse));
            r.Global("bool GetMouseButtonDown(int button)", asFUNCTION(InMouseDown));
            r.Global("bool GetMouseButtonUp(int button)", asFUNCTION(InMouseUp));
            r.Global("Vector2 get_mousePosition() property", asFUNCTION(InMousePosition));
            r.Global("bool get_gamePadConnected() property", asFUNCTION(InPadConnected));
            r.Global("bool GetButton(GamePadButton button)", asFUNCTION(InButton));
            r.Global("bool GetButtonDown(GamePadButton button)", asFUNCTION(InButtonDown));
            r.Global("bool GetButtonUp(GamePadButton button)", asFUNCTION(InButtonUp));
            r.Global("Vector2 get_leftStick() property", asFUNCTION(InLeftStick));
            r.Global("Vector2 get_rightStick() property", asFUNCTION(InRightStick));
            r.Global("float get_leftTrigger() property", asFUNCTION(InLeftTrigger));
            r.Global("float get_rightTrigger() property", asFUNCTION(InRightTrigger));
            r.Global("float GetAxisRaw(const string &in axisName)", asFUNCTION(InAxis));
            r.Global("float GetAxis(const string &in axisName)", asFUNCTION(InAxis));
            // アクション (Project → Input Actions で、キーボード・パッドの入力を名前に割り当てる)
            r.Global("bool GetAction(const string &in actionName)", asFUNCTION(InAction));
            r.Global("bool GetActionDown(const string &in actionName)", asFUNCTION(InActionDown));
            r.Global("bool GetActionUp(const string &in actionName)", asFUNCTION(InActionUp));
            r.Global("bool GetAction(const string &in actionName, InputPattern pattern)", asFUNCTION(InActionP));
            // パッドの振動 (0〜1。0, 0 で止める)。vibrationEnabled = オプションの振動のオン / オフ (オフなら震えない。変えると保存)
            r.Global("void SetVibration(float left, float right)", asFUNCTION(InSetVibration));
            r.Global("bool get_vibrationEnabled() property", asFUNCTION(InGetVibrationEnabled));
            r.Global("void set_vibrationEnabled(bool enabled) property", asFUNCTION(InSetVibrationEnabled));
            r.Namespace("");

            r.Namespace("Time");
            r.Property("const float deltaTime", &g_time.deltaTime);
            r.Property("const float time", &g_time.time);
            r.Property("const int frameCount", &g_time.frameCount);
            r.Namespace("");

            r.Namespace("Debug");
            r.Global("void Log(const string &in message)", asFUNCTION(DebugLog));
            r.Global("void LogWarning(const string &in message)", asFUNCTION(DebugLogWarning));
            r.Global("void LogError(const string &in message)", asFUNCTION(DebugLogError));
            r.Namespace("");

            r.Namespace("SceneManager");
            r.Global("void LoadScene(const string &in sceneName)", asFUNCTION(LoadScene));
            r.Global("void LoadScene(const string &in sceneName, const string &in transition)", asFUNCTION(LoadSceneWith));
            r.Global("void ReloadScene()", asFUNCTION(ReloadScene));
            r.Global("void ReloadScene(const string &in transition)", asFUNCTION(ReloadSceneWith));
            r.Namespace("");

            r.Namespace("Audio");
            r.Global("SoundHandle Play(const string &in clip, const string &in tag = \"\", bool loop = false, float volume = 1.0f, "
                "float pitch = 1.0f, float fadeIn = 0.0f, bool keepOnSceneChange = false, bool ignorePause = false)", asFUNCTION(AudioPlay));
            r.Global("bool Preload(const string &in clip)", asFUNCTION(AudioPreload));
            r.Global("void Stop(SoundHandle sound, float fadeOut = 0.0f)", asFUNCTION(AudioStop));
            r.Global("void Stop(const string &in tag, float fadeOut = 0.0f)", asFUNCTION(AudioStopTag));
            r.Global("void StopAll(float fadeOut = 0.0f)", asFUNCTION(AudioStopAll));
            r.Global("void SetVolume(SoundHandle sound, float volume, float fade = 0.0f)", asFUNCTION(AudioSetVolume));
            r.Global("void SetVolume(const string &in tag, float volume, float fade = 0.0f)", asFUNCTION(AudioSetTagVolume));
            r.Global("float GetVolume(const string &in tag)", asFUNCTION(AudioGetTagVolume));
            r.Global("void SetPitch(SoundHandle sound, float pitch)", asFUNCTION(AudioSetPitch));
            r.Global("void SetPitch(const string &in tag, float pitch)", asFUNCTION(AudioSetTagPitch));
            r.Global("void SetPaused(SoundHandle sound, bool paused)", asFUNCTION(AudioSetPaused));
            r.Global("void Pause(const string &in tag)", asFUNCTION(AudioPause));
            r.Global("void Resume(const string &in tag)", asFUNCTION(AudioResume));
            r.Global("bool IsPlaying(SoundHandle sound)", asFUNCTION(AudioIsPlaying));
            r.Global("bool IsPlaying(const string &in tag)", asFUNCTION(AudioIsTagPlaying));
            r.Global("float get_masterVolume() property", asFUNCTION(AudioMaster));
            r.Global("void set_masterVolume(float) property", asFUNCTION(AudioSetMaster));
            r.Global("float get_bgmVolume() property", asFUNCTION(AudioBGM));
            r.Global("void set_bgmVolume(float) property", asFUNCTION(AudioSetBGM));
            r.Global("float get_seVolume() property", asFUNCTION(AudioSE));
            r.Global("void set_seVolume(float) property", asFUNCTION(AudioSetSE));
            r.Global("bool SaveVolumeSettings()", asFUNCTION(AudioSave));
            r.Namespace("");

            // C++ のコンポーネントの値 (#include "EGGEngine/<型>.as" のクラスが使う。直接呼んでもよい)
            r.Namespace("Native");
            const char* oti = "GameObject owner, const string &in type, int index";
            auto decl = [&](const char* ret, const char* name, const char* extra) {
                return std::string(ret) + " " + name + "(" + oti + extra + ")";
            };
            r.Global(decl("bool", "Has", "").c_str(), asFUNCTION(NHas));
            r.Global("int Count(GameObject owner, const string &in type)", asFUNCTION(NCount));
            r.Global(decl("float", "GetFloat", ", const string &in name").c_str(), asFUNCTION(NGetFloat));
            r.Global(decl("int", "GetInt", ", const string &in name").c_str(), asFUNCTION(NGetInt));
            r.Global(decl("bool", "GetBool", ", const string &in name").c_str(), asFUNCTION(NGetBool));
            r.Global(decl("string", "GetString", ", const string &in name").c_str(), asFUNCTION(NGetString));
            r.Global(decl("Vector3", "GetVector3", ", const string &in name").c_str(), asFUNCTION(NGetVector3));
            r.Global(decl("Color", "GetColor", ", const string &in name").c_str(), asFUNCTION(NGetColor));
            r.Global(decl("GameObject", "GetObject", ", const string &in name").c_str(), asFUNCTION(NGetObject));
            r.Global(decl("void", "SetFloat", ", const string &in name, float value").c_str(), asFUNCTION(NSetFloat));
            r.Global(decl("void", "SetInt", ", const string &in name, int value").c_str(), asFUNCTION(NSetInt));
            r.Global(decl("void", "SetBool", ", const string &in name, bool value").c_str(), asFUNCTION(NSetBool));
            r.Global(decl("void", "SetString", ", const string &in name, const string &in value").c_str(), asFUNCTION(NSetString));
            r.Global(decl("void", "SetVector3", ", const string &in name, const Vector3 &in value").c_str(), asFUNCTION(NSetVector3));
            r.Global(decl("void", "SetColor", ", const string &in name, const Color &in value").c_str(), asFUNCTION(NSetColor));
            r.Global(decl("void", "SetObject", ", const string &in name, GameObject value").c_str(), asFUNCTION(NSetObject));
            r.Global("string GetDifficulty()", asFUNCTION(DiffGet));
            r.Global("void SetDifficulty(const string &in name)", asFUNCTION(DiffSet));
            r.Global("int GetDifficultyIndex()", asFUNCTION(DiffIndex));
            r.Global("array<string>@ GetDifficultyNames()", asFUNCTION(DiffNames));
            r.Namespace("");

            // シーンの描画の設定 (Unity の RenderSettings + 平行光源 + ポストプロセス)。Play 中だけ。書き換えは次のフレームから見た目に出る
            //   例) RenderSettings::lightDirection = Vector3(0.3f, -0.8f, 0.2f);  RenderSettings::skyZenith = Color(0.1f, 0.2f, 0.4f, 1.0f);
            //   source が Procedural のとき、空の色・光を変えると環境光・映り込みも作り直される (少し遅れて追いかける)
            // 画面 (Unity の Screen)。ウィンドウの大きさ・フルスクリーン。変えると SaveData/DisplaySettings.json に保存する
            //   modeIndex / modeCount / GetModeName : オプション画面で選ぶ一覧 (16:9 のウィンドウの大きさ … 最後がフルスクリーン)
            r.Namespace("Screen");
            r.Global("int get_width() property", asFUNCTION(ScrWidth));
            r.Global("int get_height() property", asFUNCTION(ScrHeight));
            r.Global("bool get_fullScreen() property", asFUNCTION(ScrFull));
            r.Global("void set_fullScreen(bool value) property", asFUNCTION(ScrSetFull));
            r.Global("void SetResolution(int width, int height, bool fullScreen)", asFUNCTION(ScrSetResolution));
            r.Global("int get_modeCount() property", asFUNCTION(ScrModeCount));
            r.Global("int get_modeIndex() property", asFUNCTION(ScrModeIndex));
            r.Global("void set_modeIndex(int value) property", asFUNCTION(ScrSetModeIndex));
            r.Global("string GetModeName(int index)", asFUNCTION(ScrModeName));
            r.Namespace("");

            r.Namespace("RenderSettings");
            r.Global("float GetFloat(const string &in name)", asFUNCTION(RSGetFloat));
            r.Global("bool GetBool(const string &in name)", asFUNCTION(RSGetBool));
            r.Global("string GetString(const string &in name)", asFUNCTION(RSGetString));
            r.Global("Vector3 GetVector3(const string &in name)", asFUNCTION(RSGetVector3));
            r.Global("Color GetColor(const string &in name)", asFUNCTION(RSGetColor));
            r.Global("void SetFloat(const string &in name, float value)", asFUNCTION(RSSetFloat));
            r.Global("void SetBool(const string &in name, bool value)", asFUNCTION(RSSetBool));
            r.Global("void SetString(const string &in name, const string &in value)", asFUNCTION(RSSetString));
            r.Global("void SetVector3(const string &in name, const Vector3 &in value)", asFUNCTION(RSSetVector3));
            r.Global("void SetColor(const string &in name, const Color &in value)", asFUNCTION(RSSetColor));
#define EGG_RS_PROP(TYPE, CTYPE, GETTER, SETTER, NAME) \
            r.Global(TYPE " get_" NAME "() property", asFUNCTION(static_cast<CTYPE(*)()>([]() { return GETTER(NAME); }))); \
            r.Global("void set_" NAME "(" TYPE " value) property", asFUNCTION(static_cast<void(*)(CTYPE)>([](CTYPE v) { SETTER(NAME, v); })));
#define EGG_RS_PROP_REF(TYPE, CTYPE, GETTER, SETTER, NAME) \
            r.Global(TYPE " get_" NAME "() property", asFUNCTION(static_cast<CTYPE(*)()>([]() { return GETTER(NAME); }))); \
            r.Global("void set_" NAME "(const " TYPE " &in value) property", asFUNCTION(static_cast<void(*)(const CTYPE&)>([](const CTYPE& v) { SETTER(NAME, v); })));
            // 環境
            EGG_RS_PROP_REF("string", std::string, RSGetString, RSSetString, "source")
            EGG_RS_PROP_REF("string", std::string, RSGetString, RSSetString, "hdri")
            EGG_RS_PROP_REF("Color", Color, RSGetColor, RSSetColor, "skyZenith")
            EGG_RS_PROP_REF("Color", Color, RSGetColor, RSSetColor, "skyHorizon")
            EGG_RS_PROP_REF("Color", Color, RSGetColor, RSSetColor, "ground")
            EGG_RS_PROP("bool", bool, RSGetBool, RSSetBool, "sunInSky")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "sunSize")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "sunIntensity")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "ambientIntensity")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "reflectionIntensity")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "rotation")
            EGG_RS_PROP_REF("string", std::string, RSGetString, RSSetString, "background")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "skyboxIntensity")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "exposure")
            // 平行光源
            EGG_RS_PROP("bool", bool, RSGetBool, RSSetBool, "lightEnabled")
            EGG_RS_PROP_REF("Vector3", Vec3, RSGetVector3, RSSetVector3, "lightDirection")
            EGG_RS_PROP_REF("Color", Color, RSGetColor, RSSetColor, "lightColor")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "lightIntensity")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "minBrightness")
            // ポストプロセス
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "bloomIntensity")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "temperature")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "saturation")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "contrast")
            EGG_RS_PROP_REF("Color", Color, RSGetColor, RSSetColor, "colorFilter")
            EGG_RS_PROP("float", float, RSGetFloat, RSSetFloat, "vignetteIntensity")
#undef EGG_RS_PROP
#undef EGG_RS_PROP_REF
            r.Namespace("");

            // 演出 : ひな形 (非表示の DamagePopup / HitEffect のオブジェクト) を複製して、world の位置に出す
            r.Namespace("Effects");
            r.Global("GameObject ShowDamage(GameObject prefab, const Vector3 &in world, int damage, bool strong = false)", asFUNCTION(FxShowDamage));
            r.Global("GameObject ShowHit(GameObject prefab, const Vector3 &in world, float angle = 0.0f, bool strong = false)", asFUNCTION(FxShowHit));
            r.Namespace("");

            // ビヘイビアツリー (agent = BehaviorTreeAgent が付いているオブジェクト。ふつうは gameObject)
            r.Namespace("AI");
            r.Global("string GetIntent(GameObject agent)", asFUNCTION(AIGetIntent));
            r.Global("void SetIntent(GameObject agent, const string &in intent)", asFUNCTION(AISetIntent));
            r.Global("void Tick(GameObject agent)", asFUNCTION(AITick));
            r.Global("void SetFloat(GameObject agent, const string &in key, float value)", asFUNCTION(AISetFloat));
            r.Global("void SetInt(GameObject agent, const string &in key, int value)", asFUNCTION(AISetInt));
            r.Global("void SetBool(GameObject agent, const string &in key, bool value)", asFUNCTION(AISetBool));
            r.Global("void SetString(GameObject agent, const string &in key, const string &in value)", asFUNCTION(AISetString));
            r.Global("void SetVector3(GameObject agent, const string &in key, const Vector3 &in value)", asFUNCTION(AISetVector3));
            r.Global("void SetObject(GameObject agent, const string &in key, GameObject value)", asFUNCTION(AISetObject));
            r.Global("float GetFloat(GameObject agent, const string &in key)", asFUNCTION(AIGetFloat));
            r.Global("bool GetBool(GameObject agent, const string &in key)", asFUNCTION(AIGetBool));
            r.Global("string GetString(GameObject agent, const string &in key)", asFUNCTION(AIGetString));
            r.Global("Vector3 GetVector3(GameObject agent, const string &in key)", asFUNCTION(AIGetVector3));
            r.Global("GameObject GetObject(GameObject agent, const string &in key)", asFUNCTION(AIGetObject));
            r.Namespace("");

            // アニメーター (animator = Animator が付いているオブジェクト。ふつうは gameObject)
            r.Namespace("Animator");
            r.Global("void SetTrigger(GameObject animator, const string &in name)", asFUNCTION(AnimSetTrigger));
            r.Global("void ResetTrigger(GameObject animator, const string &in name)", asFUNCTION(AnimResetTrigger));
            r.Global("void SetBool(GameObject animator, const string &in name, bool value)", asFUNCTION(AnimSetBool));
            r.Global("void SetFloat(GameObject animator, const string &in name, float value)", asFUNCTION(AnimSetFloat));
            r.Global("void SetInteger(GameObject animator, const string &in name, int value)", asFUNCTION(AnimSetInt));
            r.Global("bool GetBool(GameObject animator, const string &in name)", asFUNCTION(AnimGetBool));
            r.Global("float GetFloat(GameObject animator, const string &in name)", asFUNCTION(AnimGetFloat));
            r.Global("int GetInteger(GameObject animator, const string &in name)", asFUNCTION(AnimGetInt));
            r.Global("bool Play(GameObject animator, const string &in state, float fade = 0.0f)", asFUNCTION(AnimPlay));
            r.Global("bool CrossFade(GameObject animator, const string &in state, float duration = 0.15f)", asFUNCTION(AnimPlay));
            r.Global("string GetState(GameObject animator)", asFUNCTION(AnimGetState));
            r.Global("bool IsInState(GameObject animator, const string &in state)", asFUNCTION(AnimIsInState));
            r.Global("float GetNormalizedTime(GameObject animator)", asFUNCTION(AnimNormalizedTime));
            r.Global("bool IsInTransition(GameObject animator)", asFUNCTION(AnimInTransition));
            r.Global("void SetSpeed(GameObject animator, float speed)", asFUNCTION(AnimSetSpeed));
            r.Global("float GetSpeed(GameObject animator)", asFUNCTION(AnimGetSpeed));
            r.Namespace("");

            r.Namespace("UI");
            r.Global("void SetGauge(const string &in name, float value, float max)", asFUNCTION(UISetGauge));
            r.Global("void SetValue(const string &in name, float value)", asFUNCTION(UISetValue));
            r.Global("void SetValue(const string &in name, int value)", asFUNCTION(UISetValueI));
            r.Global("void SetText(const string &in name, const string &in text)", asFUNCTION(UISetText));
            r.Namespace("");

            // GameData : シーンをまたいで値を受け渡す (ゲームのシーンで入れて、リザルトのシーンで読む。終了すると消える)
            // SaveData : SaveData/GameSave.json に残す (ランキング・ハイスコアなど)
            RegisterKeyValue<0>(r, "GameData");
            RegisterKeyValue<1>(r, "SaveData");
        }

        // ============================================================
        // as.predefined
        // ============================================================
        std::string ParamList(asIScriptEngine* engine, asIScriptFunction* f) {
            std::string out;
            for (asUINT i = 0; i < f->GetParamCount(); ++i) {
                int typeId = 0;
                asDWORD flags = 0;
                const char* name = nullptr;
                const char* def = nullptr;
                f->GetParam(i, &typeId, &flags, &name, &def);
                if (i) out += ", ";
                if (flags & asTM_CONST) out += "const ";
                out += engine->GetTypeDeclaration(typeId, true);
                if (flags & asTM_INOUTREF) {
                    out += (flags & asTM_INOUTREF) == asTM_INREF ? " &in" : (flags & asTM_INOUTREF) == asTM_OUTREF ? " &out" : " &";
                }
                if (name && *name) out += std::string(" ") + name;
                if (def && *def) out += std::string(" = ") + def;
            }
            return out;
        }

    } // namespace

    TimeState& Time() { return g_time; }

    const char* const kCoreScriptName = "EngineCore.as";

    // スクリプトのコンポーネントの基底クラス。Start / Update などは書いた物だけが呼ばれる (ここには書かない)
    const char* const kCoreScript = R"AS(
// ============================================================
// Component : スクリプトで書くコンポーネントの基底クラス (Unity の MonoBehaviour と同じ)
//
//   class Player : Component {
//       float speed = 5.0f;              // 外から見える (private / protected でない) 変数は Inspector に出る
//       void Start() { }                 // Play 開始時に 1 回
//       void Update() { }                // 毎フレーム (経過秒は Time::deltaTime。Update(float dt) と書いてもよい)
//   }
//
//   書いておけば呼ばれるメソッド (要らない物は書かなくてよい) :
//     Start() / Update() / LateUpdate() / OnDestroy()
//     OnTriggerEnter(GameObject other) / OnTriggerExit(GameObject other)
//     OnCollisionEnter(GameObject other) / OnCollisionExit(GameObject other)
//     OnEvent(const string &in name, GameObject sender)
// ============================================================
abstract class Component {
    GameObject gameObject;                                  // このコンポーネントが付いているオブジェクト

    Transform@ transform { get const { return gameObject.transform; } }
    string name { get const { return gameObject.name; } }
    string tag { get const { return gameObject.tag; } }
    bool CompareTag(const string &in value) const { return gameObject.CompareTag(value); }

    // 名前つきのイベントを送る (全部のコンポーネントの OnEvent と、エンジンの TriggerEvent などに届く)
    void RaiseEvent(const string &in eventName) const { Events::Raise(eventName, gameObject); }

    // 同じオブジェクトのスクリプトのコンポーネント。cast<Health>(GetComponent("Health")) のように使う (無ければ null)
    ref@ GetComponent(const string &in typeName) const { return gameObject.GetComponent(typeName); }

    // 同じオブジェクトの C++ の動作コンポーネント (MoveAction / TransformAnimation / PlaySound など) を動かす
    bool ExecuteAction(const string &in label, float value = 1.0f) const { return gameObject.ExecuteAction(label, value); }
    bool PlayAnimation(const string &in label = "TransformAnimation") const { return gameObject.PlayAnimation(label); }
    bool StopAnimation(const string &in label = "TransformAnimation") const { return gameObject.StopAnimation(label); }
    bool PlaySound(const string &in label = "PlaySound") const { return gameObject.PlaySound(label); }
    bool StopSound(const string &in label = "StopSound") const { return gameObject.StopSound(label); }
    bool SetSoundVolume(const string &in label = "SoundVolume") const { return gameObject.SetSoundVolume(label); }
}
)AS";

    bool Register(asIScriptEngine* engine, Backend* backend, std::string& error) {
        g_backend = backend;
        g_engine = engine;
        RegisterStdString(engine);
        RegisterScriptArray(engine, true);
        RegisterStdStringUtils(engine);
        RegisterScriptHandle(engine);
        RegisterScriptDictionary(engine);

        Registrar r{ engine, std::string() };
        RegisterMath(r);
        RegisterObjects(r);
        RegisterServices(r);
        error = r.error;
        return error.empty();
    }

    bool IsReservedWord(const std::string& w) {
        static const std::set<std::string> kWords = {
            "and", "abstract", "auto", "bool", "break", "case", "cast", "catch", "class", "const", "continue", "default", "do",
            "double", "else", "enum", "explicit", "external", "false", "final", "float", "for", "from", "funcdef", "function",
            "get", "if", "import", "in", "inout", "int", "interface", "int8", "int16", "int32", "int64", "is", "mixin",
            "namespace", "not", "null", "or", "out", "override", "private", "property", "protected", "return", "set", "shared",
            "super", "switch", "this", "true", "try", "typedef", "uint", "uint8", "uint16", "uint32", "uint64", "void", "while", "xor",
            // インクルード用のクラス自身が使う名前
            "gameObject", "index", "exists", "Execute", "value",
        };
        return kWords.count(w) != 0;
    }

    std::string MakeComponentInclude(const std::string& type, bool isAction, const std::vector<NativeField>& fields) {
        std::ostringstream o;
        o << "// ============================================================\n";
        o << "// " << type << ".as : エンジン (C++) の " << type << " コンポーネントを、スクリプトから使うためのクラス\n";
        o << "//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)\n";
        o << "//\n";
        o << "//   #include \"EGGEngine/" << type << ".as\"\n";
        o << "//   " << type << " c(gameObject);          // このオブジェクトの " << type << " (同じ物が 2 つ以上なら " << type << " c(gameObject, 1); 0 から数える)\n";
        o << "//   if (c.exists) { ... }              // 付いているか\n";
        o << "//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)\n";
        o << "// ============================================================\n";
        o << "class " << type << " {\n";
        o << "    GameObject gameObject;\n";
        o << "    int index = 0;\n\n";
        o << "    " << type << "() {}\n";
        o << "    " << type << "(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }\n\n";
        o << "    // そのオブジェクトに付いているか\n";
        o << "    bool exists { get const { return Native::Has(gameObject, \"" << type << "\", index); } }\n";
        if (isAction) {
            o << "\n    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)\n";
            o << "    bool Execute(float value = 1.0f) const {\n";
            o << "        return gameObject.ExecuteAction(index == 0 ? \"" << type << "\" : \"" << type << "#\" + (index + 1), value);\n";
            o << "    }\n";
        }
        std::set<std::string> used;
        bool first = true;
        for (const NativeField& f : fields) {
            bool valid = !f.name.empty() && (std::isalpha(static_cast<unsigned char>(f.name[0])) || f.name[0] == '_');
            for (unsigned char ch : f.name) if (!(std::isalnum(ch) || ch == '_')) valid = false;
            if (!valid) continue;
            std::string member = f.name;
            if (IsReservedWord(member)) member += "_";
            if (!used.insert(member).second) continue;
            if (first) { o << "\n    // ---- 値 ----\n"; first = false; }
            const std::string args = "gameObject, \"" + type + "\", index, \"" + f.name + "\"";
            std::string scriptType, getter, setter;
            switch (f.kind) {
            case NativeValue::Float: scriptType = "float"; getter = "Native::GetFloat(" + args + ")"; setter = "Native::SetFloat(" + args + ", value)"; break;
            case NativeValue::Int:
                if (f.isKey) { scriptType = "KeyCode"; getter = "KeyCode(Native::GetInt(" + args + "))"; setter = "Native::SetInt(" + args + ", int(value))"; }
                else { scriptType = "int"; getter = "Native::GetInt(" + args + ")"; setter = "Native::SetInt(" + args + ", value)"; }
                break;
            case NativeValue::Bool: scriptType = "bool"; getter = "Native::GetBool(" + args + ")"; setter = "Native::SetBool(" + args + ", value)"; break;
            case NativeValue::String: scriptType = "string"; getter = "Native::GetString(" + args + ")"; setter = "Native::SetString(" + args + ", value)"; break;
            case NativeValue::Vector3: scriptType = "Vector3"; getter = "Native::GetVector3(" + args + ")"; setter = "Native::SetVector3(" + args + ", value)"; break;
            case NativeValue::Color: scriptType = "Color"; getter = "Native::GetColor(" + args + ")"; setter = "Native::SetColor(" + args + ", value)"; break;
            case NativeValue::Object: scriptType = "GameObject"; getter = "Native::GetObject(" + args + ")"; setter = "Native::SetObject(" + args + ", value)"; break;
            }
            o << "    " << scriptType << " " << member << " { get const { return " << getter << "; } set { " << setter << "; } }\n";
        }
        o << "}\n";
        return o.str();
    }

    const char* const kDifficultyInclude = R"AS(// ============================================================
// Difficulty.as : 難易度 (エンジンの DifficultyManager)
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Difficulty.as"
//   if (Difficulty::Is("Hard")) speed *= 1.5f;
//   Difficulty::Set("Easy");
//   難易度の一覧は Behavior Tree ウィンドウの「Difficulties」で足す (簡単な順)
// ============================================================
namespace Difficulty {
    // 今の難易度の名前 (まだ決めていなければ一覧の一番上)
    string Current() { return Native::GetDifficulty(); }
    // 変える (ビヘイビアツリーの IfDifficulty もこれで分かれる)
    void Set(const string &in name) { Native::SetDifficulty(name); }
    bool Is(const string &in name) { return Native::GetDifficulty() == name; }
    // 一覧の中での番号 (簡単な順に並べておけば、数で比べられる)。一覧に無ければ -1
    int Index() { return Native::GetDifficultyIndex(); }
    array<string>@ Names() { return Native::GetDifficultyNames(); }
}
)AS";

    void WritePredefined(asIScriptEngine* engine, std::ostream& out) {
        out << "// このファイルはエンジンが自動で作ります (VSCode の AngelScript 拡張が補完に使う)。書き換えても上書きされます\n\n";

        // 名前空間ごとに並べる
        std::map<std::string, std::vector<std::string>> blocks;

        for (asUINT i = 0; i < engine->GetEnumCount(); ++i) {
            asITypeInfo* e = engine->GetEnumByIndex(i);
            std::string text = std::string("enum ") + e->GetName() + " {\n";
            for (asUINT v = 0; v < e->GetEnumValueCount(); ++v) {
                int value = 0;
                const char* name = e->GetEnumValueByIndex(v, &value);
                text += std::string("    ") + name + " = " + std::to_string(value) + ",\n";
            }
            text += "}\n";
            blocks[e->GetNamespace()].push_back(text);
        }

        for (asUINT i = 0; i < engine->GetObjectTypeCount(); ++i) {
            asITypeInfo* t = engine->GetObjectTypeByIndex(i);
            std::string name = t->GetName();
            if (t->GetSubTypeCount() > 0) {
                name += "<";
                for (asUINT s = 0; s < t->GetSubTypeCount(); ++s) name += (s ? ", " : "") + std::string(t->GetSubType(s)->GetName());
                name += ">";
            }
            std::string text = "class " + name + " {\n";
            for (asUINT b = 0; b < t->GetBehaviourCount(); ++b) {
                asEBehaviours beh;
                asIScriptFunction* f = t->GetBehaviourByIndex(b, &beh);
                if (beh == asBEHAVE_CONSTRUCT) text += "    " + std::string(t->GetName()) + "(" + ParamList(engine, f) + ");\n";
            }
            for (asUINT b = 0; b < t->GetFactoryCount(); ++b) {
                text += "    " + std::string(t->GetName()) + "(" + ParamList(engine, t->GetFactoryByIndex(b)) + ");\n";
            }
            for (asUINT p = 0; p < t->GetPropertyCount(); ++p) text += std::string("    ") + t->GetPropertyDeclaration(p, true) + ";\n";
            for (asUINT m = 0; m < t->GetMethodCount(); ++m) {
                text += std::string("    ") + t->GetMethodByIndex(m)->GetDeclaration(false, false, true) + ";\n";
            }
            text += "}\n";
            blocks[t->GetNamespace()].push_back(text);
        }

        for (asUINT i = 0; i < engine->GetGlobalFunctionCount(); ++i) {
            asIScriptFunction* f = engine->GetGlobalFunctionByIndex(i);
            blocks[f->GetNamespace()].push_back(std::string(f->GetDeclaration(true, false, true)) + ";\n");
        }

        for (asUINT i = 0; i < engine->GetGlobalPropertyCount(); ++i) {
            const char* name = nullptr;
            const char* ns = nullptr;
            int typeId = 0;
            bool isConst = false;
            engine->GetGlobalPropertyByIndex(i, &name, &ns, &typeId, &isConst);
            blocks[ns ? ns : ""].push_back(std::string(isConst ? "const " : "") + engine->GetTypeDeclaration(typeId, true) + " " + name + ";\n");
        }

        for (const auto& [ns, items] : blocks) {
            const bool hasNs = !ns.empty();
            if (hasNs) out << "namespace " << ns << " {\n";
            for (const auto& item : items) {
                if (!hasNs) { out << item; continue; }
                std::istringstream lines(item);
                std::string line;
                while (std::getline(lines, line)) out << "    " << line << "\n";
            }
            if (hasNs) out << "}\n";
            out << "\n";
        }

        out << kCoreScript;
    }

} // namespace EGGEngine::ScriptApi
