#pragma once
#include <string>
#include "Resource/Model/Data/Animation.h"

namespace Irufemi {

/**
 * @class AnimationImporter
 * @brief Assimp を用いて外部モデルファイル（glTF/FBX等）からアニメーションデータを読み込むインポータ
 */
class AnimationImporter {
public:
    /**
     * @brief Assimpを用いてアニメーションファイル(.gltf)を読み込む
     * @param[in] fullPath アニメーションファイルのパス
     * @return 解析済みのAnimation
     */
    static Animation Import(const std::string& fullPath);
};

} // namespace Irufemi
