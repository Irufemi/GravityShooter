#pragma once
#include <string>
#include "Resource/Model/Data/ObjModel.h"

namespace Irufemi {

/**
 * @class ModelImporter
 * @brief Assimp を用いて外部3Dモデルファイル（glTF/OBJ/FBX等）をエンジン内部形式へ読み込むインポータ
 */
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
