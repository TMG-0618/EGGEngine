#pragma once
// ============================================================
// AssimpLoader : assimp (Open Asset Import Library) で 3D モデルを読み、エンジンの ModelData にする
//
//   Model::CreateFromOBJ が .obj を読むときに使う。
//   ・assimp は externals/assimp に OBJ の読み込みに必要な分だけ入れて、ソリューション内の静的ライブラリとしてビルドする
//   ・座標系は今までの自前の OBJ 読み込みと同じにそろえる
//       位置・法線の X を反転 (右手系 → 左手系)、UV の V を反転 (1 - v)、三角形の頂点順を逆にする
//   ・マテリアル : 拡散色 (Kd)、テクスチャ (map_Kd)、テクスチャの -o / -s (UV のずらし・拡大)
//   ・法線の無いモデルは、assimp でなめらかな法線を作る
// ============================================================
#include <string>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {

    // directoryPath / filename を読む。失敗したら false (error に理由)
    bool LoadModelDataWithAssimp(const std::string& directoryPath, const std::string& filename,
        ModelData& outModelData, std::string* error = nullptr);

} // namespace EGGEngine
