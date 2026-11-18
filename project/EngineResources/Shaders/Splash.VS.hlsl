#include "Splash.hlsli"

SplashVertexOutput main(uint32_t vertexId : SV_VertexID, uint32_t instanceId : SV_InstanceID)
{
    SplashVertexOutput output;
    SplashDroplet droplet = gDroplets[instanceId];
    float32_t3 center = droplet.positionSize.xyz;
    float size = droplet.positionSize.w;
    float32_t3 velocity = droplet.velocityAlpha.xyz;

    // 6 頂点 : (横, 縦)
    const float32_t2 kCorners[6] = {
        float32_t2(-1.0f, -1.0f), float32_t2(1.0f, -1.0f), float32_t2(-1.0f, 1.0f),
        float32_t2(-1.0f, 1.0f), float32_t2(1.0f, -1.0f), float32_t2(1.0f, 1.0f)
    };
    float32_t2 corner = kCorners[vertexId % 6u];

    // カメラの方を向いた四角形。縦は飛ぶ向き (画面に映った向き) に合わせて、速いほど少し伸ばす
    float32_t3 toCamera = normalize(gCamera.worldPosition - center);
    float speed = length(velocity);
    float32_t3 along = speed > 1e-3f ? velocity / speed : float32_t3(0.0f, 1.0f, 0.0f);
    along = along - toCamera * dot(along, toCamera);        // 画面の面の上の向きにする
    along = dot(along, along) > 1e-6f ? normalize(along) : float32_t3(0.0f, 1.0f, 0.0f);
    float32_t3 side = normalize(cross(along, toCamera));
    float stretch = 1.0f + min(speed * 0.08f, 1.5f);
    float32_t3 position = center + side * (corner.x * size * 0.5f) + along * (corner.y * size * 0.5f * stretch);

    output.position = mul(float32_t4(position, 1.0f), gCamera.viewProjection);
    output.local = corner;
    output.alpha = droplet.velocityAlpha.w;
    return output;
}
