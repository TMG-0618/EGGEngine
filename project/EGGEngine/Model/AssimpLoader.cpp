#include "EGGEngine/Model/AssimpLoader.h"

// assimp のヘッダはエンジンの警告設定 (警告をエラー扱い) の外に置く
#pragma warning(push, 0)
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#pragma warning(pop)

namespace EGGEngine {

    namespace {
        // マテリアル (拡散色・テクスチャ・UV のずらし / 拡大) を読む
        MaterialData ReadMaterial(const aiMaterial* material, const std::string& directoryPath) {
            MaterialData result;
            if (!material) return result;

            aiColor4D diffuse;
            if (material->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) == AI_SUCCESS) {
                result.color = { diffuse.r, diffuse.g, diffuse.b, 1.0f };
            }

            if (material->GetTextureCount(aiTextureType_DIFFUSE) > 0) {
                aiString path;
                if (material->GetTexture(aiTextureType_DIFFUSE, 0, &path) == AI_SUCCESS && path.length > 0) {
                    result.textureFilePath = directoryPath + "/" + path.C_Str();
                }
                // map_Kd の -o (ずらし) / -s (拡大)
                aiUVTransform transform;
                if (material->Get(AI_MATKEY_UVTRANSFORM(aiTextureType_DIFFUSE, 0), transform) == AI_SUCCESS) {
                    result.uvOffset = { transform.mTranslation.x, transform.mTranslation.y };
                    result.uvScale = { transform.mScaling.x, transform.mScaling.y };
                }
            }
            return result;
        }
    }

    bool LoadModelDataWithAssimp(const std::string& directoryPath, const std::string& filename,
        ModelData& outModelData, std::string* error)
    {
        outModelData = ModelData{};
        const std::string filePath = directoryPath + "/" + filename;

        Assimp::Importer importer;
        // 三角形にする / 法線が無ければなめらかな法線を作る。
        // 座標系 (左手系への変換) は、今までの OBJ 読み込みと同じになるよう下で自前で行う
        const unsigned int flags = aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_SortByPType;
        const aiScene* scene = importer.ReadFile(filePath.c_str(), flags);
        if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->HasMeshes()) {
            if (error) *error = "assimp: " + filePath + " : " + importer.GetErrorString();
            return false;
        }

        for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
            const aiMesh* mesh = scene->mMeshes[meshIndex];
            if (!(mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;   // 点・線だけのメッシュは描かない

            MeshData meshData;
            if (mesh->mMaterialIndex < scene->mNumMaterials) {
                meshData.material = ReadMaterial(scene->mMaterials[mesh->mMaterialIndex], directoryPath);
            }

            meshData.vertices.reserve(static_cast<size_t>(mesh->mNumFaces) * 3);
            for (unsigned int faceIndex = 0; faceIndex < mesh->mNumFaces; ++faceIndex) {
                const aiFace& face = mesh->mFaces[faceIndex];
                if (face.mNumIndices != 3) continue;
                // 頂点順反転 (右手 → 左手座標系)
                for (int corner = 2; corner >= 0; --corner) {
                    const unsigned int index = face.mIndices[corner];
                    VertexData vertex{};
                    const aiVector3D& p = mesh->mVertices[index];
                    vertex.position = { -p.x, p.y, p.z, 1.0f };
                    if (mesh->HasNormals()) {
                        const aiVector3D& n = mesh->mNormals[index];
                        vertex.normal = { -n.x, n.y, n.z };
                    } else {
                        vertex.normal = { 0.0f, 1.0f, 0.0f };
                    }
                    if (mesh->HasTextureCoords(0)) {
                        const aiVector3D& t = mesh->mTextureCoords[0][index];
                        vertex.texcoord = { t.x, 1.0f - t.y };
                    } else {
                        vertex.texcoord = { 0.0f, 0.0f };
                    }
                    meshData.vertices.push_back(vertex);
                }
            }
            if (!meshData.vertices.empty()) outModelData.meshes.push_back(std::move(meshData));
        }

        if (outModelData.meshes.empty()) {
            if (error) *error = "assimp: " + filePath + " : no triangles";
            return false;
        }
        return true;
    }

} // namespace EGGEngine
