#pragma once
#include <string>
#include "Resource/Model/Data/ObjModel.h"

namespace Irufemi {

class ModelImporter {
public:
    /**
     * @brief Assimpを用いて汎用モデルファイル(.obj, .gltf)を読み込む
     * @param[in] fullPath モデルファイルのパス
     * @return 解析済みのObjModel
     */
    static ObjModel Import(const std::string& fullPath);
};

} // namespace Irufemi
