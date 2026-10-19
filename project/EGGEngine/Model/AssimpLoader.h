#pragma once
// ============================================================
// AssimpLoader : assimp (Open Asset Import Library) で 3D モデルを読み、エンジンの ModelData にする
//
//   Model::CreateFromOBJ が .obj / .gltf / .glb を読むときに使う (.fbx は FbxLoader)。
//   ・assimp は externals/assimp に OBJ と glTF の読み込みに必要な分だけ入れて、ソリューション内の静的ライブラリとしてビルドする
//   ・座標系は今までの自前の OBJ 読み込みと同じにそろえる
//       位置・法線の X を反転 (右手系 → 左手系)、UV の V を反転、三角形の頂点順を逆にする
//       ノードの行列も同じ変換をする (X 反転の行列 S で S * M * S)
//
//   ■ノード (階層構造)
//     ・ReadNode で assimp のノード (aiNode) をエンジンの Node に変換し、ModelData::rootNode に入れる
//     ・Root ノードの行列 (rootNode.localMatrix) は、描画するときにワールド行列の前に掛ける (Model::Draw)
//     ・Root より下のノードの行列は、読み込むときにメッシュの頂点に焼き込む
//       (glTF は 1 つのファイルに複数のノード・メッシュがあることが多いので、それぞれの位置に出るように)
//
//   ■マテリアル : 拡散色 (Kd / baseColorFactor)、テクスチャ (map_Kd / baseColorTexture)、UV のずらし・拡大
//     ・.glb などファイルの中に埋め込まれた画像は、「<モデル名>.textures」フォルダに書き出して使う
//   ・法線の無いモデルは、assimp でなめらかな法線を作る
// ============================================================
#include <string>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {

    // directoryPath / filename を読む。失敗したら false (error に理由)
    bool LoadModelDataWithAssimp(const std::string& directoryPath, const std::string& filename,
        ModelData& outModelData, std::string* error = nullptr);

    // assimp で読む形式か (.obj / .gltf / .glb)
    bool IsAssimpModelFile(const std::string& filename);

} // namespace EGGEngine
