# 02_09. 警告ゼロ (Zero Warnings)

## 1. 課題内容
- 個人就職作品のプロジェクトについて、CG2 `[00_02_資料_警告を放置しないようにしよう]` に沿って以下の状態にすること：
  1. **警告レベルを 3 以上**（`Level3` または `Level4`）に設定する。
  2. **コンパイラ警告・リンカ警告をすべて修正** する。
  3. **「警告をエラーとして扱う」** 設定（コンパイラ `<TreatWarningAsError>true</TreatWarningAsError>`、および必要に応じてリンカ `<TreatLinkerWarningAsErrors>true</TreatLinkerWarningAsErrors>`）を有効にする。
  4. **ソリューションのリビルド（Rebuild）時に 0 warning** を達成する。

## 2. 補足・特記事項
- IntelliSense のみで検出される警告は無視してよい。
- 外部 `.lib` が提供されており修正不可能なリンカ警告（例: `LNK4099` PDB不在等）については、リンカ警告抑制（`/IGNORE:xxxx`）を設定して対応する。
- 通常ビルドでは変更のない `.cpp` やプロジェクトがスキップされるため、**必ずリビルド（Rebuild）で全ファイルの警告が0件であることを確認する**。
