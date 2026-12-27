#pragma once
#include <string>
#include "Resource/Model/Data/Animation.h"

namespace Irufemi {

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
