#include "Resource/Model/ModelImporter.h"
#include <cstdint>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <assimp/material.h>
#include "Core/Utility/ErrorUtility.h"
#include <array>
#include <cctype>
#include <filesystem>
#include <algorithm>
#include <limits>
#include <cmath>
#include "Resource/Model/AssimpMutex.h"
#include "Resource/Model/AssimpIOSystem.h"
#include "Core/Utility/Log.h"
#include <iostream>
#include <memory>

namespace Irufemi {

namespace {
// ノードとメッシュの関連を解析するヘルパー関数
void ProcessNode(aiNode* node, const aiScene* scene, std::vector<ObjMesh>& meshes) {
    for (UINT i = 0; i < node->mNumMeshes; i++) {
        UINT meshIndex = node->mMeshes[i];
        if (meshIndex < meshes.size()) {
            meshes[meshIndex].nodeName = node->mName.C_Str();
        }
    }
    for (UINT i = 0; i < node->mNumChildren; i++) {
        ProcessNode(node->mChildren[i], scene, meshes);
    }
}

Node ReadNode(aiNode* node) {
    Node result;
    // Assimp は列優先・エンジンは行優先のため転置し、アニメーション評価用に SRT 分解結果も保持する
    aiMatrix4x4 aiLocalMatrix = node->mTransformation;
    aiLocalMatrix.Transpose();

    for (int32_t r = 0; r < 4; ++r) {
        for (int32_t c = 0; c < 4; ++c) {
            result.localMatrix.m[r][c] = aiLocalMatrix[r][c];
        }
    }

    aiVector3D scale, translate;
    aiQuaternion rotate;
    node->mTransformation.Decompose(scale, rotate, translate);
    result.transform.scale = {scale.x, scale.y, scale.z};
    result.transform.rotate = {rotate.x, rotate.y, rotate.z, rotate.w};
    result.transform.translate = {translate.x, translate.y, translate.z};

    result.name = node->mName.C_Str();
    result.children.resize(node->mNumChildren);
    for (uint32_t childIndex = 0; childIndex < node->mNumChildren; ++childIndex) {
        result.children[childIndex] = ReadNode(node->mChildren[childIndex]);
    }
    return result;
}

void CalculateBoundingSphere(ObjModel& model) {
    // 全メッシュの頂点から AABB を算出し、その中心を基準とした外接球半径を求める
    Irufemi::Vector3 minV = {(std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)(),
                             (std::numeric_limits<float>::max)()};
    Irufemi::Vector3 maxV = {(std::numeric_limits<float>::lowest)(), (std::numeric_limits<float>::lowest)(),
                             (std::numeric_limits<float>::lowest)()};
    bool hasVertices = false;

    for (const auto& mesh : model.meshes) {
        for (const auto& vertex : mesh.vertices) {
            minV.x = (std::min)(minV.x, vertex.position.x);
            minV.y = (std::min)(minV.y, vertex.position.y);
            minV.z = (std::min)(minV.z, vertex.position.z);
            maxV.x = (std::max)(maxV.x, vertex.position.x);
            maxV.y = (std::max)(maxV.y, vertex.position.y);
            maxV.z = (std::max)(maxV.z, vertex.position.z);
            hasVertices = true;
        }
    }

    if (!hasVertices) {
        model.boundingBox = Irufemi::AABB{{0, 0, 0}, {0, 0, 0}};
        model.boundingSphere.center = {0, 0, 0};
        model.boundingSphere.radius = 0.0f;
        return;
    }

    model.boundingBox = Irufemi::AABB{minV, maxV};
    model.boundingSphere.center = (minV + maxV) * 0.5f;

    float maxDistSq = 0.0f;
    for (const auto& mesh : model.meshes) {
        for (const auto& vertex : mesh.vertices) {
            Irufemi::Vector3 pos = {vertex.position.x, vertex.position.y, vertex.position.z};
            Irufemi::Vector3 diff = pos - model.boundingSphere.center;
            float distSq = Irufemi::Math::Dot(diff, diff);
            maxDistSq = (std::max)(maxDistSq, distSq);
        }
    }
    model.boundingSphere.radius = std::sqrt(maxDistSq);
}
} // namespace

ObjModel ModelImporter::Import(const std::string& fullPath) {
    ObjModel objModel;

    const std::string filePath = fullPath;

    // DirectX 左手座標系・三角形化・UV 反転を適用して Assimp でモデルを読み込む
    const unsigned int flags =
        aiProcess_Triangulate | aiProcess_FlipWindingOrder | aiProcess_FlipUVs | aiProcess_MakeLeftHanded;

    std::lock_guard<std::mutex> lock(Irufemi::AssimpMutex::Get());
    Assimp::Importer importer;
    // Assimp::Importer が IOHandler の所有権を引き取り内部解放する仕様のため release() で移譲
    importer.SetIOHandler(std::make_unique<AssimpIOSystem>().release());
    Log::OutPutLog(std::cout, "[ModelImporter] Assimp ReadFile START: " + filePath + "\n");
    const aiScene* scene = importer.ReadFile(filePath.c_str(), flags);
    Log::OutPutLog(std::cout, "[ModelImporter] Assimp ReadFile FINISH: " + filePath + "\n");
    if (!scene || !scene->HasMeshes()) {
        IRUFEMI_WARNING(false,
                        "Assimp failed to load model or no meshes found: " + std::string(importer.GetErrorString()));
        return ObjModel();
    }

    std::vector<ObjMaterial> convertedMaterials(scene->mNumMaterials);

    // 同一ディレクトリ内のフォールバック用ファイル一覧をループ外で1回のみキャッシュ
    const std::filesystem::path modelDir = std::filesystem::path(filePath).parent_path();
    /**
     * @struct DirFileEntry
     * @brief テクスチャ探索用にディレクトリ内ファイルの小文字名と正規化パスを保持する構造体
     */
    struct DirFileEntry {
        std::string lowerName;
        std::string normalizedPath;
    };
    std::vector<DirFileEntry> cachedDirFiles;
    bool dirFilesScanned = false;
    auto ensureDirFilesScanned = [&]() {
        if (dirFilesScanned) {
            return;
        }
        dirFilesScanned = true;
        std::error_code ec;
        if (!std::filesystem::exists(modelDir, ec) || !std::filesystem::is_directory(modelDir, ec)) {
            return;
        }
        for (const auto& entry : std::filesystem::directory_iterator(modelDir, ec)) {
            if (!entry.is_regular_file(ec)) {
                continue;
            }
            std::string lowerName = entry.path().filename().string();
            std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            std::string normalizedPath = entry.path().string();
            std::replace(normalizedPath.begin(), normalizedPath.end(), '\\', '/');
            cachedDirFiles.push_back({std::move(lowerName), std::move(normalizedPath)});
        }
    };

    static constexpr std::array<aiTextureType, 4> kColorTextureTypes = {aiTextureType_BASE_COLOR, aiTextureType_DIFFUSE,
                                                                        aiTextureType_UNKNOWN, aiTextureType_EMISSIVE};
    static constexpr std::array<aiTextureType, 3> kNormalTextureTypes = {aiTextureType_NORMALS, aiTextureType_HEIGHT,
                                                                         aiTextureType_NORMAL_CAMERA};

    for (uint32_t i = 0; i < scene->mNumMaterials; ++i) {
        const aiMaterial* m = scene->mMaterials[i];
        ObjMaterial out{};

        out.textureFilePath = "";
        out.color = {1.0f, 1.0f, 1.0f, 1.0f};
        out.ambient = {0.0f, 0.0f, 0.0f};
        out.specular = {0.0f, 0.0f, 0.0f};
        out.roughness = 0.5f;
        out.metallic = 0.0f;
        out.alpha = 1.0f;
        out.enableLighting = true;
        out.lightingMode = 3;
        out.environmentCoefficient = 0.0f;
        out.uvTransform = Irufemi::Math::MakeAffineMatrix({1.0f, 1.0f, 1.0f}, Irufemi::Vector3{0, 0, 0}, {0, 0, 0});

        // 1. BaseColor / Diffuse テクスチャの探索 (あらゆるTextureTypeを網羅)
        for (auto tt : kColorTextureTypes) {
            if (m->GetTextureCount(tt) > 0) {
                aiString texPath;
                if (m->GetTexture(tt, 0, &texPath) == aiReturn_SUCCESS) {
                    std::string p = texPath.C_Str();
                    if (!p.empty() && p[0] != '*') {
                        std::filesystem::path texturePath = modelDir / p;
                        if (std::filesystem::exists(texturePath)) {
                            out.textureFilePath = texturePath.string();
                            std::replace(out.textureFilePath.begin(), out.textureFilePath.end(), '\\', '/');
                            break;
                        }
                    }
                }
            }
        }

        // 2. Normal Map の探索
        for (auto nt : kNormalTextureTypes) {
            if (m->GetTextureCount(nt) > 0) {
                aiString texPath;
                if (m->GetTexture(nt, 0, &texPath) == aiReturn_SUCCESS) {
                    std::string p = texPath.C_Str();
                    if (!p.empty() && p[0] != '*') {
                        std::filesystem::path texturePath = modelDir / p;
                        if (std::filesystem::exists(texturePath)) {
                            out.normalMapFilePath = texturePath.string();
                            std::replace(out.normalMapFilePath.begin(), out.normalMapFilePath.end(), '\\', '/');
                            break;
                        }
                    }
                }
            }
        }

        // 3. ディレクトリ内の同名/PBRテクスチャの自動フォールバック検出 (Tripo /
        // Mixamo等でマテリアルリンクが外れていた場合の安全網)
        if (out.textureFilePath.empty()) {
            ensureDirFilesScanned();
            for (const auto& entry : cachedDirFiles) {
                if (entry.lowerName.find("basecolor") != std::string::npos ||
                    entry.lowerName.find("base_color") != std::string::npos ||
                    entry.lowerName.find("diffuse") != std::string::npos ||
                    entry.lowerName.find("albedo") != std::string::npos) {
                    out.textureFilePath = entry.normalizedPath;
                    break;
                }
            }
        }
        if (out.normalMapFilePath.empty()) {
            ensureDirFilesScanned();
            for (const auto& entry : cachedDirFiles) {
                if (entry.lowerName.find("normal") != std::string::npos ||
                    entry.lowerName.find("norm") != std::string::npos) {
                    out.normalMapFilePath = entry.normalizedPath;
                    break;
                }
            }
        }

        // 4. マテリアル色・光沢（ラフネス換算）・不透明度などのスカラー属性を抽出する
        aiColor4D baseColor;
        if (m->Get(AI_MATKEY_BASE_COLOR, baseColor) == aiReturn_SUCCESS) {
            out.color.x = baseColor.r;
            out.color.y = baseColor.g;
            out.color.z = baseColor.b;
            out.color.w = baseColor.a;
        } else {
            aiColor3D kd;
            if (m->Get(AI_MATKEY_COLOR_DIFFUSE, kd) == aiReturn_SUCCESS) {
                out.color.x = kd.r;
                out.color.y = kd.g;
                out.color.z = kd.b;
                out.color.w = 1.0f;
            }
        }
        aiColor3D ka;
        if (m->Get(AI_MATKEY_COLOR_AMBIENT, ka) == aiReturn_SUCCESS) {
            out.ambient.x = ka.r;
            out.ambient.y = ka.g;
            out.ambient.z = ka.b;
        }
        aiColor3D ks;
        if (m->Get(AI_MATKEY_COLOR_SPECULAR, ks) == aiReturn_SUCCESS) {
            out.specular.x = ks.r;
            out.specular.y = ks.g;
            out.specular.z = ks.b;
        }
        float shininess = 0.0f;
        if (m->Get(AI_MATKEY_SHININESS, shininess) == aiReturn_SUCCESS) {
            out.roughness = std::clamp(std::sqrt(2.0f / (shininess + 2.0f)), 0.0f, 1.0f);
        }
        float opacity = 1.0f;
        if (m->Get(AI_MATKEY_OPACITY, opacity) == aiReturn_SUCCESS) {
            out.alpha = opacity;
            out.color.w = opacity;
        }

        convertedMaterials[i] = out;
    }

    // 各サブメッシュの頂点・インデックスおよびスキニング用ボーンウェイトを変換する
    uint32_t vertexOffset = 0;
    for (uint32_t meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
        aiMesh* mesh = scene->mMeshes[meshIndex];
        ObjMesh outMesh;

        if (mesh->mMaterialIndex < convertedMaterials.size()) {
            outMesh.material = convertedMaterials[mesh->mMaterialIndex];
        }

        outMesh.vertices.resize(mesh->mNumVertices);
        for (uint32_t i = 0; i < mesh->mNumVertices; ++i) {
            const aiVector3D& p = mesh->mVertices[i];
            const aiVector3D& n = mesh->HasNormals() ? mesh->mNormals[i] : aiVector3D(0, 1, 0);
            const aiVector3D& t = mesh->HasTextureCoords(0) ? mesh->mTextureCoords[0][i] : aiVector3D(0.5f, 0.5f, 0);

            VertexData& v = outMesh.vertices[i];
            v.position = {p.x, p.y, p.z, 1.0f};
            v.normal = {n.x, n.y, n.z};
            v.texcoord = {t.x, t.y};
        }

        for (uint32_t faceIndex = 0; faceIndex < mesh->mNumFaces; ++faceIndex) {
            const aiFace& face = mesh->mFaces[faceIndex];
            if (face.mNumIndices != 3) {
                IRUFEMI_WARNING(false, "ModelImporter: Non-triangle face encountered and skipped.");
                continue;
            }
            outMesh.indices.push_back(face.mIndices[0]);
            outMesh.indices.push_back(face.mIndices[1]);
            outMesh.indices.push_back(face.mIndices[2]);
        }

        // ボーンのオフセット行列から逆バインドポーズ行列を構築し、全体頂点オフセット込みでウェイトを登録する
        for (uint32_t boneIndex = 0; boneIndex < mesh->mNumBones; ++boneIndex) {
            aiBone* bone = mesh->mBones[boneIndex];
            std::string jointName = bone->mName.C_Str();
            JointWeightData& jointWeightData = objModel.skinClusterData[jointName];

            aiMatrix4x4 bindPoseMatrixAssimp = bone->mOffsetMatrix.Inverse();
            aiVector3D scale, translate;
            aiQuaternion rotate;
            bindPoseMatrixAssimp.Decompose(scale, rotate, translate);
            Irufemi::Matrix4x4 bindPoseMatrix =
                Irufemi::Math::MakeAffineMatrix({scale.x, scale.y, scale.z}, {rotate.x, rotate.y, rotate.z, rotate.w},
                                                {translate.x, translate.y, translate.z});
            jointWeightData.inverseBindPoseMatrix = Irufemi::Math::Inverse(bindPoseMatrix);

            for (uint32_t weightIndex = 0; weightIndex < bone->mNumWeights; ++weightIndex) {
                jointWeightData.vertexWeights.push_back(
                    {bone->mWeights[weightIndex].mWeight, bone->mWeights[weightIndex].mVertexId + vertexOffset});
            }
        }

        objModel.meshes.push_back(std::move(outMesh));
        vertexOffset += mesh->mNumVertices;
    }

    // シーン階層の構築とメッシュへのノード名紐付け、および境界球の算出を行う
    ProcessNode(scene->mRootNode, scene, objModel.meshes);

    objModel.rootNode = ReadNode(scene->mRootNode);

    CalculateBoundingSphere(objModel);

    return objModel;
}

} // namespace Irufemi
