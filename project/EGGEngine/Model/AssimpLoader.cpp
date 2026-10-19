#include "EGGEngine/Model/AssimpLoader.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

// assimp のヘッダはエンジンの警告設定 (警告をエラー扱い) の外に置く
#pragma warning(push, 0)
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#pragma warning(pop)

namespace EGGEngine {

    namespace fs = std::filesystem;

    namespace {
        std::string LowerExtension(const std::string& filename) {
            std::string ext = fs::path(filename).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext;
        }

        // assimp の行列 (列ベクトル形式) → エンジンの行列 (行ベクトル形式) + 右手系 → 左手系 (X 反転)
        Matrix4x4 ToEngineMatrix(const aiMatrix4x4& source) {
            aiMatrix4x4 m = source;
            m.Transpose();   // 列ベクトル形式を行ベクトル形式に転置
            Matrix4x4 result;
            for (int row = 0; row < 4; ++row) {
                for (int column = 0; column < 4; ++column) result.m[row][column] = m[row][column];
            }
            // 頂点の X を反転しているので、行列も S * M * S (S = X 反転) にする。
            // 結果として、X 行か X 列のどちらか片方だけに入っている要素の符号が反転する
            for (int i = 0; i < 4; ++i) {
                if (i != 0) { result.m[0][i] = -result.m[0][i]; result.m[i][0] = -result.m[i][0]; }
            }
            return result;
        }

        // assimp のノード (aiNode) → エンジンの Node。子も再帰的に読んで階層構造を作る
        Node ReadNode(const aiNode* node) {
            Node result;
            result.localMatrix = ToEngineMatrix(node->mTransformation);   // node の localMatrix を取得
            result.name = node->mName.C_Str();                            // Node 名を格納
            result.children.resize(node->mNumChildren);                   // 子供の数だけ確保
            for (uint32_t childIndex = 0; childIndex < node->mNumChildren; ++childIndex) {
                // 再帰的に読んで階層構造を作っていく
                result.children[childIndex] = ReadNode(node->mChildren[childIndex]);
            }
            return result;
        }

        // ファイルに埋め込まれた画像 ("*0" など) を、<モデル名>.textures フォルダに書き出してそのパスを返す
        std::string ExtractEmbeddedTexture(const aiScene* scene, const char* reference,
            const std::string& directoryPath, const std::string& filename) {
            const aiTexture* texture = scene->GetEmbeddedTexture(reference);
            if (!texture || texture->mHeight != 0) return std::string();   // 圧縮されていない生の画素は未対応

            std::string name = texture->mFilename.length > 0 ? fs::path(texture->mFilename.C_Str()).filename().string() : std::string();
            if (name.empty() || name.find('*') != std::string::npos) {
                std::string index = reference[0] == '*' ? std::string(reference + 1) : std::string("0");
                std::string hint = texture->achFormatHint;
                if (hint == "jpeg") hint = "jpg";
                if (hint.empty()) hint = "png";
                name = "texture" + index + "." + hint;
            }

            const fs::path directory = fs::path(directoryPath) / (fs::path(filename).stem().string() + ".textures");
            const fs::path out = directory / name;
            std::error_code ec;
            if (!fs::is_regular_file(out, ec)) {
                fs::create_directories(directory, ec);
                std::ofstream file(out, std::ios::binary);
                if (!file.is_open()) return std::string();
                file.write(reinterpret_cast<const char*>(texture->pcData), static_cast<std::streamsize>(texture->mWidth));
            }
            return out.lexically_normal().generic_string();
        }

        // マテリアル (拡散色・テクスチャ・UV のずらし / 拡大) を読む
        MaterialData ReadMaterial(const aiScene* scene, const aiMaterial* material,
            const std::string& directoryPath, const std::string& filename) {
            MaterialData result;
            if (!material) return result;

            aiColor4D diffuse;
            if (material->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) == AI_SUCCESS ||
                material->Get(AI_MATKEY_BASE_COLOR, diffuse) == AI_SUCCESS) {
                result.color = { diffuse.r, diffuse.g, diffuse.b, 1.0f };
            }

            // OBJ は DIFFUSE、glTF は BASE_COLOR (assimp は両方に入れることが多い)
            for (aiTextureType type : { aiTextureType_DIFFUSE, aiTextureType_BASE_COLOR }) {
                if (material->GetTextureCount(type) == 0) continue;
                aiString path;
                if (material->GetTexture(type, 0, &path) != AI_SUCCESS || path.length == 0) continue;
                if (path.data[0] == '*' || scene->GetEmbeddedTexture(path.C_Str())) {
                    result.textureFilePath = ExtractEmbeddedTexture(scene, path.C_Str(), directoryPath, filename);
                } else {
                    result.textureFilePath = (fs::path(directoryPath) / fs::path(path.C_Str())).lexically_normal().generic_string();
                }
                // map_Kd の -o (ずらし) / -s (拡大)、glTF の KHR_texture_transform
                aiUVTransform transform;
                if (material->Get(AI_MATKEY_UVTRANSFORM(type, 0), transform) == AI_SUCCESS) {
                    result.uvOffset = { transform.mTranslation.x, transform.mTranslation.y };
                    result.uvScale = { transform.mScaling.x, transform.mScaling.y };
                }
                if (!result.textureFilePath.empty()) break;
            }
            return result;
        }

        // メッシュ 1 つを、nodeMatrix (Root から見たノードの行列) を焼き込んで MeshData にする
        MeshData ReadMesh(const aiScene* scene, const aiMesh* mesh, const Matrix4x4& nodeMatrix, bool applyMatrix,
            const std::string& directoryPath, const std::string& filename) {
            MeshData meshData;
            if (mesh->mMaterialIndex < scene->mNumMaterials) {
                meshData.material = ReadMaterial(scene, scene->mMaterials[mesh->mMaterialIndex], directoryPath, filename);
            }
            // 法線は逆転置行列で変換する (非均一スケールでも面に垂直なまま)
            const Matrix4x4 normalMatrix = applyMatrix ? Matrix4x4::Transpose(Matrix4x4::Inverse(nodeMatrix)) : Matrix4x4::MakeIdentity();

            meshData.vertices.reserve(static_cast<size_t>(mesh->mNumFaces) * 3);
            for (unsigned int faceIndex = 0; faceIndex < mesh->mNumFaces; ++faceIndex) {
                const aiFace& face = mesh->mFaces[faceIndex];
                if (face.mNumIndices != 3) continue;
                // 頂点順反転 (右手 → 左手座標系)
                for (int corner = 2; corner >= 0; --corner) {
                    const unsigned int index = face.mIndices[corner];
                    VertexData vertex{};
                    const aiVector3D& p = mesh->mVertices[index];
                    Vector3 position{ -p.x, p.y, p.z };
                    Vector3 normal{ 0.0f, 1.0f, 0.0f };
                    if (mesh->HasNormals()) {
                        const aiVector3D& n = mesh->mNormals[index];
                        normal = { -n.x, n.y, n.z };
                    }
                    if (applyMatrix) {
                        position = Matrix4x4::Transform(position, nodeMatrix);
                        normal = Matrix4x4::TransformNormal(normal, normalMatrix);
                        const float length = Vector3::Length(normal);
                        if (length > 1e-6f) normal = normal / length;
                    }
                    vertex.position = { position.x, position.y, position.z, 1.0f };
                    vertex.normal = normal;
                    if (mesh->HasTextureCoords(0)) {
                        const aiVector3D& t = mesh->mTextureCoords[0][index];
                        vertex.texcoord = { t.x, 1.0f - t.y };
                    } else {
                        vertex.texcoord = { 0.0f, 0.0f };
                    }
                    meshData.vertices.push_back(vertex);
                }
            }
            return meshData;
        }

        bool IsIdentity(const Matrix4x4& m) {
            for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) {
                if (std::fabs(m.m[r][c] - (r == c ? 1.0f : 0.0f)) > 1e-6f) return false;
            }
            return true;
        }

        // ノードを順にたどって、ノードが持つメッシュを読む。
        // nodeMatrix : Root から見たこのノードの行列 (Root 自身の行列は含まない。Root の行列は描画時に掛ける)
        void ReadNodeMeshes(const aiScene* scene, const aiNode* node, const Matrix4x4& nodeMatrix,
            const std::string& directoryPath, const std::string& filename,
            ModelData& out, std::vector<bool>& used) {
            const bool applyMatrix = !IsIdentity(nodeMatrix);
            for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
                const unsigned int meshIndex = node->mMeshes[i];
                if (meshIndex >= scene->mNumMeshes) continue;
                used[meshIndex] = true;
                const aiMesh* mesh = scene->mMeshes[meshIndex];
                if (!(mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;   // 点・線だけのメッシュは描かない
                MeshData meshData = ReadMesh(scene, mesh, nodeMatrix, applyMatrix, directoryPath, filename);
                if (!meshData.vertices.empty()) out.meshes.push_back(std::move(meshData));
            }
            for (unsigned int i = 0; i < node->mNumChildren; ++i) {
                const aiNode* child = node->mChildren[i];
                // 子の行列 = 子の localMatrix × 親までの行列 (行ベクトル形式なので、子が左)
                const Matrix4x4 childMatrix = Matrix4x4::Multiply(ToEngineMatrix(child->mTransformation), nodeMatrix);
                ReadNodeMeshes(scene, child, childMatrix, directoryPath, filename, out, used);
            }
        }
    }

    bool IsAssimpModelFile(const std::string& filename) {
        const std::string ext = LowerExtension(filename);
        return ext == ".obj" || ext == ".gltf" || ext == ".glb";
    }

    bool LoadModelDataWithAssimp(const std::string& directoryPath, const std::string& filename,
        ModelData& outModelData, std::string* error)
    {
        outModelData = ModelData{};
        const std::string filePath = directoryPath + "/" + filename;

        Assimp::Importer importer;
        // 三角形にする / 法線が無ければなめらかな法線を作る。
        // 座標系 (左手系への変換) は、今までの OBJ 読み込みと同じになるよう自前で行う
        const unsigned int flags = aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_SortByPType;
        const aiScene* scene = importer.ReadFile(filePath.c_str(), flags);
        if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->HasMeshes() || !scene->mRootNode) {
            if (error) *error = "assimp: " + filePath + " : " + importer.GetErrorString();
            return false;
        }

        // シーン全体の階層構造 (Root の行列は描画時に使う)
        outModelData.rootNode = ReadNode(scene->mRootNode);

        // ノードが持つメッシュを、ノードの位置に置いて読む
        std::vector<bool> used(scene->mNumMeshes, false);
        ReadNodeMeshes(scene, scene->mRootNode, Matrix4x4::MakeIdentity(), directoryPath, filename, outModelData, used);
        // どのノードにも付いていないメッシュも、そのまま読む
        for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
            if (used[meshIndex] || !(scene->mMeshes[meshIndex]->mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;
            MeshData meshData = ReadMesh(scene, scene->mMeshes[meshIndex], Matrix4x4::MakeIdentity(), false, directoryPath, filename);
            if (!meshData.vertices.empty()) outModelData.meshes.push_back(std::move(meshData));
        }

        if (outModelData.meshes.empty()) {
            if (error) *error = "assimp: " + filePath + " : no triangles";
            return false;
        }
        return true;
    }

} // namespace EGGEngine
