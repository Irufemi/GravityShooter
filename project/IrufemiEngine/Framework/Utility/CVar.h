#pragma once
#include <string>
#include <cstdint>
#include <variant>
#include <unordered_map>
#include <functional>
#include <memory>
#include <type_traits>

#include "Core/Utility/Synchronized.h"

namespace Irufemi {

// ---------------------------------------------------------
// CVar (Console Variable) Data Structure
// ---------------------------------------------------------
struct CVar {
    enum class Type { Int, Float, Bool, String };

    std::string name;
    std::string description;
    Type type;

    std::variant<int32_t, float, bool, std::string> value;
    std::variant<int32_t, float, bool, std::string> defaultValue;

    // Optional callback when value changes
    std::function<void()> onChangeCallback;

    CVar() = default;
};

// ---------------------------------------------------------
// CVarSystem (Static Registry)
// ---------------------------------------------------------
class CVarSystem {
public:
    using RegistryType = std::unordered_map<std::string, std::unique_ptr<CVar>>;

    /// @brief 各型（Int / Float / Bool / String）の CVar を既定値・説明文付きで登録する
    static void RegisterInt(const std::string& name, int32_t defaultValue, const std::string& description);
    static void RegisterFloat(const std::string& name, float defaultValue, const std::string& description);
    static void RegisterBool(const std::string& name, bool defaultValue, const std::string& description);
    static void RegisterString(const std::string& name, const std::string& defaultValue,
                               const std::string& description);

    /// @brief 指定名の CVar 値を各型（Int / Float / Bool / String）で取得する
    static int32_t GetInt(const std::string& name);
    static float GetFloat(const std::string& name);
    static bool GetBool(const std::string& name);
    static std::string GetString(const std::string& name);

    /// @brief 指定名の CVar 値を各型（Int / Float / Bool / String）で更新する
    static void SetInt(const std::string& name, int32_t value);
    static void SetFloat(const std::string& name, float value);
    static void SetBool(const std::string& name, bool value);
    static void SetString(const std::string& name, const std::string& value);

    /// @brief 指定名の CVar 値変更時に呼び出されるコールバックを登録する
    /// @param[in] name CVar 名
    /// @param[in] callback 値変更時コールバック
    static void SetOnChangeCallback(const std::string& name, std::function<void()> callback);

    /// @brief CVar 設定をファイルから読み込み／ファイルへ保存する
    /// @param[in] filepath 読み書き対象のファイルパス
    static void Load(const std::string& filepath);
    static void Save(const std::string& filepath);

    /// @brief スレッドセーフな内部 CVar レジストリへの参照を取得する
    /// @return Synchronized で保護されたレジストリ参照
    static Synchronized<RegistryType>& GetSynchronizedRegistry();

    /**
     * @brief 登録されている全CVarを排他ロック下で安全に走査します（DebugUI用など）
     * @tparam Func 呼び出し可能オブジェクト型 (void(const std::string&, const CVar&))
     * @param func 各CVarを受け取る関数またはラムダ式
     */
    template <typename Func> static void ForEachCVar(Func&& func) {
        GetSynchronizedRegistry().WithRead([&](const RegistryType& reg) {
            for (const auto& [name, cvar] : reg) {
                if (cvar) {
                    func(name, *cvar);
                }
            }
        });
    }

    /**
     * @brief 指定した名前のCVarが登録されているかをスレッドセーフに判定します
     * @param[in] name CVar名
     * @return 登録されている場合は true
     */
    static bool HasCVar(const std::string& name);
};

// ---------------------------------------------------------
// スレッドセーフ CVar アクセサ
// ---------------------------------------------------------
template <typename T> class AutoCVarRef {
public:
    explicit AutoCVarRef(const std::string& name) : name_(name) {}

    /// @brief 紐づく CVar の現在値を取得する（未登録または型不一致時はフォールバック値を返す）
    T Get() const {
        return Get(T{});
    }

    T Get(T fallback) const {
        return CVarSystem::GetSynchronizedRegistry().WithRead([&](const CVarSystem::RegistryType& reg) -> T {
            auto it = reg.find(name_);
            if (it != reg.end() && it->second && std::holds_alternative<T>(it->second->value)) {
                return std::get<T>(it->second->value);
            }
            return fallback;
        });
    }

    /// @brief 紐づく CVar の値をスレッドセーフに更新し、変更コールバックを発火する
    /// @param[in] value 設定する値
    void Set(const T& value) {
        std::function<void()> callbackToInvoke;
        CVarSystem::GetSynchronizedRegistry().WithWrite([&](CVarSystem::RegistryType& reg) {
            auto it = reg.find(name_);
            if (it != reg.end() && it->second && std::holds_alternative<T>(it->second->value)) {
                it->second->value = value;
                callbackToInvoke = it->second->onChangeCallback;
            }
        });
        if (callbackToInvoke) {
            callbackToInvoke();
        }
    }

private:
    std::string name_;
};

using AutoCVarInt = AutoCVarRef<int32_t>;
using AutoCVarFloat = AutoCVarRef<float>;
using AutoCVarBool = AutoCVarRef<bool>;
using AutoCVarString = AutoCVarRef<std::string>;

} // namespace Irufemi

// ---------------------------------------------------------
// Macros for Global Registration in cpp files
// ---------------------------------------------------------
// (Meyers Singleton initialization pattern equivalent for macros is just direct struct instantiation,
// but we will put these macros ONLY in EngineCVars.cpp, so static order within that file is top-down).
// Wait, to allow any variable name characters, we can sanitize or just use __LINE__ token pasting.

#define CONCAT_IMPL(x, y) x##y
#define MACRO_CONCAT(x, y) CONCAT_IMPL(x, y)

#define DEFINE_CVAR_INT(name, defaultValue, description)                                                               \
    namespace {                                                                                                        \
    struct MACRO_CONCAT(CVarReg_, __LINE__) {                                                                          \
        MACRO_CONCAT(CVarReg_, __LINE__)() {                                                                           \
            Irufemi::CVarSystem::RegisterInt(name, defaultValue, description);                                         \
        }                                                                                                              \
    } MACRO_CONCAT(cvarInst_, __LINE__);                                                                               \
    }

#define DEFINE_CVAR_FLOAT(name, defaultValue, description)                                                             \
    namespace {                                                                                                        \
    struct MACRO_CONCAT(CVarReg_, __LINE__) {                                                                          \
        MACRO_CONCAT(CVarReg_, __LINE__)() {                                                                           \
            Irufemi::CVarSystem::RegisterFloat(name, defaultValue, description);                                       \
        }                                                                                                              \
    } MACRO_CONCAT(cvarInst_, __LINE__);                                                                               \
    }

#define DEFINE_CVAR_BOOL(name, defaultValue, description)                                                              \
    namespace {                                                                                                        \
    struct MACRO_CONCAT(CVarReg_, __LINE__) {                                                                          \
        MACRO_CONCAT(CVarReg_, __LINE__)() {                                                                           \
            Irufemi::CVarSystem::RegisterBool(name, defaultValue, description);                                        \
        }                                                                                                              \
    } MACRO_CONCAT(cvarInst_, __LINE__);                                                                               \
    }

#define DEFINE_CVAR_STRING(name, defaultValue, description)                                                            \
    namespace {                                                                                                        \
    struct MACRO_CONCAT(CVarReg_, __LINE__) {                                                                          \
        MACRO_CONCAT(CVarReg_, __LINE__)() {                                                                           \
            Irufemi::CVarSystem::RegisterString(name, defaultValue, description);                                      \
        }                                                                                                              \
    } MACRO_CONCAT(cvarInst_, __LINE__);                                                                               \
    }
