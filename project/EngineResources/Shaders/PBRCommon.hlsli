// ============================================================
// PBR 共通 : 環境 (IBL) の設定と、画作り (露出・トーンマップ)
//   PBR.PS.hlsl と Skybox.PS.hlsl で使う。C++ の PBR::EnvironmentConstants と 1:1
// ============================================================

struct EnvironmentConstants
{
    float32_t4 sh[9];               // 拡散光 (放射照度 / π) の球面調和関数の係数 (rgb。w は未使用)
    float32_t diffuseIntensity;     // 環境の拡散光 (環境光) の強さ
    float32_t specularIntensity;    // 環境の映り込みの強さ
    float32_t prefilterMipCount;    // 映り込みキューブマップのミップの数 (粗さ 1 = 最後のミップ)
    float32_t exposure;             // 露出 (明るさの倍率 = 2^EV)
    int32_t tonemap;                // 0 : なし, 1 : ACES, 2 : Khronos PBR Neutral, 3 : Reinhard
    float32_t rotationSin;          // 環境の Y 軸まわりの回転
    float32_t rotationCos;
    float32_t skyboxIntensity;      // 背景 (スカイボックス) の明るさ
};

// 環境の回転 (Y 軸まわり)。環境マップを読む前の向きに掛ける
float32_t3 RotateEnvironment(float32_t3 d, EnvironmentConstants e)
{
    return float32_t3(d.x * e.rotationCos - d.z * e.rotationSin, d.y, d.x * e.rotationSin + d.z * e.rotationCos);
}

// 拡散光 (放射照度 / π)。C++ の EnvironmentBaker の SHBasis と同じ並び
float32_t3 EvaluateSH(float32_t3 n, EnvironmentConstants e)
{
    float32_t3 result = e.sh[0].rgb * 0.282095f;
    result += e.sh[1].rgb * (0.488603f * n.y);
    result += e.sh[2].rgb * (0.488603f * n.z);
    result += e.sh[3].rgb * (0.488603f * n.x);
    result += e.sh[4].rgb * (1.092548f * n.x * n.y);
    result += e.sh[5].rgb * (1.092548f * n.y * n.z);
    result += e.sh[6].rgb * (0.315392f * (3.0f * n.z * n.z - 1.0f));
    result += e.sh[7].rgb * (1.092548f * n.x * n.z);
    result += e.sh[8].rgb * (0.546274f * (n.x * n.x - n.y * n.y));
    return max(result, 0.0f);
}

// ACES (Narkowicz の近似)。映画のようなコントラストと、明るい所のなめらかな飽和
float32_t3 TonemapACES(float32_t3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// Khronos PBR Neutral。色味をほとんど変えずに、明るすぎる所だけを抑える (製品・素材の見た目向け)
float32_t3 TonemapNeutral(float32_t3 color)
{
    const float startCompression = 0.8f - 0.04f;
    const float desaturation = 0.15f;
    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
    color -= offset;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression)
    {
        return color;
    }
    const float d = 1.0f - startCompression;
    float newPeak = 1.0f - d * d / (peak + d - startCompression);
    color *= newPeak / peak;
    float g = 1.0f - 1.0f / (desaturation * (peak - newPeak) + 1.0f);
    return lerp(color, newPeak.xxx, g);
}

// 露出を掛けて、トーンマップする (出力はリニア。sRGB への変換は描画先が行う)
float32_t3 ApplyExposureTonemap(float32_t3 color, EnvironmentConstants e)
{
    color = max(color, 0.0f) * e.exposure;
    if (e.tonemap == 1)
    {
        return TonemapACES(color);
    }
    if (e.tonemap == 2)
    {
        return TonemapNeutral(color);
    }
    if (e.tonemap == 3)
    {
        return color / (1.0f + color);
    }
    return color;
}
