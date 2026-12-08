#include "Resource/Model/Data/BoneMask.h"
#include "Resource/Model/Data/SkeletonData.h"
#include <vector>

namespace Irufemi {

BoneMask BoneMask::CreateBranchMask(const SkeletonData& skeleton, const std::string& branchRootBoneName, float weight) {
    BoneMask mask(skeleton.joints.size(), 0.0f);
    auto it = skeleton.jointMap.find(branchRootBoneName);
    if (it == skeleton.jointMap.end()) {
        return mask;
    }

    int32_t rootIndex = it->second;
    std::vector<int32_t> stack;
    stack.reserve(skeleton.joints.size());
    stack.push_back(rootIndex);

    while (!stack.empty()) {
        int32_t currIndex = stack.back();
        stack.pop_back();

        if (currIndex >= 0 && static_cast<size_t>(currIndex) < mask.boneWeights.size()) {
            mask.boneWeights[currIndex] = weight;
            const auto& joint = skeleton.joints[currIndex];
            for (int32_t childIndex : joint.children) {
                stack.push_back(childIndex);
            }
        }
    }

    return mask;
}

} // namespace Irufemi
