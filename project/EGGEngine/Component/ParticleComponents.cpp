#include "EGGEngine/Component/ParticleComponents.h"

namespace EGGEngine {

    const std::vector<std::string>& ParticleEmitterShapes() {
        static const std::vector<std::string> s = { "Point", "Box", "Sphere", "Circle", "Mesh" };
        return s;
    }

    const std::vector<std::string>& ParticleBlendModes() {
        static const std::vector<std::string> b = { "Additive", "Alpha" };
        return b;
    }

    const std::vector<std::string>& ParticleFieldTypes() {
        static const std::vector<std::string> t = { "Acceleration", "Attract", "Repel", "Vortex", "Drag", "Turbulence" };
        return t;
    }

    void ReflectEmitterSettings(PropertyVisitor& v, ParticleEmitterSettings& s) {
        v.Asset("texture", s.texture, ".png;.jpg;.jpeg;.bmp;.dds");
        v.Int("maxParticles", s.maxParticles);
        v.Bool("playOnStart", s.playOnStart);
        v.Bool("loop", s.loop);
        v.Float("duration", s.duration, 0.05f);
        v.Float("rate", s.rate, 0.5f);
        v.Int("burst", s.burst);
        v.Choice("shape", s.shape, ParticleEmitterShapes());
        v.Vec3("shapeSize", s.shapeSize, 0.02f);
        v.Float("radiusThickness", s.radiusThickness, 0.01f);
        v.Asset("meshModel", s.meshModel, ".obj;.gltf;.glb;.fbx");
        v.Float("normalDirection", s.normalDirection, 0.01f);
        v.Vec3("direction", s.direction, 0.02f);
        v.Float("spread", s.spread, 0.5f);
        v.Float("speedMin", s.speedMin, 0.05f);
        v.Float("speedMax", s.speedMax, 0.05f);
        v.Float("lifeMin", s.lifeMin, 0.05f);
        v.Float("lifeMax", s.lifeMax, 0.05f);
        v.Float("sizeStart", s.sizeStart, 0.01f);
        v.Float("sizeEnd", s.sizeEnd, 0.01f);
        v.Float("sizeRandom", s.sizeRandom, 0.01f);
        v.Color("colorStart", s.colorStart);
        v.Color("colorEnd", s.colorEnd);
        v.Float("intensity", s.intensity, 0.02f);
        v.Float("twinkle", s.twinkle, 0.01f);
        v.Float("twinkleSpeed", s.twinkleSpeed, 0.05f);
        v.Choice("blend", s.blend, ParticleBlendModes());
        v.Bool("alphaFromBrightness", s.alphaFromBrightness);
        v.Vec3("gravity", s.gravity, 0.05f);
        v.Float("drag", s.drag, 0.02f);
        v.Float("spinMin", s.spinMin, 1.0f);
        v.Float("spinMax", s.spinMax, 1.0f);
        v.Bool("worldSpace", s.worldSpace);
        v.Bool("useFields", s.useFields);
        v.String("fieldGroup", s.fieldGroup);
    }

    void ReflectFieldSettings(PropertyVisitor& v, ParticleFieldSettings& s) {
        v.Choice("fieldType", s.type, ParticleFieldTypes());   // "type" はコンポーネントの種類の名前と重なるので使わない
        v.Vec3("size", s.size, 0.05f);
        v.Vec3("direction", s.direction, 0.02f);
        v.Float("strength", s.strength, 0.05f);
        v.Bool("localSpace", s.localSpace);
        v.Float("vortexPull", s.vortexPull, 0.05f);
        v.Float("frequency", s.frequency, 0.02f);
        v.Float("falloff", s.falloff, 0.01f);
        v.String("group", s.group);
        v.Bool("showEffect", s.showEffect);
    }

} // namespace EGGEngine
