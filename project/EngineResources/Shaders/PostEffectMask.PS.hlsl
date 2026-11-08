#include "Object3d.hlsli"

// Object の PostEffect のマスク : 付けたオブジェクトが映っている所に 1 を書く (ScreenEffects)
float32_t main(VertexShaderOutput input) : SV_TARGET
{
    return 1.0f;
}
