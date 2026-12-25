#include "Resource/Model/AnimationImporter.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include "Core/Utility/ErrorUtility.h"
#include <filesystem>
#include "Resource/Model/AssimpMutex.h"
#include "Resource/Model/AssimpIOSystem.h"
#include "Core/Utility/Log.h"
#include <iostream>
#include <memory>

namespace Irufemi {

Animation AnimationImporter::Import(const std::string& fullPath) {
    Animation animation;
    std::error_code ec;
    if (!std::filesystem::exists(fullPath, ec) || ec) {
        Log::OutPutLog(std::cerr, "[AnimationImporter] Error: File does not exist: " + fullPath + "\n");
        return {};
    }

    std::lock_guard<std::mutex> lock(Irufemi::AssimpMutex::Get());
    Assimp::Importer importer;
    // Assimp::Importer が IOHandler の所有権を引き取り内部解放する仕様のため release() で移譲
    importer.SetIOHandler(std::make_unique<AssimpIOSystem>().release());
    const aiScene* scene = importer.ReadFile(fullPath.c_str(), aiProcess_MakeLeftHanded);
    if (!scene || scene->mNumAnimations == 0) {
        std::string err = importer.GetErrorString();
        Log::OutPutLog(std::cerr, "[AnimationImporter] Error: Failed to import animation from '" + fullPath +
                                      "'. Assimp: " + (err.empty() ? "No animations found in scene" : err) + "\n");
        return {};
    }
    aiAnimation* animationAssimp = scene->mAnimations[0];
    double ticksPerSecond = (animationAssimp->mTicksPerSecond > 0.0) ? animationAssimp->mTicksPerSecond : 1.0;
    animation.duration = float(animationAssimp->mDuration / ticksPerSecond);

    for (uint32_t channelIndex = 0; channelIndex < animationAssimp->mNumChannels; ++channelIndex) {
        aiNodeAnim* nodeAnimationAssimp = animationAssimp->mChannels[channelIndex];
        NodeAnimation& nodeAnimation = animation.nodeAnimations[nodeAnimationAssimp->mNodeName.C_Str()];

        nodeAnimation.translate.keyframes.reserve(nodeAnimationAssimp->mNumPositionKeys);
        for (uint32_t keyIndex = 0; keyIndex < nodeAnimationAssimp->mNumPositionKeys; ++keyIndex) {
            aiVectorKey& keyAssimp = nodeAnimationAssimp->mPositionKeys[keyIndex];
            Keyframe<Irufemi::Vector3> keyframe;
            keyframe.time = float(keyAssimp.mTime / ticksPerSecond);
            keyframe.value = {keyAssimp.mValue.x, keyAssimp.mValue.y, keyAssimp.mValue.z};
            nodeAnimation.translate.keyframes.push_back(keyframe);
        }

        nodeAnimation.rotate.keyframes.reserve(nodeAnimationAssimp->mNumRotationKeys);
        for (uint32_t keyIndex = 0; keyIndex < nodeAnimationAssimp->mNumRotationKeys; ++keyIndex) {
            aiQuatKey& keyAssimp = nodeAnimationAssimp->mRotationKeys[keyIndex];
            Keyframe<Irufemi::Quaternion> keyframe;
            keyframe.time = float(keyAssimp.mTime / ticksPerSecond);
            aiQuaternion& q = keyAssimp.mValue;
            keyframe.value = {q.x, q.y, q.z, q.w};
            nodeAnimation.rotate.keyframes.push_back(keyframe);
        }

        nodeAnimation.scale.keyframes.reserve(nodeAnimationAssimp->mNumScalingKeys);
        for (uint32_t keyIndex = 0; keyIndex < nodeAnimationAssimp->mNumScalingKeys; ++keyIndex) {
            aiVectorKey& keyAssimp = nodeAnimationAssimp->mScalingKeys[keyIndex];
            Keyframe<Irufemi::Vector3> keyframe;
            keyframe.time = float(keyAssimp.mTime / ticksPerSecond);
            keyframe.value = {keyAssimp.mValue.x, keyAssimp.mValue.y, keyAssimp.mValue.z};
            nodeAnimation.scale.keyframes.push_back(keyframe);
        }
    }
    return animation;
}

} // namespace Irufemi
