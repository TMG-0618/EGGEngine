#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "Vector2.h"
#include "Vector3.h"
#include "Vector4.h"
#include "Matrix4x4.h"

/// ===================================================
/// エンジン共通の構造体・定数定義
/// ===================================================

// ウィンドウサイズ定数
inline constexpr int32_t kClientWidth = 1280;
inline constexpr int32_t kClientHeight = 720;

/// <summary>スケール・回転・移動を持つトランスフォーム</summary>
struct Transform {
	Vector3 scale = { 1.0f, 1.0f, 1.0f };
	Vector3 rotate = { 0.0f, 0.0f, 0.0f };
	Vector3 translate = { 0.0f, 0.0f, 0.0f };
};

/// <summary>頂点データ (位置・UV・法線)</summary>
struct VertexData {
	Vector4 position;
	Vector2 texcoord;
	Vector3 normal;
};

/// <summary>マテリアル定数バッファ用</summary>
struct Material {
	Vector4   color = { 1.0f, 1.0f, 1.0f, 1.0f };
	int32_t   enableLighting = true;
	float     padding[3] = {};
	Matrix4x4 uvTransform = {};
};

/// <summary>WVP行列定数バッファ用</summary>
struct TransformationMatrix {
	Matrix4x4 WVP;
	Matrix4x4 World;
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