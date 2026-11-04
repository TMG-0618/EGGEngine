#include "FbxLoader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>

#include "externals/ufbx/ufbx.h"

namespace EGGEngine {

    namespace {
        namespace fs = std::filesystem;

        std::string ToString(const ufbx_string& s) { return std::string(s.data, s.length); }

        // エンジン(TextureManager = WIC)で読める画像か
        bool IsSupportedImage(const std::string& path) {
            std::string ext = fs::path(path).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tif" || ext == ".tiff" || ext == ".gif" || ext == ".dds";
        }

        std::string TextureName(const ufbx_texture* texture) {
            if (!texture) return std::string();
            std::string name = ToString(texture->filename);
            if (name.empty()) name = ToString(texture->relative_filename);
            if (name.empty()) name = ToString(texture->absolute_filename);
            return name;
        }

        // FBX が覚えているテクスチャの場所から、実際にあるファイルを探す。
        // FBX には作った人の PC のフルパスが入っていることが多いので、FBX と同じフォルダなども探す
        std::string ResolveTexture(const ufbx_texture* texture, const std::string& directoryPath,
            const std::string& embeddedDirectory) {
            if (!texture) return std::string();
            // レイヤーテクスチャなどは、中のファイルのテクスチャを使う
            if (texture->type != UFBX_TEXTURE_FILE && texture->file_textures.count > 0) texture = texture->file_textures.data[0];

            std::error_code ec;
            const fs::path dir = directoryPath.empty() ? fs::path(".") : fs::path(directoryPath);
            const std::string absolute = ToString(texture->absolute_filename);
            const std::string relative = ToString(texture->relative_filename);
            std::string name = fs::path(ToString(texture->filename)).filename().string();
            if (name.empty()) name = fs::path(relative).filename().string();
            if (name.empty()) name = fs::path(absolute).filename().string();

            std::vector<fs::path> candidates;
            if (!relative.empty()) candidates.push_back(dir / relative);
            if (!name.empty()) {
                candidates.push_back(dir / name);
                candidates.push_back(dir / "textures" / name);
                candidates.push_back(dir / "Textures" / name);
            }
            if (!absolute.empty()) candidates.push_back(fs::path(absolute));
            for (const auto& path : candidates) {
                if (fs::is_regular_file(path, ec)) return path.lexically_normal().generic_string();
            }

            // FBX の中に画像が埋め込まれていれば、ファイルに書き出して使う
            if (texture->content.size > 0 && !name.empty()) {
                const fs::path out = fs::path(embeddedDirectory) / name;
                if (!fs::is_regular_file(out, ec)) {
                    fs::create_directories(out.parent_path(), ec);
                    std::ofstream file(out, std::ios::binary);
                    if (!file.is_open()) return std::string();
                    file.write(static_cast<const char*>(texture->content.data), static_cast<std::streamsize>(texture->content.size));
                }
                return out.lexically_normal().generic_string();
            }
            return std::string();
        }

        // マテリアル → エンジンの MaterialData(色とテクスチャ)
        MaterialData ToMaterial(const ufbx_material* material, const std::string& directoryPath,
            const std::string& embeddedDirectory, FbxModelInfo* info) {
            MaterialData out;
            if (!material) return out;
            // PBR(Blender の Principled BSDF など)の基本色 → 無ければ昔ながらの Diffuse
            const ufbx_material_map& pbr = material->pbr.base_color;
            const ufbx_material_map& diffuse = material->fbx.diffuse_color;
            const ufbx_texture* texture = pbr.texture ? pbr.texture : diffuse.texture;
            out.textureFilePath = ResolveTexture(texture, directoryPath, embeddedDirectory);
            if (!out.textureFilePath.empty() && !IsSupportedImage(out.textureFilePath)) out.textureFilePath.clear();
            if (texture && out.textureFilePath.empty() && info) info->skippedTextures.push_back(TextureName(texture));
            if (!out.textureFilePath.empty()) {
                // テクスチャがあるときは、色はテクスチャのまま(白を掛ける)
                out.color = { 1.0f, 1.0f, 1.0f, 1.0f };
                if (info) info->textures.push_back(out.textureFilePath);
            } else if (pbr.has_value) {
                out.color = { static_cast<float>(pbr.value_vec4.x), static_cast<float>(pbr.value_vec4.y),
                              static_cast<float>(pbr.value_vec4.z), 1.0f };
            } else if (diffuse.has_value) {
                out.color = { static_cast<float>(diffuse.value_vec3.x), static_cast<float>(diffuse.value_vec3.y),
                              static_cast<float>(diffuse.value_vec3.z), 1.0f };
            }
            return out;
        }

        // ufbx の行列 (列ベクトル形式・右手系) → エンジンの行列 (行ベクトル形式・X 反転で左手系・scale 倍)
        //   頂点を p_engine = p * C (C = diag(-scale, scale, scale, 1)) で変換しているので、行列は C^-1 * A^T * C
        Matrix4x4 ToEngineMatrix(const ufbx_matrix& a, float scale) {
            const float sign[3] = { -1.0f, 1.0f, 1.0f };
            Matrix4x4 m = Matrix4x4::MakeIdentity();
            for (int r = 0; r < 3; ++r) {
                const ufbx_vec3 basis = a.cols[r];      // 転置すると、列が行になる
                const float v[3] = { static_cast<float>(basis.x), static_cast<float>(basis.y), static_cast<float>(basis.z) };
                for (int c = 0; c < 3; ++c) m.m[r][c] = sign[r] * sign[c] * v[c];
                m.m[r][3] = 0.0f;
            }
            const float t[3] = { static_cast<float>(a.cols[3].x), static_cast<float>(a.cols[3].y), static_cast<float>(a.cols[3].z) };
            for (int c = 0; c < 3; ++c) m.m[3][c] = sign[c] * t[c] * scale;
            m.m[3][3] = 1.0f;
            return m;
        }

        float Determinant3x3(const ufbx_matrix& m) {
            const ufbx_vec3 a = m.cols[0], b = m.cols[1], c = m.cols[2];
            return static_cast<float>(a.x * (b.y * c.z - b.z * c.y) - b.x * (a.y * c.z - a.z * c.y) + c.x * (a.y * b.z - a.z * b.y));
        }
    }

    bool IsFbxFile(const std::string& filename) {
        std::string ext = fs::path(filename).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return ext == ".fbx";
    }

    bool LoadFbxModelData(const std::string& directoryPath, const std::string& filename, ModelData& out,
        const FbxLoadSettings& settings, FbxModelInfo* info, std::string* error, SkinnedModelData* outSkin) {
        out.meshes.clear();
        if (outSkin) *outSkin = SkinnedModelData{};
        const std::string path = directoryPath.empty() ? filename : directoryPath + "/" + filename;

        // ---- 読み込み ----
        //   座標系は「右手系・Y が上」、単位は「メートル」にそろえてもらう(Blender の OBJ と同じ状態)。
        //   そのあと OBJ の読み込みと同じ変換(X を反転して左手系へ)をここでする
        ufbx_load_opts opts = {};
        opts.target_axes = ufbx_axes_right_handed_y_up;
        opts.target_unit_meters = 1.0f;
        opts.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
        opts.generate_missing_normals = true;
        ufbx_error loadError = {};
        ufbx_scene* scene = ufbx_load_file(path.c_str(), &opts, &loadError);
        if (!scene) {
            if (error) *error = "FBX を読めませんでした: " + path + " (" + ToString(loadError.description) + ")";
            return false;
        }

        const std::string embeddedDirectory = !settings.embeddedTextureDirectory.empty()
            ? settings.embeddedTextureDirectory
            : (fs::path(path).parent_path() / (fs::path(filename).stem().string() + ".fbm")).generic_string();

        if (info) {
            *info = FbxModelInfo{};
            info->meshCount = static_cast<int>(scene->meshes.count);
            info->materialCount = static_cast<int>(scene->materials.count);
            info->boneCount = static_cast<int>(scene->skin_clusters.count);
            info->sourceUnitMeters = static_cast<float>(scene->settings.original_unit_meters);
            info->creator = ToString(scene->metadata.creator);
            for (size_t i = 0; i < scene->anim_stacks.count; ++i) info->animations.push_back(ToString(scene->anim_stacks.data[i]->name));
        }

        const float scale = settings.scale;
        std::vector<uint32_t> triangleIndices;

        // ---- ボーン (スキンのクラスターが指しているノード) ----
        //   boneOfNode[ノードの typed_id] = ボーンの番号 (-1 = ボーンではない)
        std::vector<int> boneOfNode(scene->nodes.count, -1);
        std::vector<const ufbx_node*> boneNodes;
        if (outSkin) {
            for (size_t i = 0; i < scene->skin_clusters.count; ++i) {
                const ufbx_skin_cluster* cluster = scene->skin_clusters.data[i];
                const ufbx_node* bone = cluster->bone_node;
                if (!bone || boneOfNode[bone->typed_id] >= 0) continue;
                boneOfNode[bone->typed_id] = static_cast<int>(boneNodes.size());
                boneNodes.push_back(bone);
                outSkin->bindWorld.push_back(ToEngineMatrix(cluster->bind_to_world, scale));
            }
            for (const ufbx_node* bone : boneNodes) {
                SkeletalBone b;
                b.name = ToString(bone->name);
                for (const ufbx_node* p = bone->parent; p; p = p->parent) {
                    if (boneOfNode[p->typed_id] >= 0) { b.parent = boneOfNode[p->typed_id]; break; }
                }
                outSkin->bones.push_back(std::move(b));
            }
        }

        // ---- メッシュを持っているノードごとに、マテリアルごとの MeshData を作る ----
        for (size_t n = 0; n < scene->nodes.count; ++n) {
            const ufbx_node* node = scene->nodes.data[n];
            const ufbx_mesh* mesh = node->mesh;
            if (!mesh || mesh->num_faces == 0) continue;

            // ノードの位置・回転・大きさを頂点に焼き込む(法線用の行列は別)
            const ufbx_matrix toWorld = node->geometry_to_world;
            const ufbx_matrix normalMatrix = ufbx_get_compatible_matrix_for_normals(node);
            const bool mirrored = Determinant3x3(toWorld) < 0.0f;     // 裏返しのスケールなら、面の向きも逆にする
            const ufbx_material_list& materials = node->materials.count > 0 ? node->materials : mesh->materials;
            triangleIndices.resize(mesh->max_face_triangles * 3);

            // スキン (ボーンの重み)。逆バインド行列 = バインドポーズの頂点 (ワールド) → ボーンの空間
            const ufbx_skin_deformer* skin = (outSkin && !boneNodes.empty() && mesh->skin_deformers.count > 0) ? mesh->skin_deformers.data[0] : nullptr;
            std::vector<Matrix4x4> meshInverseBind;
            if (skin) {
                meshInverseBind.assign(boneNodes.size(), Matrix4x4::MakeIdentity());
                const ufbx_matrix worldToGeometry = ufbx_matrix_invert(&toWorld);
                for (size_t c = 0; c < skin->clusters.count; ++c) {
                    const ufbx_skin_cluster* cluster = skin->clusters.data[c];
                    if (!cluster->bone_node) continue;
                    const ufbx_matrix worldToBone = ufbx_matrix_mul(&cluster->geometry_to_bone, &worldToGeometry);
                    meshInverseBind[boneOfNode[cluster->bone_node->typed_id]] = ToEngineMatrix(worldToBone, scale);
                }
            }
            // 頂点 (FBX の頂点番号) の重み → 上位 4 本を合計 1 にして SkinWeight にする
            auto makeWeight = [&](uint32_t index) {
                SkinWeight result;
                const uint32_t vertex = mesh->vertex_indices.data[index];
                if (!skin || vertex >= skin->vertices.count) return result;
                const ufbx_skin_vertex& sv = skin->vertices.data[vertex];
                struct Influence { uint32_t bone; float weight; };
                Influence top[4] = {};
                int used = 0;
                for (uint32_t w = 0; w < sv.num_weights; ++w) {
                    const ufbx_skin_weight& sw = skin->weights.data[sv.weight_begin + w];
                    if (sw.cluster_index >= skin->clusters.count || !skin->clusters.data[sw.cluster_index]->bone_node) continue;
                    const Influence inf{ static_cast<uint32_t>(boneOfNode[skin->clusters.data[sw.cluster_index]->bone_node->typed_id]), static_cast<float>(sw.weight) };
                    if (inf.weight <= 0.0f) continue;
                    // 重みの大きい順に 4 本まで残す
                    int slot = used < 4 ? used++ : -1;
                    if (slot < 0) {
                        int smallest = 0;
                        for (int k = 1; k < 4; ++k) if (top[k].weight < top[smallest].weight) smallest = k;
                        if (top[smallest].weight >= inf.weight) continue;
                        slot = smallest;
                    }
                    top[slot] = inf;
                }
                float total = 0.0f;
                for (int k = 0; k < used; ++k) total += top[k].weight;
                if (total <= 0.0f) return result;
                for (int k = 0; k < used; ++k) { result.bone[k] = top[k].bone; result.weight[k] = top[k].weight / total; }
                return result;
            };

            // マテリアルが分かれていなければ、全部の面を 1 つとして扱う
            const size_t partCount = mesh->material_parts.count > 0 ? mesh->material_parts.count : 1;
            for (size_t p = 0; p < partCount; ++p) {
                const ufbx_mesh_part* part = mesh->material_parts.count > 0 ? &mesh->material_parts.data[p] : nullptr;
                const size_t faceCount = part ? part->face_indices.count : mesh->num_faces;
                if (faceCount == 0) continue;

                MeshData meshData;
                SkinnedMeshData skinMesh;
                const uint32_t materialIndex = part ? part->index : 0;
                const ufbx_material* material = materialIndex < materials.count ? materials.data[materialIndex] : nullptr;
                meshData.material = ToMaterial(material, directoryPath, embeddedDirectory, info);

                for (size_t f = 0; f < faceCount; ++f) {
                    const ufbx_face face = mesh->faces.data[part ? part->face_indices.data[f] : f];
                    if (face.num_indices < 3) continue;     // 点・線は描かない
                    const uint32_t triangles = ufbx_triangulate_face(triangleIndices.data(), triangleIndices.size(), mesh, face);
                    for (uint32_t t = 0; t < triangles; ++t) {
                        VertexData corner[3];
                        SkinWeight cornerWeight[3];
                        for (int c = 0; c < 3; ++c) {
                            const uint32_t index = triangleIndices[t * 3 + c];
                            if (skin) cornerWeight[c] = makeWeight(index);
                            const ufbx_vec3 p = ufbx_transform_position(&toWorld, ufbx_get_vertex_vec3(&mesh->vertex_position, index));
                            ufbx_vec3 nrm = { 0.0, 1.0, 0.0 };
                            if (mesh->vertex_normal.exists) {
                                nrm = ufbx_transform_direction(&normalMatrix, ufbx_get_vertex_vec3(&mesh->vertex_normal, index));
                                const double length = std::sqrt(nrm.x * nrm.x + nrm.y * nrm.y + nrm.z * nrm.z);
                                if (length > 1e-12) { nrm.x /= length; nrm.y /= length; nrm.z /= length; }
                            }
                            ufbx_vec2 uv = { 0.0, 0.0 };
                            if (mesh->vertex_uv.exists) uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, index);

                            // OBJ の読み込みと同じ変換: X を反転(右手系 → 左手系)、V を上下反転
                            VertexData& v = corner[c];
                            v.position = { -static_cast<float>(p.x) * scale, static_cast<float>(p.y) * scale, static_cast<float>(p.z) * scale, 1.0f };
                            v.normal = { -static_cast<float>(nrm.x), static_cast<float>(nrm.y), static_cast<float>(nrm.z) };
                            v.texcoord = { static_cast<float>(uv.x), 1.0f - static_cast<float>(uv.y) };
                        }
                        // X を反転したので面の表裏が逆になる → 頂点の順番を逆にする(OBJ と同じ)
                        static constexpr int kNormalOrder[3] = { 2, 1, 0 };
                        static constexpr int kMirroredOrder[3] = { 0, 1, 2 };
                        for (int k : (mirrored ? kMirroredOrder : kNormalOrder)) {
                            meshData.vertices.push_back(corner[k]);
                            if (skin) skinMesh.weights.push_back(cornerWeight[k]);
                        }
                    }
                }
                if (meshData.vertices.empty()) continue;
                if (info) info->triangleCount += static_cast<int>(meshData.vertices.size() / 3);
                out.meshes.push_back(std::move(meshData));
                if (outSkin) {
                    if (skin) skinMesh.inverseBind = meshInverseBind;
                    outSkin->meshes.push_back(std::move(skinMesh));
                }
            }
        }

        // ---- アニメーション : FBX のフレームレートで、各フレームのボーンのワールド行列を記録する ----
        if (outSkin && !boneNodes.empty()) {
            double rate = scene->settings.frames_per_second;
            if (!(rate > 0.0)) rate = 30.0;
            for (size_t a = 0; a < scene->anim_stacks.count; ++a) {
                const ufbx_anim_stack* stack = scene->anim_stacks.data[a];
                const double begin = stack->time_begin;
                const double length = (std::max)(stack->time_end - stack->time_begin, 0.0);
                SkeletalClip clip;
                clip.name = ToString(stack->name);
                clip.duration = static_cast<float>(length);
                clip.sampleRate = static_cast<float>(rate);
                clip.frameCount = static_cast<uint32_t>(std::floor(length * rate + 0.5)) + 1;
                clip.boneWorld.resize(static_cast<size_t>(clip.frameCount) * boneNodes.size());
                for (uint32_t f = 0; f < clip.frameCount; ++f) {
                    const double time = (std::min)(begin + f / rate, stack->time_end);
                    ufbx_scene* evaluated = ufbx_evaluate_scene(scene, stack->anim, time, nullptr, nullptr);
                    if (!evaluated) {
                        // 計算できなかったフレームはバインドポーズにしておく (潰れて見えないように)
                        std::copy(outSkin->bindWorld.begin(), outSkin->bindWorld.end(),
                            clip.boneWorld.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(f) * boneNodes.size()));
                        continue;
                    }
                    for (size_t b = 0; b < boneNodes.size(); ++b) {
                        const ufbx_node* node = evaluated->nodes.data[boneNodes[b]->typed_id];
                        clip.boneWorld[static_cast<size_t>(f) * boneNodes.size() + b] = ToEngineMatrix(node->node_to_world, scale);
                    }
                    ufbx_free_scene(evaluated);
                }
                if (clip.frameCount > 0) outSkin->clips.push_back(std::move(clip));
            }
        }
        ufbx_free_scene(scene);

        if (out.meshes.empty()) {
            if (error) *error = "FBX にメッシュがありません: " + path;
            return false;
        }
        if (info) {
            for (auto* list : { &info->textures, &info->skippedTextures }) {
                std::sort(list->begin(), list->end());
                list->erase(std::unique(list->begin(), list->end()), list->end());
            }
        }
        return true;
    }

} // namespace EGGEngine
