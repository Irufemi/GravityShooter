# Gravity Shooter / Irufemi Engine

[![GitHub Pages Docs](https://img.shields.io/badge/Docs-GitHub%20Pages-2ea44f?logo=github&style=flat)](https://irufemi.github.io/GravityShooter/)
[![DebugBuild](https://github.com/Irufemi/GravityShooter/actions/workflows/DebugBuild.yml/badge.svg?branch=master)](https://github.com/Irufemi/GravityShooter/actions/workflows/DebugBuild.yml)
[![ReleaseBuild](https://github.com/Irufemi/GravityShooter/actions/workflows/ReleaseBuild.yml/badge.svg?branch=master)](https://github.com/Irufemi/GravityShooter/actions/workflows/ReleaseBuild.yml)
[![DevelopmentBuild](https://github.com/Irufemi/GravityShooter/actions/workflows/DevelopmentBuild.yml/badge.svg?branch=master)](https://github.com/Irufemi/GravityShooter/actions/workflows/DevelopmentBuild.yml)
[![EditorBuild](https://github.com/Irufemi/GravityShooter/actions/workflows/EditorBuild.yml/badge.svg?branch=master)](https://github.com/Irufemi/GravityShooter/actions/workflows/EditorBuild.yml)
[![CheckUnwantedFiles](https://github.com/Irufemi/GravityShooter/actions/workflows/CheckUnwantedFiles.yml/badge.svg?branch=master)](https://github.com/Irufemi/GravityShooter/actions/workflows/CheckUnwantedFiles.yml)

> 📖 **[【公式公開中】オンラインAPIドキュメント＆開発マニュアル (GitHub Pages)](https://irufemi.github.io/GravityShooter/)**

**― 自作 DirectX 12 エンジンで追求する「重力表現」と、それを 60FPS で支える描画・メモリ基盤 ―**

C++20 と DirectX 12 を用いてスクラッチから構築した、**GPU-Driven Rendering** および **Data-Oriented Design** 指向の自作3Dゲームエンジン **`Irufemi Engine`** と、その上で制作した3D奥スクロール・重力レールシューティング **`Gravity Shooter`** のリポジトリです。

---

<p align="center">
  <img src="docs/images/gameplay_hero.gif" alt="Gravity Shooter Gameplay Hero" width="850px" />
  <br>
  <em>▲ コアゲームループ：重力波によるガレキ吸引 ➔ 2段Halo旋回シールド展開 ➔ マルチロックオン一斉射出 ➔ ボクセル破砕演出</em>
</p>

---

## 👤 制作者プロフィール & ポートフォリオ資料

* **制作者**: 末廣 航一（日本工学院専門学校 ゲームクリエイター科4年制 プログラマーコース / 2028年卒業予定）
* **担当箇所**: プログラム全般（自作 DirectX 12 エンジン `IrufemiEngine`、レンダリング基盤、ゲームロジック、内製エディタ `IrufemiEditor`、計測・ベンチマークツール）
  * ※効果音・BGMおよび一部3Dモデル・UI素材はフリー素材・AI生成素材を使用しています。
* **累計制作経験**: 個人制作 4作品（本作含む）、チーム制作 10作品 / 計14作品

### 🎨 技術資料・ポートフォリオ (PDF / Web)
本エンジンおよび『Gravity Shooter』の設計思想・実装詳細・定量検証データをまとめた資料を公開しています。

* **📄 [末廣航一_ポートフォリオ (PDF)](docs/Portfolio_Koichi_Suehiro.pdf)** — プロフィール、就職作品・チーム制作・過去作品紹介
* **📄 [末廣航一_プログラム説明書 (PDF)](docs/ProgramSpec_Koichi_Suehiro.pdf)** — 重力表現の4本柱と DirectX 12 基盤の定量検証・トレードオフ解説
* **🌐 [公式オンラインAPIリファレンス＆マニュアル (GitHub Pages)](https://irufemi.github.io/GravityShooter/)**

---

## 💡 開発の原点と戦略的スコープ判断

* **原点：『GRAVITY DAZE』の重力を自作エンジンで再構築する**  
  高校時代にプレイした『GRAVITY DAZE』の「周囲の物を重力で引き寄せて叩きつける操作感」と「目に見えない重力が空間を歪める視覚表現」に魅了され、自作 DirectX 12 エンジン上で自分なりの重力表現を形にすることを本作の起点としました。
* **戦略的なスコープ判断**  
  自由移動型オープンワールドをそのまま目指すと制作範囲が拡散するため、移動軸を **3Dレールシューティング** へ意図的に絞り込みました。これにより、開発リソースを **「① 自分なりの重力表現」** と **「② 60FPS で支える自作 DirectX 12 基盤」** の2大テーマへ一点集中しています。

---

## ⚡ クイックスタート（ワンクリックでビルド ＆ 起動）

本リポジトリはリポジトリの健全性および技術審査規約（バイナリ配布制限・アンチパターン回避）に基づき、**コンパイル済み実行ファイル（`.exe`）やビルド中間生成物はコミットしていません**。

リポジトリ直下のバッチファイルをダブルクリックするだけで、MSBuildによる依存関係解決・NuGetパッケージ自動復元・シェーダー事前コンパイルが走り、即座にビルド・配置・起動します。

| バッチファイル | 動作内容 |
| :--- | :--- |
| **`BuildAndRun.bat`** | **ゲーム本編（Release構成）** を最適化ビルドして即座に起動 |
| **`Run_Benchmark.bat`** | **10,000オブジェクト負荷検証 ＆ 外部テレメトリ監視 (`TelemetryMonitor`)** をワンクリック連動起動 |
| **`Launch_Telemetry.bat`** | **C# WPF 外部パフォーマンス監視ツール** をビルド・起動し、リアルタイムメトリクスを表示 |
| **`PackageForSubmission.bat`** | 審査提出用パッケージ（製品版・**自作エディタ版**・ソースコード）をワンクリック自動生成 |

> ※ **隔離ベンチマーク自動再現（CLI）**: 本番 `GameScene` に `if` 分岐を混ぜない隔離環境 `BenchmarkScene` で、決定論的（固定カメラ・固定シード `42`・Warmup 60f → 本計測 300f）な CSV/Markdown レポートを出力できます。  
> ```bat
> Application_solo.exe --benchmark --benchmark-uncapped --benchmark-exit
> ```
> ※ **ビルド環境**: Visual Studio 2026（または MSBuild がインストールされた Windows 環境）。Visual Studio を手動で開くことなく、バッチ単体で完全自動ビルドが可能です。  
> ※ **自作エディタの動作確認**: `PackageForSubmission.bat` でエディタ体験パッケージを一括生成するか、Visual Studio で `Editor` 構成を選択してビルド可能です。

---

## 🎯 コアゲームプレイ & 「自分なりの重力表現」4本柱

『Gravity Shooter』は、空間に漂う大量の瓦礫（ガレキ）を重力波で引き寄せ、攻防一体のシールドや高速弾丸として撃ち出す奥スクロール型の重力アクション・レールシューターです。

### 🔄 最小ゲームループの確立 (Core Loop)
```mermaid
graph LR
    A["🧲 ガレキ引き寄せ<br>(周囲の破片を自機周囲へ)"] --> B["🛡️ 2段Haloオービット展開<br>(旋回シールドで弾幕防御)"]
    B --> C["🎯 2D/3Dハイブリッド照準<br>(マルチロックオンで敵を捕捉)"]
    C --> D["💥 時間差一斉射出<br>(敵機体をボクセル粉砕・ドロップ)"]
    D --> A
    style A fill:#2b6cb0,color:#fff
    style B fill:#2c5282,color:#fff
    style C fill:#9b2c2c,color:#fff
    style D fill:#c53030,color:#fff
```

### 🌌 重力表現を支える4つの設計アプローチ
| 柱 | 課題と設計判断 | 実装の要点 |
| :--- | :--- | :--- |
| **1. 手触り**<br>ガレキ循環FSM | 汎用剛体物理は負荷が高く、秒速15mの高速移動中に接触反発で破綻する。厳密な剛体反発は割り切り、「思い通りに纏い、狙って撃ち出す手触り」を最優先。 | ・**5状態FSM＋疑似物理**（`Idle → Pulled → Orbiting → Thrown → Pool返却` ＋ ボスシールド強奪 `BossOrbiting`）と状態連動コリジョンマスク切替。<br>・自機相対の **2段階タイムド軌道**（`0.06s` 初動ため浮上 → `0.24s` 予約済みスロットへ急加速カーブ吸引、計 `0.30s` 確定着地）で未回収スタックとワープを防止。<br>・自機バンク傾きを遮断した水平基底の **2段Haloリング**（背面 `-Z` 扁平圧縮で視界保護・左右上下移動に Spring Lag 付与）。弾切れ時は前方18mに緊急1個生成。 |
| **2. 照準**<br>ハイブリッド選定 & 非同期遮蔽 | 2D距離のみでは遠方敵を誤吸着し、3D距離のみでは画面端を不自然に吸着する。壁裏への透過ロックオンも操作の納得感を損ねる。 | ・**重み付けスコア式** `score = sqrt(dist2DSq) * w2D + dist3D * w3D`（`w2D=1.0, w3D=10.0`）で照準近傍かつ手前の敵を最優先。<br>・`Environment` レイヤー限定の遮蔽レイを採用し、**初回検出は同期 Raycast、追尾中は `0.1s` 間隔の非同期 Raycast（`ThreadPool`）** で負荷分散。<br>・ターゲット破棄後の UAF 不具合を `std::weak_ptr<GameObject>` 化と `std::unique_ptr<std::future>` 管理で根本解決。 |
| **3. 視覚化**<br>空間屈折 & 描画レイヤー分離 | 暗い背景では歪みが見えず、全画面歪みは視認性を破綻させる。さらに一括ポストプロセスや内部解像度アップスケールは照準・文字を歪ませぼかす。 | ・**スペクトルフリンジ**：変位 `disp` の勾配符号に応じ、外側（`disp > 0`）に赤／内側（`disp < 0`）にシアンの分光光彩を加算。<br>・**2系統の3D局所屈折**：ガレキ回収（3Dビルボード Plane 上の2系統 Simplex ノイズ＋極座標スワール）とボス撃破（SM6.0 Bindless 背景直接参照クアッド）。内接円外は即バイパス／`discard`。<br>・**Pre-UI / ネイティブUI直接描画**：3D世界のみに歪み・DoF・Bloom を適用しアップスケール転送後、実機ネイティブ解像度のバックバッファへ直接スプライトと **64px MSDFフォント** を描画。自機は G-Buffer `EffectMask` で保護し、暗転は `PostUIPass`（Fade専用1パス）で分離。 |
| **4. 破壊感**<br>非水密・薄型メッシュ対応ボクセル破砕 | 羽や薄板装甲を持つ敵モデルで従来の3軸レイキャスト奇偶判定が失敗（生成数0個）し、未ロードテクスチャで整数ゼロ除算クラッシュが発生。 | ・**3段階フォールバック**：①3軸レイキャスト多数決（2/3以上）→ ②生成数0個時のみ各三角形重心 `(p0+p1+p2)/3` を配置し **21bit×3結合 `uint64_t` ハッシュ** で重複排除 → ③ポリゴン0個でも AABB 中心へ1個保証＋テクスチャ寸法の正数ガード。<br>・初回生成コストはバイナリキャッシュとロード中の非同期並列実行で吸収。 |

- 🔗 **関連コード原本**: [`DebrisComponent.cpp`](project/Application_solo/Environment/DebrisComponent.cpp) / [`GravityPlayerComponent.cpp`](project/Application_solo/Player/GravityPlayerComponent.cpp) / [`PlayerTargetingComponent.cpp`](project/Application_solo/Player/PlayerTargetingComponent.cpp) / [`GravityWarp.hlsli`](project/IrufemiEngine/EngineResources/shaders/GravityWarp.hlsli) / [`RefractionDistortion.PS.hlsl`](project/Application_solo/resources/shaders/RefractionDistortion.PS.hlsl) / [`ModelManager.cpp`](project/IrufemiEngine/Resource/Model/ModelManager.cpp)

---

### 👾 3大エネミーAIと駆け引き (Enemy AI Behaviors)
単に直進するだけの「動く的」を排し、自機の機動や速度ベクトルを認識して攻撃を仕掛ける3系統のAI行動ルーチンをC++ステートマシン・ストラテジーパターンで実装しています。

| 敵タイプ | AI行動アルゴリズム | プレイヤーとの駆け引き・演出 (Game Juice) |
| :--- | :--- | :--- |
| **通常砲台<br>(`StandardGunner`)** | レールスプライン上の局所直交基底（Frenet-Serret）を維持しながら編隊飛行し、自機座標へ向けて正確に射撃。 | ガレキシールドを展開して正面から弾幕を受け止めつつ、隙を見て撃破する基礎駆け引き。 |
| **未来予測スナイパー<br>(`PredictiveSniper`)** | 自機の移動速度ベクトルを計算し、弾速から逆算した「未来着弾予測地点」をロックオン。赤色シリンダーAOE予告線（Telegraph Laser）が高速パルス点滅。 | 予告線の射線軸から軸ずらしダッシュで回避するか、ガレキを前方に構えて直撃を防ぐ緊迫感のある駆け引き。 |
| **ダイブボマー<br>(`DiveBomber`)** | 接近ステートから突撃ステートへ遷移し、機体を急加速させながら自機へ体当たり自爆を敢行。突入直前の機体ロール旋回挙動を数学的に制御。 | 自爆前の高速接近中に素早くロックオンし、カウンターでガレキをぶつけて粉砕・自爆阻止する爽快感。 |

- 🔗 **関連コード原本**: [`RailShooterEnemyComponent.cpp`](project/Application_solo/RailMechanics/RailShooterEnemyComponent.cpp) / [`WaveManagerComponent.cpp`](project/Application_solo/Level/WaveManagerComponent.cpp)

---

## 🕹️ プレイ操作ガイド & キオスクモード (Controls & Kiosk Mode)

展示会（BitSummit / TGS）や審査試遊での快適性を最重視した入力・ウィンドウ制御を標準搭載しています。

### 基本操作 (Controls)
| アクション | キーボード & マウス | コントローラー (XInput) |
| :--- | :--- | :--- |
| **飛行移動** | `W` / `A` / `S` / `D` | 左スティック |
| **グラビティ・シフト (回避)** | `Shift` / `Space` | `X` |
| **照準 (Aim)** | マウス移動 | 右スティック |
| **ガレキ引き寄せ (Pull)** | `E` | `LT` / `LB` |
| **ロックオン (Lock-On)** | `マウス右クリック` | `RB` / `A` |
| **ガレキ投擲 / 射撃 (Fire)** | `マウス左クリック` / `Q` | `RT` |
| **ロックオン解除 (Clear Lock)** | `R` | `B` |
| **ポーズ (Pause)** | `ESC` | `Start / Menu` |
| **全画面切替 (Fullscreen)** | `F11` または `Alt + Enter` | - |

### 🔒 展示・審査向けキオスクモード & 安全な終了導線 (Fail-Safe Exit)
- **Windowsキー誤爆防止**: 激しい操作によるOSスタートメニューの飛び出しを防ぐため、ゲーム実行中はWindowsキーを低レベルフック（`WH_KEYBOARD_LL`）で安全に無効化しています（フォーカスが外れると自動復帰）。
- **3系統の脱出経路**: ①ポーズ画面（`ESC`）の **[QUIT]** ／ ②**`ESC` 2秒長押し**による安全強制シャットダウン（`PostQuitMessage(0)`） ／ ③OS標準の **`Alt + F4`**。

---

## 📊 60FPS を支える自作 DirectX 12 基盤と定量検証データ

本エンジンの中核技術について、**「課題」「設計判断と受け入れた制約」「実測定量データ」** の構成で解説します。

### <a id="desc-perf1"></a>🔹 1. 仮想エンティティ (Sparse Set) と完全 GPU 駆動カリング (`ExecuteIndirect`)
> **【要約】10,000体描画で CPU 負荷 -96.4%（約27.6倍高速化）。実ゲーム稼働下でも 60FPS 維持を実証**

- **【課題・選定理由】**
  ポインタベースの `GameObject`（OOP）ではメモリ断片化と描画呼び出し負荷で 60FPS を割り込む。また通常のインスタンシング（Batch）でも、毎フレームの行列計算・視錐台判定・`InstanceData`（約224B/体）の転送がCPUを圧迫する。
  そこで通常時は座標・姿勢のみを密配列（**Sparse Set**、削除 $O(1)$）で管理し、重力吸引・衝突時のみ `Promote()` で `ObjectPool` から実体化・不要時に `Demote()` で返却する **2層ライフサイクル管理** を構築。さらに GPU へは軽量な `TransformData`（80B/体）のみを転送し、行列生成・視錐台6平面球判定（1.1倍保守マージン）・`InterlockedAdd` による描画引数構築までを **`GPUCulling.CS.hlsl` と `ExecuteIndirect` で GPU 完結**させた（全バッチ Dispatch 後にグローバル UAV バリアを1回へ集約）。
- **【受け入れた現実の制約】**
  3フレームインフライト分の Upload/UAV/Command バッファによる VRAM 増加、1.1倍球マージンに伴う一定の過剰描画（急旋回時のチラつき防止を優先）、および `ModelBatch` 先頭1メッシュ限定を許容している。

#### 【定量検証①】隔離ベンチマーク 10,000体 3段階 A/B 比較
*計測条件: Intel Core i7-12650H / NVIDIA GeForce RTX 4060 Laptop GPU (VRAM 7,956 MB) / Release (`/O3`) / 内部 1280×720 / Uncapped / Warmup 60f → 本計測 300f / 固定シード 42*

| 実装段階 | 純粋 CPU Avg (ms) | CPU P99 (ms) | OOP 比削減率 | Avg FPS | 1% Low FPS |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **旧実装A：OOP 個別描画** | 20.95 ms | 30.66 ms | 基準 | 46.4 FPS | 31.9 FPS |
| **旧実装B：Batch + CPUカリング** | 1.45 ms | 1.92 ms | -93.1% | 155.3 FPS | 141.9 FPS |
| **現行実装：SparseSet + GPU駆動** | **0.76 ms** | **1.12 ms** | **-96.4%（約27.6倍）** | **152.83 FPS** | **139.53 FPS** |

> ※ 10,000体時は Compute カリングと 1.1 倍マージン過剰描画の代償で GPU 時間がわずかに `+0.10ms`（`6.42 → 6.52ms`）増え、全体が GPU バウンドへ移行したことも実測で確認しています。

#### 【定量検証②】現行実装（GPU駆動）のスケーリング ＆ 実ゲーム本編稼働
| ガレキ数（隔離ベンチマーク / Uncapped） | Avg FPS | 1% Low FPS | Frame Avg (ms) | CPU Avg (ms) | GPU Avg (ms) |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **実ゲーム標準（100 体）** | 654.32 | 217.87 | 1.53 | 0.49 | 0.22 |
| **中負荷（1,000 体）** | 622.11 | 214.54 | 1.61 | 0.20 | 0.90 |
| **高負荷（10,000 体）** | 152.83 | 139.53 | 6.54 | 0.76 | 6.52 |

- **実ゲーム本編（敵・重力演出・HUD 稼働下）での実証**: `Run_Benchmark.bat` から `TelemetryMonitor` の **[10,000 Debris]** ボタンを押すだけで **`VirtualEntities_Active: 10014` / `FPS: 60.01` / `CPU: 1.17ms` / `GPU: 3.32ms`** の安定動作を誰でも即座に追試可能。実ゲーム本編では視認性と敵弾把握を最優先し、`DebrisPalette.json` で数十〜100個規模の最適密度にデータ駆動制御しています。
- 🔗 **関連コード原本**: [`VirtualEntityManagerComponent.h`](project/IrufemiEngine/Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h) / [`DebrisManagerComponent.cpp`](project/Application_solo/Environment/DebrisManagerComponent.cpp) / [`GPUCulling.CS.hlsl`](project/IrufemiEngine/EngineResources/shaders/GPUCulling.CS.hlsl) / [`BenchmarkScene.cpp`](project/Application_solo/Scenes/Benchmark/BenchmarkScene.cpp)

> **💡 ハイブリッド通信設計（TelemetryMonitor）**:
> ```
> [TelemetryMonitor (WPF)] ──(UDP: 8888 高頻度メトリクス受信 / メインループ無負荷)──> [Game Engine]
>                          <──(TCP: 8889 到達保証コマンド送信 ＆ 実行ログ双方向返信)───> [Game Engine]
> ```
> インゲーム内でも **`F1` キー** で開発者コンソール（ImGui）を開閉し、`spawn_debris 10000` 等のコマンドを直接実行可能です。

<p align="center">
  <img src="docs/images/benchmark_10k_debris.png" alt="10,000 Debris Stress Test Benchmark" width="850px" />
  <br>
  <em>▲ 外部ツール連携：TelemetryMonitor（右）からのTCPリモート操作と、Release版ゲーム（左）による10,000オブジェクト 60FPS負荷検証</em>
</p>

<p align="center">
  <img src="docs/images/debug_console_f1.png" alt="In-Game Developer Console (F1)" width="850px" />
  <br>
  <em>▲ インゲーム開発者コンソール（F1キー）：ゲーム画面内で直接コマンド入力・デバッグ操作が可能なImGuiオーバーレイUI</em>
</p>

**【図解: Sparse Set と ObjectPool による2層ライフサイクル管理】**
```mermaid
graph TD
    subgraph Data-Oriented ["VirtualEntityManager (Sparse Set / 最大10,000枠)"]
        Dense["連続メモリ上の座標・姿勢密配列 (削除 O(1) / キャッシュヒット率: 極高)"]
    end
    subgraph Object-Oriented ["ObjectPool<GameObject> (遅延生成・世代付きHandle / 上限 100×4種=400実体)"]
        GO["実体化されたGameObject群 (2回目以降は確保コストゼロ)"]
    end
    Dense -->|"重力吸引・衝突時のみ Promote() で実体化"| GO
    GO -->|"投擲完了・画面外で Demote() 返却 / 枯渇時は最遠未干渉を強制降格"| Dense
    style Dense fill:#2b6cb0,stroke:#3182ce,stroke-width:2px,color:#fff
    style GO fill:#2d3748,stroke:#4a5568,stroke-width:1px,color:#a0aec0
```

---

### <a id="desc-memory"></a>🔹 2. 遅延生成 `ObjectPool`（世代付きHandle）× タイムスライス非同期ロード
> **【要約】一括事前確保によるロードフリーズから方針転換。遅延生成＋4.0ms分割初期化でロード中 60FPS 維持**

- **【失敗からの方針転換と技術選定】**
  1. **失敗**: 当初はインゲーム中の確保ゼロを狙い `300 × 4種 = 1,200体` を初期化時に一括生成＋ボクセル完了 `wait()` を実行した結果、シーン遷移で数秒フリーズしローディングが `25〜30 FPS` へ低下。
  2. **改善①（遅延生成＋4.0msタイムスライス）**: `ObjectPool` を `initialPrewarm = 0` のオンデマンド遅延生成へ転換し、`4.0ms` 予算のタイムスライス初期化（`StepPriming`）、ダミー実体化撤廃、Prefab キャッシュ維持を導入。
  3. **改善②（上限適正化と枯渇対策）**: 上限を50に絞ったところボス戦のシールド100個要求で枯渇したため、実測検証のうえ **`100 × 4種 = 400実体`（仮想 10,000枠）** へ適正化。上限枯渇時は最遠の未干渉実体を強制降格（`DemoteFarthestIdleDebris`）して枠を確保。
  4. **安全性と非同期基盤**: 生ポインタを排した **世代（Generation）付き Handle** と **遅延削除キュー（Pending Kill）** により、ダングリングポインタを構造的に防止。さらに `std::mutex` でスクラッチ実装した自作 **`ThreadPool`** により、テクスチャロード時の最大スパイクを **約4,100ms → 約51ms** に削減。

#### 【定量検証】ロード最適化の実測結果（SceneManager 区間計測）
| 対象 | Before | After | 対策 |
| :--- | :---: | :---: | :--- |
| **`EffectManagerComponent::Start()`** | 19.40 ms | **0.05 ms** | ダミー実体化撤廃 |
| **シーン再読込の Prefab 読込** | 毎回再読込 | **0.00 ms** | Prefab キャッシュ維持 |
| **ローディング中フレームレート** | 25〜30 FPS | **60 FPS** | 遅延生成 + 4.0ms 分割初期化 |

- 🔗 **関連コード原本**: [`ThreadPool.h`](project/IrufemiEngine/Core/System/ThreadPool.h) / [`ObjectPool.h`](project/IrufemiEngine/Core/Utility/ObjectPool.h)

```mermaid
graph LR
    subgraph ObjectPool ["ObjectPool メモリプール"]
        Slot0["Slot 0 (Gen: 1, Active)"]
        Slot1["Slot 1 (Gen: 2, Free, next: 2)"]
        Slot2["Slot 2 (Gen: 1, Free, next: -1)"]
    end
    User["ユーザーのHandle (Index: 1, Gen: 1)"] -.->|"古い世代でアクセス"| Slot1
    Slot1 -.->|"世代アンマッチで安全に弾く (nullptr返却)"| User
    style Slot0 fill:#2b6cb0,color:#fff
    style Slot1 fill:#c53030,color:#fff
    style Slot2 fill:#2d3748,color:#fff
```

---

### <a id="desc-rendergraph"></a>🔹 3. 宣言型 `RenderGraph`（メモリエイリアシング ＆ 動的パスカリング）
> **【要約】一時レンダーターゲット VRAM -50.00% 削減、ポストプロセス OFF 時 GPU 時間 -77.3% 削減**

- **【課題と3つの中核実装】**
  重力歪み・Bloom・DoF・輪郭抽出など十数パスが連携する環境では、DirectX 12 の手動 `ResourceBarrier` 管理が破綻しやすく、一時レンダーターゲットの個別確保が VRAM を圧迫する。
  1. **`PlacedResource`（512MBヒープ）貪欲エイリアシング**: 各パスの入出力宣言から一時リソースの生存期間を算出し、重複しないリソース同士を同一ヒープオフセットへ重ねて配置。
  2. **自動バリア ＆ `AliasingBarrier`**: 直前状態と要求状態の差分から最小限の `TransitionBarrier` を一括発行し、エイリアシング切替部へ D3D12 Simple Model 準拠の `AliasingBarrier`（`pResourceBefore = nullptr`）を自動挿入。
  3. **D3D12 バッファ自動ディケイ対策 ＆ 実バグ解決**: `ExecuteCommandLists` 境界で自動ディケイするバッファのみ追跡マップから消去。さらに `TransientResourceManager` に Last Known State を保持させてキャッシュ再利用時の DebugLayer エラーを解消し、破棄済みポインタへの `GetDesc()` アクセス違反を `isBuffer` キャッシュ付き `TrackedResource` 構造体へ改めて根絶。
- **【受け入れた制約と割り切り】**
  起動時に 512MB 専用 DEFAULT ヒープを常時確保する代わりにプレイ中の `CreateCommittedResource` ヒッチと断片化を排除。パス実行順は登録順の線形実行（DAGトポロジカルソート未導入）として毎フレームの構築 CPU コストと複雑度を抑えている。

#### 【定量検証③】RenderGraph メモリエイリアシング ＆ 動的パスカリング（Release / 1280×720 / 1,000体 / 300f平均）
| 検証項目 | Before（エイリアシングなし / PP ON） | After（エイリアシングあり / PP OFF） | 改善結果 |
| :--- | :---: | :---: | :---: |
| **一時レンダーターゲット VRAM（6枚）** | 22.50 MB | **11.25 MB** | **-50.00% 削減**（稼働時 Avg 247.99 FPS / 1% Low 182.74 FPS） |
| **動的パスカリング：実行パス数** | 19 パス | **11 パス** | **8 パス除外** |
| **動的パスカリング：TransitionBarrier** | 36 回 | **20 回** | **16 バリア削減** |
| **動的パスカリング：GPU 処理時間** | 3.96 ms (248 FPS) | **0.90 ms (613 FPS)** | **GPU -77.3% 削減**（一時リソース 6→1枚） |

- 🔗 **関連コード原本**: [`RenderGraph.h`](project/IrufemiEngine/Renderer/Pipeline/RenderGraph/RenderGraph.h) / [`TransientResourceManager.h`](project/IrufemiEngine/Renderer/Pipeline/RenderGraph/TransientResourceManager.h) / [`PostProcessRunner.h`](project/IrufemiEngine/Renderer/PostProcess/PostProcessRunner.h)

---

### <a id="desc-graphics"></a>🔹 4. `Shader Model 6.0` Unbounded Bindless ＆ G-Buffer 表現
> **【要約】単一グローバル SRV ヒープ（16,384スロット）による Bindless 統合と、G-Buffer 直接参照シェーダー**

- **【選定理由と実装の要点】**
  異種ガレキ描画や 3D 局所空間屈折での背景参照ごとにディスクリプタテーブルを切り替えるとステート変更負荷が増大する。テクスチャアトラスは解像度やミップマップ滲みの制約が大きいため、**`Shader Model 6.0` の Unbounded Descriptor Table（`space1〜space6`）による Bindless 設計**を採用。単一のグローバル SRV ヒープをルートシグネチャへ1度だけバインドし、シェーダー側で整数ID（`gMaterial.textureIndex`, `gDistortionParams.sceneTextureIndex`）から直接サンプリングする。
  また G-Buffer（深度・法線・輝度）への直接アクセスにより、マルチレイヤー・アウトラインや境界球交差最適化を施したレイマーチング爆煙、Compute Shader ボクセル破砕を統合。
- **【運用上の制約と割り切り】**
  全テクスチャ・StructuredBuffer・UAV・ImGui が共有する SRV ヒープ（上限 16,384 スロット）は **フェンス連動遅延解放（`FreeAfterFence`）** で枯渇と参照破壊を防止。`textureIndex` は定数バッファ単位の Uniform 参照（`NonUniformResourceIndex` 未使用）とし、ガレキ4種はバリエーション別に `ModelBatch`（計4回の `ExecuteIndirect`）へ分割する堅実な設計とした。
- 🔗 **関連シェーダー**: [`ParticleGPU.PS.hlsl`](project/IrufemiEngine/EngineResources/shaders/ParticleGPU.PS.hlsl) / [`DepthBasedOutline.PS.hlsl`](project/IrufemiEngine/EngineResources/shaders/DepthBasedOutline.PS.hlsl) / [`RefractionDistortion.PS.hlsl`](project/Application_solo/resources/shaders/RefractionDistortion.PS.hlsl)

---

### <a id="desc-bvh"></a>🔹 5. Dynamic BVH（配列プール）とハードコードの排除
> **【要約】$O(N \log N)$ の動的 AABB ツリーと JSON/CSV データ駆動設計による保守性・速度の両立**

- **【設計と成果】**
  万単位のオブジェクトによる総当たり衝突判定（$O(N^2)$）を避けるため動的 AABB ツリー（**Dynamic BVH**）を独自実装。ノード管理をポインタではなく **インデックスベースの配列プール** で構築することでキャッシュミスを排除した。さらにウェーブや環境配置を JSON/CSV で外部定義し、`EnvironmentManagerComponent` でプーリングとバッチ描画を自動化。大量のガレキ・敵弾が密集する弾幕戦でも処理落ちゼロの安定した実行速度を維持している。
- 🔗 **関連コード原本**: [`EnvironmentManagerComponent.h`](project/Application_solo/Environment/EnvironmentManagerComponent.h) / [`DynamicBVH.cpp`](project/IrufemiEngine/Physics/Collision/DynamicBVH.cpp)

---

### <a id="desc-dx-error"></a>🔹 6. DirectX 12 エラーハンドリングとビルド別フェイルセーフ
> **【要約】`[[nodiscard]]` による静的型安全性と、4大ビルド構成連動の耐障害性マトリクス**

- **【設計と成果】**
  単純な `assert()` を廃止し、回復可能なエラー用の **`IRUFEMI_CHECK_HR`** と致命的エラー用の **`IRUFEMI_ASSERT_HR`** に二分。`IRUFEMI_CHECK_HR` には C++20 の **`[[nodiscard]]`** を付与し、戻り値未チェックをコンパイル時に検出する静的検証を導入した。
  ビルド構成（`Debug` / `Editor` / `Development` / `Release`）ごとに「即時ブレーク」「エディタUI・未保存データ保護」「展示向けログ記録」「製品版クリーン終了」を動的に切り替える堅牢な運用体制を整えている。
- 🔗 **関連コード原本**: [`ErrorUtility.h`](project/IrufemiEngine/Core/Utility/ErrorUtility.h) / [`ErrorUtility.cpp`](project/IrufemiEngine/Core/Utility/ErrorUtility.cpp)

---

### <a id="desc-manual"></a>🔹 7. 開発イテレーションと客観検証を支えるエコシステム
> **【要約】内製エディタ・Prefab-Linking・階層CPUプロファイラ・4,200行超の開発マニュアル**

- **内製エディタ (`IrufemiEditor`)**: C++ 変数を登録するだけで ImGui インスペクタと JSON 保存を自動生成するリフレクション基盤、Command パターンによる Undo/Redo、シーンから隔離されたクリーン空間で単体アセットを安全編集できる **Prefab 分離編集モード (Isolation Stage)**、および **Prefab-Linking（コンポーネント単位の差分シリアライズ）** を実装。
- **階層 CPU プロファイラ (`CpuProfiler`)**: RAII マクロ（`IRUFEMI_PROFILE_SCOPE`）とスレッドローカルバッファにより、非計測時は atomic 参照1回で即リターンする低オーバーヘッド設計。読み込み遅延やスパイク調査時に **Perfetto 互換 JSON** と降順サマリーを出力。
- **知識の資産化**: 4回のチーム制作の共通基盤として運用するため、**2万文字超（4,200行以上）** の開発マニュアル [`Manual.md`](docs/Manual.md) を整備・維持。

<p align="center">
  <img src="docs/images/editor_interface.png" alt="Irufemi Engine Custom Editor GUI" width="850px" />
  <br>
  <em>▲ 自作エディタ操作画面：ImGuiベースのマルチドッキングUI、リアルタイムシーン階層、動的プロパティインスペクタ、およびPrefab分離編集環境</em>
</p>

- 🔗 **関連コード・ドキュメント**: [`CpuProfiler.h`](project/IrufemiEngine/Core/Profiler/CpuProfiler.h) / [`Manual.md`](docs/Manual.md)

---

## 🛠️ 開発効率化ツール & 自動化パイプライン

| ツール / スクリプト | 技術スタック / 役割 | 特徴と設計のこだわり |
| :--- | :--- | :--- |
| **`TelemetryMonitor`** | C# / WPF (.NET 10)<br>**UDP (8888) / TCP (8889) 分離** | メトリクスは専用スレッドから UDP 非同期送信し**メインループ負荷ゼロ**。リモート操作コマンド（`spawn_debris 10000` 等）は TCP で到達保証・実行ログを双方向返信。 |
| **`IrufemiEditor`** | C++20 / DirectX 12 / ImGui | Undo/Redo、D&D階層操作、カスタムインスペクタ、Prefab分離編集モード、Prefab-Linking を完備。 |
| **`BlenderLevelEditor`** | Python / Blender Add-on (`tools/BlenderLevelEditor/`) | レールスプライン軌道編集・敵配置オーサリング・JSON エクスポートに対応。自動検出ランチャーと説明書を完備。 |
| **`project/CompileShaders.bat`**<br>(`tools/CompileShaders.py`) | Python / DXC (`SM 6.0` / `/O3`) | `.hlsl`/`.hlsli` のタイムスタンプ差分判定＋マルチスレッド並列で全91本のシェーダーを高速オフラインコンパイル（Python未導入時はバッチへ自動フォールバック）。 |
| **`tools/ValidateAssetReferences.py`** | Python / CI (`CheckUnwantedFiles.yml`) | 全JSON（シーン・Prefab・GameData）の Prefab / Model / Texture / Audio 参照（394件）を走査し、リンク切れの混入をプッシュごとにCIで自動ブロック。 |
| **`tools/VerifyStaticRuntime.py`** | Python / `dumpbin` / CI (`ReleaseBuild.yml`) | `Release` 実行ファイルの依存 DLL を自動検査し、VC++ 動的ランタイム（`VCRUNTIME140` / `MSVCP140` / `VCOMP140` 等）非依存の `/MT` 完全独立を継続保証。 |
| **`scripts/package/PackageForSubmission.ps1`** | PowerShell 自動パッケージング | 製品版・Editor版・クリーンソースコード・提出資料を1つの提出用ZIPへ全自動集約。 |
| **`scripts/maintenance/CleanAssets.bat`** | PowerShell (`AssetSanitizer.ps1`) | OBJ/MTL および glTF 二次依存（`.bin`/テクスチャ）を解析し、未参照の制作元データを `asset_src/`（Git管理外）へ安全隔離・一時キャッシュを一括浄化。 |

---

## 🚀 実装機能チェックリスト

- [x] **重力アクション表現**: 5状態ガレキ循環FSM、2段階タイムド軌道、2段Haloリング、2D/3Dハイブリッド照準＋非同期遮蔽、3D局所空間屈折、非水密対応ボクセル破砕
- [x] **RenderGraph 描画パイプライン**: リソースステート追跡による自動バリア一括発行、512MBヒープ `PlacedResource` メモリエイリアシング（VRAM -50%）、動的パスカリング（GPU -77.3%）、Pre-UI / ネイティブ解像度 MSDF UI 分離
- [x] **GPU-Driven & Bindless**: Compute Shader 視錐台カリング＋`ExecuteIndirect` 一括描画、SM6.0 Unbounded Bindless（16,384スロット＋`FreeAfterFence`）、GPU Skinning、Compute Shader パーティクル
- [x] **メモリ管理 & 非同期基盤**: Sparse Set 仮想エンティティ、遅延生成 `ObjectPool`（世代付きHandle・Pending Kill）、4.0ms タイムスライス初期化、自作 `ThreadPool`、非同期レイキャスト `RaycastAsync`
- [x] **衝突最適化 & データ駆動**: インデックス配列プール版 Dynamic BVH ($O(N \log N)$)、JSON/CSV 外部定義
- [x] **DirectX 12 エラー耐性 & 品質基盤**: `[[nodiscard]]` 付き `IRUFEMI_CHECK_HR` / `IRUFEMI_ASSERT_HR`、PSOキャッシュ & 並列 PreWarm、Enhanced Input、キオスクモード（Windowsキー無効化・3重脱出導線）
- [x] **開発・計測エコシステム**: `IrufemiEditor`（リフレクションUI・Prefab分離編集・Prefab-Linking）、`CpuProfiler`（Perfetto JSON）、`BenchmarkRunner`、`TelemetryMonitor`
- [x] **ビルド高速化 & データ・配布品質の自動保証**: Forced-Include PCH（`Core/pch.h`）＋開発構成インクリメンタルリンクで編集ビルド **25.66秒 → 4.32秒（約5.9倍高速化）**、Ryū（`std::to_chars`）によるJSON浮動小数点正規化＆Prefab許容誤差比較、`IRUFEMI_WITH_ASSET_COOKER` Shipping分離による `/MT` 完全独立（OS標準15 DLLのみ・CI自動検証）

---

## 📖 API利用例 (API Usage)

### 1. リフレクションによるエディタUI自動生成 ＆ JSON保存
```cpp
#include "Framework/Component/Component.h"

class PlayerStatusComponent : public Component {
public:
    int hp_ = 100;
    float speed_ = 5.0f;

    std::string GetComponentName() const override { return "PlayerStatusComponent"; }

    void OnRegisterProperties() override {
        // これだけで Inspector に UI が自動生成＆ JSON / Prefab-Linking に連動
        RegisterProperty("Max HP", &hp_);
        RegisterProperty("Move Speed", &speed_);
    }
};
```

### 2. スレッドプールを用いた非同期レイキャスト (Async Raycast)
```cpp
// 追尾継続中は 0.1s 間隔で非同期 Raycast を発行し、メインスレッドの負荷を分散
if (timeSinceLastCheck > 0.1f) {
    auto* collisionManager = engine_->GetCollisionManager();
    raycastFuture_ = collisionManager->RaycastAsync(engine_->GetThreadPool(), ray, maxDistance, layerMask);
    timeSinceLastCheck = 0.0f;
}

// 別フレームでノンブロッキングに結果を取得
if (raycastFuture_.valid() && raycastFuture_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    auto [isHit, hitInfo] = raycastFuture_.get();
    if (isHit) {
        // ヒット時の処理
    }
}
```

---

## 📁 プロジェクト構成 (Project Structure)

本ソリューション (`Irufemi.slnx`) は、エンジンコアとアプリケーション（ゲームロジック）、エディタを明確に分離（関心の分離）した4プロジェクトで構成されています。

| プロジェクト | 種別 | 役割 |
| :--- | :--- | :--- |
| **IrufemiEngine** | 静的ライブラリ (`.lib`) | 描画・物理・リソース・コンポーネント基盤を提供するエンジンコア（ゲーム固有依存ゼロ） |
| **IrufemiEditor** | 静的ライブラリ (`.lib`) | ImGuiベースのレベルエディタ・Prefab分離編集・デバッグツール群 |
| **Application_solo** | 実行ファイル (`.exe`) | 『Gravity Shooter』のゲームロジック・固有シーン・アセンブリ |
| **Application_team** | 実行ファイル (`.exe`) | チーム制作ゲームのロジック・固有シーン・アセンブリ |

### ⚙️ IrufemiEngine (`project/IrufemiEngine/`)
| ディレクトリ | 役割 |
| :--- | :--- |
| **Core/** | `ThreadPool`、`ObjectPool`、`CpuProfiler`、`ErrorUtility` 等の低レイヤ基盤 |
| **RHI/** / **Engine/** | DirectX 12 ラッパー、コマンドリスト・ヒープ管理、エンジンコア制御 |
| **Renderer/** | 宣言型 `RenderGraph`、G-Buffer、SM6.0 Bindless、GPU/Voxel パーティクル |
| **Resource/** | 世代付き Handle による非同期テクスチャ・モデル・オーディオ管理 |
| **Framework/** / **Physics/** | Component / ECS 基盤、Sparse Set 仮想エンティティ、Dynamic BVH 衝突判定 |
| **Platform/** / **Audio/** | ウィンドウ・キオスク制御、Enhanced Input、XAudio2 サウンド管理 |

### 🎮 Application_solo (`project/Application_solo/`)
| ディレクトリ | 役割 |
| :--- | :--- |
| **Player/** / **RailMechanics/** | 重力プレイヤー制御、2D/3Dハイブリッド照準、レール追従・敵AI |
| **Combat/** / **Level/** | ボス制御、弾・ビーム、スポナー、ウェーブ管理 |
| **Environment/** / **Effects/** / **UI/** | ガレキ循環・環境管理、重力エフェクト、MSDF HUD・ローディング画面 |
| **Scenes/** | Title / Game / Result / 隔離 `BenchmarkScene` 等のシーン管理 |
| **resources/** | 最適化済みモデル、テクスチャ、シェーダー、JSON シーン・Prefab 群 |

### 💾 派生データとアセットの3層分離設計
Unreal Engine の DDC（Derived Data Cache）思想を取り入れ、リポジトリの健全性を保つ3層分離を徹底しています。
- **`asset_src/` (DCC原本層)**: `.blend` 元データ、原本フォント、高解像度テクスチャ（ランタイム非同梱）。
- **`project/Application_solo/resources/` (ランタイム層)**: 実行に必要な最適化済みアセットのみ格納。
- **`generated/cache/` (派生データ・キャッシュ層)**: 高速パース済みモデル（`.model.ibin`）や PSO キャッシュ（`*.pso`）をアセット領域から完全隔離。

---

## 🎮 ショーケース：Irufemi Engine 採用作品 & 制作実績

本エンジンは技術デモに留まらず、個人制作・チーム制作の共通基盤として実戦運用しながら機能拡張を重ねています。（※自身の累計制作経験：**個人制作 4作品（本作含む）、チーム制作 10作品 / 計14作品**。過去13作品はすべて提出・完遂済み。うちチーム制作4作品で自作エンジンを採用）

| プロジェクト名 | 概要・ジャンル | 開発体制・期間 | 実装・担当した主な機能 |
| :--- | :--- | :--- | :--- |
| **Gravity Shooter** | 3D奥スクロール型 重力レールシューティング | 1人 (2026年5月〜・継続開発中) | 重力表現4本柱、10,000体GPU駆動カリング、宣言型RenderGraph（VRAM -50% / GPU -77.3%）、SM6.0 Bindless、Dynamic BVH、内製エディタ・プロファイラ |
| **七転び八転び** | 3Dアクションゲーム | 4人 (2026年2月〜5月 / 約4ヶ月) | 非同期ローダー（スパイク 4100ms→51ms）、Compute Shader 数十万ボクセル破壊（CPU 0.066ms）、レイマーチング爆煙、Facade API・開発支援 |
| **血管壊回** | 見下ろし型 疑似3Dアクション | 3人 (2026年1月〜2月 / 約1ヶ月) | DirectX 12 エンジン移植・統合、3Dパーティクルによる血流表現、XY平面ベースの2D/3D融合コリジョン処理 |
| **纏当て** | 3Dボスバトルアクション | 4人 (2025年11月〜12月 / 約1ヶ月) | DirectX 12 描画パイプライン構築、デバッグUI環境提供、HLSL シェーダー実装、チーム基盤づくり |
| **モノクション** *(過去作品)* | 2Dパズルアクション | 3人 (2024年10月〜11月 / 約1ヶ月) | 学内2Dライブラリ環境で、鎖を使ったターザンギミック物理挙動とレベルデザイン・ステージ設計を担当 |

---

## 🎨 アセットパイプライン

1. **3Dモデルのエクスポート**: Blender 等のツールではデフォルト設定（Y-up / 右手座標系）でエクスポートしてください。Assimp 読み込み時にエンジン内部で DirectX 用の左手座標系へ自動変換されます。
2. **テクスチャ命名規則 (Linear Workflow)**: 数値データ（Linear）は接尾辞 `_n`, `_ao`, `_m`, `_r` を含めることでガンマ補正をスキップし、それ以外はカラーデータ（sRGB）として自動リニアライズされます。

---

## ⚙️ 動作環境・計測環境

- **OS**: Windows 10 / 11
- **言語 / IDE**: C++20 / Visual Studio 2026（または VS 2022 v17.10 以降）
- **グラフィックス / サウンド**: DirectX 12（Direct3D 12）/ HLSL（Shader Model 6.0）/ XAudio2
- **SDK**: Windows SDK `10.0.26100` 以上推奨
- **定量計測環境（実機）**:
  - CPU: `Intel Core i7-12650H`
  - GPU: `NVIDIA GeForce RTX 4060 Laptop GPU`（VRAM 7,956 MB）

**ビルド手順**:
1. リポジトリをクローン後、Visual Studio 2026 で `Irufemi.slnx` を開きます（または `BuildAndRun.bat` を実行）。
2. 構成を選択しビルドを実行します。
   - `Debug` / `Development`: 実行時動的コンパイルにより迅速なイテレーションが可能。
   - `Editor`: 自作エンジン内蔵エディタ（Prefab分離編集・インスペクタ・ギズモ操作）を有効化。
   - `Release`: PreBuild イベントで `/O3` 最適化オフラインコンパイルを自動適用。

---

## 📚 使用ライブラリ

- [Assimp](https://github.com/assimp/assimp)（3Dモデル読込）
- [DirectXTex](https://github.com/microsoft/DirectXTex)（テクスチャ・DDS読込）
- [nlohmann/json](https://github.com/nlohmann/json)（ステージ・Prefabシリアライズ）
- [Dear ImGui](https://github.com/ocornut/imgui)（内製エディタ・デバッグUI）
- [DirectX 12 Agility SDK](https://devblogs.microsoft.com/directx/directx12agility/)

---

## 📄 ライセンス

このエンジンのソースコードは [MIT License](LICENSE.txt) の下で提供されています。各ライブラリのライセンスについては個別の規定に従ってください。
