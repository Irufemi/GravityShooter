#pragma once

/**
 * @file pch.h
 * @brief IrufemiEngine プリコンパイル済みヘッダー（Forced-Include 用）
 * @details 変更頻度が極めて低い標準ライブラリ・OS/DirectX・外部ライブラリのみを含める。
 */

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

// C++ 標準ライブラリ
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

// Windows / DirectX 12
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>

// 外部ライブラリ
#include <nlohmann/json.hpp>
#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif
