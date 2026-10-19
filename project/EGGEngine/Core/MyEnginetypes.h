#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include"EGGEngine/Collision/Collision.h"

/// ===================================================
/// エンジン共通の構造体・定数定義
/// ===================================================

// ウィンドウサイズ定数
inline constexpr int32_t kClientWidth = 1280;
inline constexpr int32_t kClientHeight = 720;

/// <summary>頂点データ (位置・UV・法線)</summary>
struct VertexData {
	Vector4 position{};
	Vector2 texcoord{};
	Vector3 normal{};
};

/// <summary>マテリアル定数バッファ用</summary>
struct Material {
	Vector4   color = { 1.0f, 1.0f, 1.0f, 1.0f };
	int32_t   enableLighting = true;
	float     padding[3] = {};
	Matrix4x4 uvTransform = {};
	float     shininess = 0.0f;                         // 光沢度。0 以下ならライトの標準の光沢度を使う
	Vector3   specularColor = { 1.0f, 1.0f, 1.0f };     // 鏡面反射色 (ハイライトの色)
};

/// <summary>WVP行列定数バッファ用</summary>
struct TransformationMatrix {
	Matrix4x4 WVP;
	Matrix4x4 World;
	Matrix4x4 WorldInverseTranspose;	// ワールド行列の逆転置行列 (法線の変換用)
};

/// <summary>平行光源定数バッファ用</summary>
struct DirectionalLight {
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector3 direction = { 0.0f, -1.0f, 0.0f };
	float   intensity = 1.0f;
};

/// <summary>OBJマテリアルのファイルデータ</summary>
struct MaterialData {
	std::string textureFilePath;
	Vector4     color = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector2     uvOffset = { 0.0f, 0.0f };
	Vector2     uvScale = { 1.0f, 1.0f };
};

/// <summary>メッシュ単位のデータ</summary>
struct MeshData {
	std::vector<VertexData> vertices;
	MaterialData            material;
};

/// <summary>モデルデータ (複数メッシュ対応)</summary>
struct ModelData {
	std::vector<MeshData> meshes;
};

struct ParticleWorld {
	Matrix4x4 matWorld;
};

struct ParticleViewProjection {
	Matrix4x4 viewProjection;
};

struct ParticleColorData {
	Vector4 color;
};
