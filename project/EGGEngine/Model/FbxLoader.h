#pragma once
// ============================================================
// FbxLoader : FBX ファイルから、エンジンのモデルデータ (ModelData) を作る
//
//   Model::CreateFromFBX / Model::CreateFromOBJ(拡張子が .fbx のとき) が内部で使う。
//   読み込みには ufbx (externals/ufbx。MIT ライセンスの 1 ファイルのライブラリ) を使う。
//
//   ■今できること
//     ・メッシュ(形・UV・法線)。ポリゴンは三角形に分ける。複数のメッシュ・複数のノードもまとめて 1 つのモデルにする
//     ・各ノードの位置・回転・大きさは、頂点に焼き込む(Blender で動かした位置のまま出る)
//     ・マテリアルの色とテクスチャ(画像ファイル / FBX に埋め込まれた画像)
//     ・座標系・単位を OBJ と同じ向き・大きさに合わせる(Blender から OBJ / FBX どちらで出しても同じ見た目)
//     ・ボーン (スキニング) とアニメーション (outSkin を渡したとき)
//         ボーン 1 頂点につき最大 4 本 (重みの大きい順)。アニメーションは FBX のテイク (Blender のアクション) ごとに、
//         FBX のフレームレートで全ボーンのワールド行列を記録する (SkeletalAnimation.h)
//   ■まだできないこと
//     ・ボーンに親子付けしただけの (スキンの無い) メッシュは、ボーンについて動かない
//     ・ブレンドシェイプ (シェイプキー)
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Model/SkeletalAnimation.h"

namespace EGGEngine {

    // 読み込んだ FBX の中身の概要(確認・デバッグ用)
    struct FbxModelInfo {
        int meshCount = 0;              // メッシュの数
        int triangleCount = 0;          // 三角形の数(全部)
        int materialCount = 0;
        int boneCount = 0;              // ボーンの数(スキニングで使われているもの)
        std::vector<std::string> animations;    // アニメーション(テイク)の名前
        std::vector<std::string> textures;      // 使ったテクスチャのパス
        std::vector<std::string> skippedTextures;   // 見つからない / 読めない形式(.tga .psd .dds など)で使わなかったテクスチャ
        float sourceUnitMeters = 1.0f;  // FBX の 1 単位が何メートルだったか(Blender = 1、Maya / 3ds Max は 0.01 が多い)
        std::string creator;            // 作ったソフト(例: "Blender (stable FBX IO) - 4.1.0")
    };

    struct FbxLoadSettings {
        // 読み込んだ大きさに掛ける倍率。1 = FBX の単位をメートルに直した大きさ(OBJ と同じ)
        float scale = 1.0f;
        // FBX に埋め込まれたテクスチャを書き出すフォルダ(空 = FBX と同じ場所の "<名前>.fbm")
        std::string embeddedTextureDirectory;
    };

    // directoryPath/filename の FBX を読んで out に入れる。失敗したら false(error に理由)
    //   outSkin を渡すと、ボーン・頂点の重み・アニメーション (スケルトンアニメーション) も読む。
    //   スキンの無い FBX なら outSkin->bones は空のまま
    bool LoadFbxModelData(const std::string& directoryPath, const std::string& filename, ModelData& out,
        const FbxLoadSettings& settings = FbxLoadSettings{}, FbxModelInfo* info = nullptr, std::string* error = nullptr,
        SkinnedModelData* outSkin = nullptr);

    // ファイル名が .fbx か(大文字小文字を区別しない)
    bool IsFbxFile(const std::string& filename);

} // namespace EGGEngine
