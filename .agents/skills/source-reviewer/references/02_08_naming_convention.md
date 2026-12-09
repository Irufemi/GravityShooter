# 02_08. 命名規則 (Naming Conventions)

## 1. 課題内容
- **個人就職作品のプロジェクトについて、統一の命名規則が守られた状態にせよ。**
- 参照例:
  - Google C++ スタイルガイド（日本語全訳）の命名規則セグメント
  - WebKit Code Style Guidelines の Names セグメント
  - Blink C++ Style Guides の Naming セグメント
  - **日本工学院ゲームクリエイター科「教材テキスト用C++命名規則.pdf」**

---

## 2. 教材テキスト用C++命名規則（標準基準）

| 対象 | 規則 | 例 | 備考 |
| :--- | :--- | :--- | :--- |
| **ファイル名・フォルダ名** | `PascalCase` (UpperCamelCase) | `LikeThis.h` / `LikeThis.cpp` | `.h` と `.cpp` |
| **クラス・構造体・enum** | `PascalCase` (UpperCamelCase) | `class LikeThis` / `struct LikeThis` | `enum class` を推奨 |
| **関数** | `PascalCase` (UpperCamelCase) | `void LikeThis();` | |
| **クラスのメンバ変数** | `lowerCamel` + `_` | `int32_t likeThis_;` | `m_` プレフィックスとの混在厳禁 |
| **関数引数・ローカル変数・構造体のメンバ変数** | `lowerCamel` | `int32_t likeThis;` | 構造体メンバには末尾 `_` を付けない |
| **static変数** | `s` + `CamelCase` | `static int32_t sLikeThis;` | `s_` 等との混在に注意 |
| **グローバル変数（基本使わない）** | `g` + `CamelCase` | `int32_t gLikeThis;` | 原則使用しない |
| **定数・列挙子** | `k` + `CamelCase` | `static constexpr int32_t kLikeThis = 10;` / `enum class Sample { kLikeThis };` | `UPPER_SNAKE_CASE` との混在に注意 |
| **namespace** | `camelCase`（またはプロジェクト統一規約） | `namespace Irufemi {}` | プロジェクト内で一貫させること |
| **Brace `{`** | K&Rスタイル（行末） | `if (...) {` / `void LikeThis() {` | `.clang-format` と整合 |

---

## 3. 軽めのコーディングガイドライン（資料 p.3）

1. **includeガード**: `#pragma once` を使用する。
2. **`int` を利用しない**:
   - 基本的にビット幅が明示された `int32_t` / `uint32_t` / `int16_t` 等、または `size_t` / `ssize_t` を利用する。
   - シリアライズ対象は必ず固定幅整数型を指定。
3. **クラスと構造体の明確な使い分け**:
   - **クラス (`class`)**: `public` なメンバ変数を作らない（カプセル化を徹底）。
   - **構造体 (`struct`)**: `public` 以外のメンバ変数を作らない（POD/データコンテナ用途）。

---

## 4. ソースレビュー時の主なチェック観点（揺れ・アンチパターン検出）

1. **メンバ変数の命名揺れ**:
   - `m_foo`（`m_` プレフィックス）や `snake_case_`、末尾 `_` 抜けが `lowerCamel_` と混在していないか。
2. **static 変数 / グローバル変数の命名揺れ**:
   - `s_foo` と `sFoo`、`g_foo` と `gFoo` が混在していないか。
3. **定数の命名揺れ**:
   - `kMaxCount` と `MAX_COUNT`（UPPER_SNAKE_CASE）が混在していないか。
4. **ファイル名・フォルダ名の命名揺れ**:
   - `inGame`, `title`, `stageSelect`, `components`, `scene` のような `lowerCamel` / 小文字フォルダ名や、`snake_case.h` 等のファイル名が混在していないか。
5. **生 `int` の残存**:
   - `int` 型をそのまま使用している箇所（`int32_t` / `size_t` への統一対象）。
6. **`class` の `public` メンバ変数 / `struct` の `private` メンバ変数**。
