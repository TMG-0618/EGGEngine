assimp (Open Asset Import Library) v5.4.3
https://github.com/assimp/assimp  (ライセンス : LICENSE / 3-clause BSD)

EGGEngine で OBJ と glTF (.gltf / .glb) を読むために、必要な分だけを取り出したもの。
  ・code/AssetLib/ObjFile : OBJ の読み込み (元のフォルダ名は Obj。.gitignore の [Oo]bj/ に当たるので名前を変えた)
  ・code/AssetLib/glTF, glTF2 : glTF 1.0 / 2.0 の読み込み (書き出し用の .cpp は入れていない。ヘッダは読み込み側が使うので入れてある)
  ・code/Common, CApi, Geometry, Material, PostProcessing : assimp の本体
  ・contrib/zlib, unzip, utf8cpp : 本体が使うライブラリ
  ・contrib/rapidjson : glTF の JSON の読み込みに使うライブラリ (MIT)
  ・include/assimp/config.h, revision.h : CMake が作るファイルを、生成済みのものとして入れてある
  ・assimp.vcxproj : ソリューション内でビルドする静的ライブラリ (CMake は不要)

元から変えた所
  ・code/AssetLib/ObjFile/ObjFileData.h : Kd (拡散色) の無いマテリアルの色を 0.6 → 1.0 (白) にした
    (エンジンの今までの OBJ 読み込みと同じ見た目にするため)
  ・#include "AssetLib/Obj/..." → "AssetLib/ObjFile/..." (フォルダ名の変更に合わせて)

他の形式も読みたくなったら、assimp の元のソースから code/AssetLib/<形式> を足して、
assimp.vcxproj の ASSIMP_BUILD_NO_<形式>_IMPORTER を消す。
