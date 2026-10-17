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
            return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tif" || ext == ".tiff" || ext == ".gif";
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
        const FbxLoadSettings& settings, FbxModelInfo* info, std::string* error) {
        out.meshes.clear();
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

            // マテリアルが分かれていなければ、全部の面を 1 つとして扱う
            const size_t partCount = mesh->material_parts.count > 0 ? mesh->material_parts.count : 1;
            for (size_t p = 0; p < partCount; ++p) {
                const ufbx_mesh_part* part = mesh->material_parts.count > 0 ? &mesh->material_parts.data[p] : nullptr;
                const size_t faceCount = part ? part->face_indices.count : mesh->num_faces;
                if (faceCount == 0) continue;

                MeshData meshData;
                const uint32_t materialIndex = part ? part->index : 0;
                const ufbx_material* material = materialIndex < materials.count ? materials.data[materialIndex] : nullptr;
                meshData.material = ToMaterial(material, directoryPath, embeddedDirectory, info);

                for (size_t f = 0; f < faceCount; ++f) {
                    const ufbx_face face = mesh->faces.data[part ? part->face_indices.data[f] : f];
                    if (face.num_indices < 3) continue;     // 点・線は描かない
                    const uint32_t triangles = ufbx_triangulate_face(triangleIndices.data(), triangleIndices.size(), mesh, face);
                    for (uint32_t t = 0; t < triangles; ++t) {
                        VertexData corner[3];
                        for (int c = 0; c < 3; ++c) {
                            const uint32_t index = triangleIndices[t * 3 + c];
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
                        if (mirrored) {
                            meshData.vertices.push_back(corner[0]);
                            meshData.vertices.push_back(corner[1]);
                            meshData.vertices.push_back(corner[2]);
                        } else {
                            meshData.vertices.push_back(corner[2]);
                            meshData.vertices.push_back(corner[1]);
                            meshData.vertices.push_back(corner[0]);
                        }
                    }
                }
                if (meshData.vertices.empty()) continue;
                if (info) info->triangleCount += static_cast<int>(meshData.vertices.size() / 3);
                out.meshes.push_back(std::move(meshData));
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
