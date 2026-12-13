/**
 * Gravity Shooter / Irufemi Engine - Portfolio Main Script
 * Handles technical deep-dive modals and scroll-spy navigation.
 */

document.addEventListener('DOMContentLoaded', () => {
  const modalData = {
    'gravity-feel': {
      title: '重力の「手触り」― 5状態FSM＋疑似物理と高速移動下の破綻対策',
      subtitle: 'Application_solo/Environment/DebrisComponent.cpp',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/Application_solo/Environment/DebrisComponent.cpp',
      content: `
        <p>汎用剛体物理でガレキを拘束・旋回させると計算負荷が高く、高速移動中の接触反発で意図しない方向へ弾き飛ぶ破綻が生じました。そこで厳密な剛体反発を捨て、<strong>「思い通りに纏い、狙って撃ち出せる手触り」</strong>を最優先した <strong>5状態FSM＋疑似物理</strong> を採用しています。</p>
        <h4>秒速15mのレール前進で直面した破綻と対策</h4>
        <ul>
          <li><strong>5状態FSM＋状態連動コリジョンマスク:</strong> <code>Idle → Pulled → Orbiting → Thrown → Pool返却</code>（＋ボスシールド強奪 <code>BossOrbiting</code>）へ状態分離し、状態遷移に応じて衝突マスクを自動切替。</li>
          <li><strong>吸引の取り残しと軌道段差の解消:</strong> ワールド空間での単純追従をやめ、自機相対座標での <strong>2段階タイムド軌道（0.06s 初動ため浮上 → 0.24s 予約済み2段Haloスロットへ急加速カーブ吸引＋重力圧縮、計0.30s確定着地）</strong> へ刷新。</li>
          <li><strong>高速前進と無重力感の両立:</strong> 自機バンク傾きを遮断した水平基底の <strong>2段Haloリング（背面 -Z 扁平圧縮で視界保護）</strong> を構築し、レール前進分（<code>cartDelta</code>）は即時同期しつつ左右上下移動には Spring Lag を付与。</li>
          <li><strong>弾切れ停止の防止:</strong> 周囲にガレキがなく所持弾ゼロの時は、前方18mに緊急1個を生成して即吸引。</li>
        </ul>
        <h4>設計上の割り切り</h4>
        <p>ガレキ同士の厳密な剛体反発は割り切り、投擲軌跡（<code>DebrisTrail</code>）のみ演出の柔軟性を優先して動的生成としています（同時投擲数が数個に限られるため許容）。</p>
      `
    },
    'targeting': {
      title: '重力の「照準」― 2D/3Dハイブリッド選定と非同期遮蔽判定',
      subtitle: 'Application_solo/Player/PlayerTargetingComponent.cpp',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/Application_solo/Player/PlayerTargetingComponent.cpp',
      content: `
        <p>仮想カーソルからの2D距離だけでは画面奥の遠方敵を誤認識し、3D距離だけでは画面端の敵を不自然に吸着します。また遮蔽物裏の見えない敵への透過ロックオンも操作の納得感を損ねます。</p>
        <h4>解決策：重み付けスコアと Amortization（初回同期・以降非同期）</h4>
        <ul>
          <li><strong>ハイブリッド選定式:</strong> <code>score = sqrt(dist2DSq) * w2D + dist3D * w3D</code>（<code>w2D=1.0, w3D=10.0</code>）により照準近傍かつ手前の敵を最優先。</li>
          <li><strong>遮蔽判定の負荷分散とレイヤー限定:</strong> 遮蔽レイを <code>Environment</code> レイヤーのみに限定して保持ガレキによる誤遮蔽を防止。初回検出時は同期 Raycast、追尾継続中は <strong>0.1秒間隔の非同期 Raycast（ThreadPool）</strong> へ切り替えて毎フレーム負荷を分散。</li>
          <li><strong>開発中に直面した UAF 不具合の修正:</strong> ターゲット破棄後に可視キャッシュがダングリング参照となる問題に対し、格納型を <code>std::weak_ptr&lt;GameObject&gt;</code> 化、非同期結果も <code>std::unique_ptr&lt;std::future&gt;</code> へ改修して安全性を確保。</li>
        </ul>
        <h4>許容した遅延と判断</h4>
        <p>追尾中の遮蔽更新を0.1秒（約6フレーム）間隔としたことで最大約100msの遮蔽反映遅延（Stale Visibility）が生じますが、初回同期で誤ロック初動を潰しているためプレイ上の違和感はなく、CPU負荷分散のメリットを優先しました。</p>
      `
    },
    'gravity-visual': {
      title: '重力の「視覚化」― 3D局所空間屈折と描画レイヤー分離',
      subtitle: 'Application_solo/resources/shaders/RefractionDistortion.PS.hlsl',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/Application_solo/resources/shaders/RefractionDistortion.PS.hlsl',
      content: `
        <p>「暗い背景で歪みが見えない」「全画面歪みで視認性が破綻する」「一括ポストプロセスやアップスケールで照準レティクルと文字が歪み・ボケる」という3つの視覚課題を段階的に解決しました。</p>
        <h4>① 空間屈折の数式と 2系統の3D局所屈折</h4>
        <ul>
          <li><strong>スペクトルフリンジ（<code>GravityWarp.hlsli</code>）:</strong> 変位 <code>disp</code> の勾配符号に応じ、外側（<code>disp &gt; 0</code>）に赤／内側（<code>disp &lt; 0</code>）にシアンの分光光彩を加算。</li>
          <li><strong>ガレキ回収（<code>EvaluateLocalGravityRipple</code>）:</strong> 3Dビルボード Plane 上で2系統 Simplex ノイズ・極座標スワール・収束→脈動の2拍モーションを評価し、内接円外を即バイパス。</li>
          <li><strong>ボス撃破（<code>RefractionDistortion.PS.hlsl</code>）:</strong> SM6.0 Bindless（<code>gTextures[sceneTextureIndex]</code>）で背景を直接参照し、クアッド内のみでピンチ屈折と色収差を完結（外周 <code>quadMask &lt;= 0.001</code> は即 <code>discard</code>）。</li>
        </ul>
        <h4>② 照準を守る描画レイヤー分離（<code>DrawManager::BuildRenderGraph()</code>）</h4>
        <ol>
          <li><strong>Opaque / Transparent Pass</strong>（内部 1280×720）</li>
          <li><strong>Pre-UI PostProcess Pass</strong>（重力歪み / DoF / Bloom — G-Buffer <code>EffectMask</code> で自機保護）</li>
          <li><strong>アップスケール転送（<code>PP_SceneBlitSrc</code>）</strong>（3Dシーンのみ実機ネイティブ解像度へ転送）</li>
          <li><strong>UIPass（バックバッファ直接描画）</strong>（実機ネイティブ解像度へ鮮明な照準レティクル・64px MSDFフォントを直接ラスタライズ）</li>
          <li><strong>PostUIPass（画面遷移 Fade 専用）</strong>（フル解像度帯域節約のためアルファブレンド1パス完結と割り切り）</li>
        </ol>
      `
    },
    'voxel-fracture': {
      title: '重力の「破壊感」― 非水密・薄型メッシュ対応ボクセル破砕',
      subtitle: 'IrufemiEngine/Resource/Model/ModelManager.cpp',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEngine/Resource/Model/ModelManager.cpp',
      content: `
        <p>羽や薄板装甲を持つ敵モデルで従来の3軸レイキャスト奇偶判定が失敗（<code>Voxelization FAILED / 0個</code>）し、さらに未ロードテクスチャ（幅・高さ0）に対する <code>% width</code> で整数ゼロ除算クラッシュ（<code>0xc0000094</code>）が発生しました。</p>
        <h4>解決策：アセット側に依存しない 3段階フォールバック</h4>
        <ol>
          <li><strong>Step 1 — 3軸レイキャスト多数決:</strong> X / Y / Z 軸の奇偶判定で 2/3 以上なら内部ボクセルとして採用。</li>
          <li><strong>Step 2 — 表面重心フォールバック:</strong> 生成数0個時のみ各三角形重心 <code>(p0+p1+p2)/3</code> をグリッドへ配置し、<strong>3軸各21bit結合の <code>uint64_t</code> ハッシュ</strong> で重複を排除。</li>
          <li><strong>Step 3 — 最終安全ガード:</strong> ポリゴン0個でも AABB 中心へ1個保証し、テクスチャ寸法の正数ガードでゼロ除算を根本防止。</li>
        </ol>
        <h4>計算コストの吸収と割り切り</h4>
        <p>初回生成コスト <code>O(ResX×ResY×ResZ×NumFaces)</code> はバイナリキャッシュとロード中の非同期並列実行で吸収し、インゲーム中のフレーム落ちを防いでいます。圧縮DDSテクスチャはマテリアルカラー参照へ割り切ることで実装を簡潔に保っています。</p>
      `
    },
    'virtual-entity': {
      title: '仮想エンティティ (Sparse Set) と遅延 ObjectPool への方針転換',
      subtitle: 'IrufemiEngine/Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEngine/Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h',
      content: `
        <p>全ガレキを常時 <code>GameObject</code> 化するとメモリと走査コストが破綻するため、通常時は座標・姿勢のみを密配列（<strong>Sparse Set</strong>、削除 O(1)）で管理し、重力吸引・衝突時のみ <code>Promote()</code> で世代付きHandle管理の <code>ObjectPool</code> から実体化、不要時に <code>Demote()</code> で返却する2層構造を採用しました。</p>
        <h4>失敗からの方針転換</h4>
        <ul>
          <li><strong>失敗:</strong> 当初はインゲーム中の確保ゼロを狙い <code>300 × 4種 = 1,200体</code> を初期化時に一括生成＋ボクセル完了 <code>wait()</code> を実行した結果、シーン遷移で数秒フリーズしローディングが <strong>25〜30 FPS</strong> へ低下。</li>
          <li><strong>改善①（遅延生成＋4.0msタイムスライス）:</strong> <code>ObjectPool</code> を <code>initialPrewarm = 0</code> のオンデマンド遅延生成へ転換し、<code>4.0ms</code> 予算のタイムスライス初期化（<code>StepPriming</code>）、ダミー実体化撤廃、Prefab キャッシュ維持を導入。</li>
          <li><strong>改善②（上限適正化と枯渇対策）:</strong> 上限50ではボス戦シールド100個要求で枯渇したため、<strong><code>100 × 4種 = 400実体</code>（仮想10,000枠）</strong> へ適正化。枯渇時は最遠の未干渉実体を強制降格（<code>DemoteFarthestIdleDebris</code>）。</li>
        </ul>
        <h4>ロード最適化の実測結果（SceneManager 区間計測）</h4>
        <ul>
          <li><strong><code>EffectManagerComponent::Start()</code>:</strong> 19.40 ms → <strong>0.05 ms</strong>（ダミー実体化撤廃）</li>
          <li><strong>シーン再読込の Prefab 読込:</strong> 毎回再読込 → <strong>0.00 ms</strong>（キャッシュ維持）</li>
          <li><strong>ローディング中フレームレート:</strong> 25〜30 FPS → <strong>60 FPS</strong>（遅延生成＋4.0ms分割）</li>
        </ul>
      `
    },
    'gpu-culling': {
      title: '10,000ガレキを GPU 完結させる ExecuteIndirect 駆動カリング',
      subtitle: 'IrufemiEngine/EngineResources/shaders/GPUCulling.CS.hlsl',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEngine/EngineResources/shaders/GPUCulling.CS.hlsl',
      content: `
        <p>通常のインスタンシング（Batch）だけでは毎フレームの行列計算・視錐台判定・<code>InstanceData</code>（約224B/体）の転送がCPUを圧迫します。CPU並列化では転送量自体を減らせないため、軽量な <strong><code>TransformData</code>（80B/体）</strong> のみを GPU へ渡し、行列生成・視錐台6平面球判定（1.1倍保守マージン）・<code>InterlockedAdd</code> による描画引数生成までを GPU 完結させました。</p>
        <h4>最適化ポイントと実測値</h4>
        <ul>
          <li><strong>グローバル UAV バリアの1回集約:</strong> 全バッチ Dispatch 完了後に一括同期し、パイプラインバブルを抑制。</li>
          <li><strong>CPU 負荷 -96.4%（約27.6倍高速化）:</strong> OOP <code>20.95ms</code> → Batch <code>1.45ms</code> → GPU駆動 <strong><code>0.76ms</code></strong>（P99: 1.12ms / Avg 152.83 FPS / 1% Low 139.53 FPS）。</li>
        </ul>
        <h4>GPU駆動化で生じたコストと現実の制約</h4>
        <ul>
          <li><strong>VRAM 増加:</strong> 3フレームインフライト分の入力 Upload / 出力 UAV / Command バッファを最大インスタンス数分確保。</li>
          <li><strong>過剰描画（False Positive）:</strong> 球判定＋1.1倍マージンにより細長いガレキは視錐台外でも一部描画されるが、急旋回時のチラつき防止を優先（GPU時間は 6.42 → 6.52ms / +0.10ms）。</li>
          <li><strong>単一メッシュ制約 ＆ アトミック競合判断:</strong> <code>ModelBatch</code> は先頭1メッシュ限定。10,000体規模では GPU 全体 6.52ms に収まるため <code>InterlockedAdd</code> の簡潔さを優先し、数万体超では <code>WavePrefixSum</code> 化へ移行可能な設計。</li>
        </ul>
      `
    },
    'render-graph': {
      title: '宣言型 RenderGraph（エイリアシング・動的パスカリング・実バグ解決）',
      subtitle: 'IrufemiEngine/Renderer/Pipeline/RenderGraph/RenderGraph.h',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEngine/Renderer/Pipeline/RenderGraph/RenderGraph.h',
      content: `
        <p>重力歪み・Bloom・DoF・輪郭抽出など十数パスが連携する環境で、DirectX 12 の手動 <code>ResourceBarrier</code> 破綻と一時レンダーターゲットによる VRAM 圧迫を解決するために構築しました。</p>
        <h4>3つの中核実装と定量検証（Release / 1280×720 / 1,000体 / 300f平均）</h4>
        <ul>
          <li><strong>512MBヒープ <code>PlacedResource</code> 貪欲エイリアシング:</strong> 生存期間が重複しない一時RT6枚（単純合計 22.50MB）を同一ヒープオフセットへ重ね配置し、実ピーク <strong>11.25 MB（VRAM -50.00%）</strong> へ半減（稼働時 Avg 247.99 FPS / 1% Low 182.74 FPS）。</li>
          <li><strong>動的パスカリング ＆ 自動バリア:</strong> PP OFF 時は <code>19 → 11 パス</code>（8パス除外）、<code>36 → 20 TransitionBarrier</code>（16回削減）、一時リソース <code>6 → 1 枚</code> へ自動縮退し、GPU 時間を <code>3.96ms → 0.90ms</code>（<strong>-77.3%</strong>）へ削減。</li>
          <li><strong>D3D12 バッファ自動ディケイ対策:</strong> <code>ExecuteCommandLists</code> 境界で自動ディケイするバッファのみ追跡マップから消去し、テクスチャ状態は次フレームへ正確に継承。</li>
        </ul>
        <h4>開発中に直面した2つのクラッシュ解決 ＆ 設計上の割り切り</h4>
        <ul>
          <li><strong>PlacedResource 再利用時の DebugLayer エラー:</strong> キャッシュ再利用時に初期ステートを COMMON と誤仮定していた原因を特定し、<code>TransientResourceManager</code> に Last Known State を保持させて解消。</li>
          <li><strong>フレーム末のアクセス違反クラッシュ:</strong> 破棄済み <code>ID3D12Resource*</code> への <code>GetDesc()</code> 呼び出しを、登録時に <code>isBuffer</code> をキャッシュする <code>TrackedResource</code> 構造体へ改めて解消。</li>
          <li><strong>割り切り:</strong> 起動時の512MB専用 DEFAULT ヒープ常時確保と、毎フレームの構築コストを抑えるための<strong>登録順線形実行（DAGトポロジカルソート未導入）</strong>を採用。</li>
        </ul>
      `
    },
    'bindless-bvh': {
      title: 'SM6.0 Unbounded Bindless ＆ 配列プール版 Dynamic BVH',
      subtitle: 'IrufemiEngine/Physics/Collision/DynamicBVH.cpp',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEngine/Physics/Collision/DynamicBVH.cpp',
      content: `
        <h4>SM6.0 Unbounded Bindless（Descriptor Indexing）</h4>
        <p>テクスチャアトラスの解像度・ミップマップ滲み制約を避け、Shader Model 6.0 の Unbounded Descriptor Table（<code>space1〜space6</code>）を採用。単一のグローバル SRV ヒープをルートシグネチャへ1度だけバインドし、<code>Object3d.PS.hlsl</code> や <code>RefractionDistortion.PS.hlsl</code> から整数 ID だけで任意テクスチャを直接サンプリングします。</p>
        <ul>
          <li><strong>SRV ヒープ上限（16,384 スロット）管理:</strong> フェンス連動遅延解放（<code>FreeAfterFence</code>）により GPU 参照中の破壊と枯渇を防止。</li>
          <li><strong>Uniform 参照の割り切り:</strong> <code>NonUniformResourceIndex</code> 未使用（定数バッファ単位）のため、ガレキ4種はバリエーション別に <code>ModelBatch</code>（計4回の <code>ExecuteIndirect</code>）へ分割する堅実な設計。</li>
        </ul>
        <h4>配列プール版 Dynamic BVH ＆ データ駆動設計</h4>
        <p>総当たり衝突判定（O(N²)）を O(N log N) へ落とす動的 AABB ツリーを独自実装。ツリーノードをポインタではなく<strong>インデックスベースの配列プール</strong>で管理しキャッシュミスを排除しています。ウェーブ・環境配置は JSON/CSV 外部定義と <code>EnvironmentManagerComponent</code> の自動プーリングでハードコードを排除しました。</p>
      `
    },
    'telemetry-monitor': {
      title: '双方向テレメトリ監視 (TelemetryMonitor) ＆ 隔離ベンチマーク基盤',
      subtitle: 'tools/TelemetryMonitor/MainWindow.xaml.cs',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/tools/TelemetryMonitor/MainWindow.xaml.cs',
      content: `
        <p>C# / WPF (.NET 10) で構築した外部プロファイリング＆リモート司令塔ツール。計測自体がゲームの動作を重くしないよう、役割に応じて <strong>UDP と TCP を明確に分離</strong> しています。</p>
        <h4>ハイブリッド通信アーキテクチャ</h4>
        <ul>
          <li><strong>UDP (Port: 8888) — メインループ無負荷メトリクス受信:</strong> C++ エンジン側は独立ワーカースレッドから非同期送信し、フレームレートへの干渉をゼロ化（Releaseビルド対応）。</li>
          <li><strong>TCP (Port: 8889) — 到達保証コマンド送信 ＆ ログ返信:</strong> <code>[10,000 Debris]</code>（<code>spawn_debris 10000</code>）などの命令を確実に届け、実行結果ログ（<code>[Success]</code> / <code>[Error]</code>）を双方向ストリーミング。</li>
        </ul>
        <h4>本番無汚染の隔離ベンチマーク (<code>BenchmarkRunner</code>)</h4>
        <p><code>Application_solo.exe --benchmark --benchmark-uncapped --benchmark-exit</code> により、本番 <code>GameScene</code> へ計測用 <code>if</code> 分岐を混ぜることなく隔離 <code>BenchmarkScene</code> で固定カメラ・固定シード 42 の A/B 比較と CSV/MD レポート出力を自動化しています。</p>
      `
    },
    'irufemi-editor': {
      title: '内製ゲームエンジンエディタ (IrufemiEditor) ＆ Prefab-Linking',
      subtitle: 'project/IrufemiEditor/Core/EditorManager.h',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEditor/Core/EditorManager.h',
      content: `
        <p>ImGui と DirectX 12 を統合した自作エディタ環境。再ビルドなしで重力パラメータやウェーブ・アセットを調整し、制作イテレーション速度を高めています。</p>
        <h4>主要機能</h4>
        <ul>
          <li><strong>リフレクション UI 自動生成:</strong> C++ 側で <code>RegisterProperty()</code> を呼ぶだけで ImGui インスペクタと JSON シリアライズが自動連動。</li>
          <li><strong>Prefab 分離編集モード (Isolation Stage):</strong> シーンから隔離された空間で原点グリッド・パンくずリストを参照しながら単体アセットを安全編集（編集中 Play 移行防止・Undo履歴分離）。</li>
          <li><strong>Prefab-Linking:</strong> コンポーネント単位の差分シリアライズにより、シーンファイルの肥大化を防ぎつつマスターアセット更新を反映。</li>
          <li><strong>Command パターン Undo/Redo ＆ Blender 連携:</strong> 全操作の Undo/Redo、D&amp;D 階層移動、<code>tools/BlenderLevelEditor/</code> からのスプライン・敵配置 JSON インポートに対応。</li>
        </ul>
      `
    },
    'profiler-safety': {
      title: '階層 CPU プロファイラ・DX12 エラー耐性・4,200行超マニュアル',
      subtitle: 'IrufemiEngine/Core/Profiler/CpuProfiler.h',
      githubUrl: 'https://github.com/Irufemi/GravityShooter/blob/master/project/IrufemiEngine/Core/Profiler/CpuProfiler.h',
      content: `
        <h4>階層 CPU プロファイラ (<code>CpuProfiler</code>)</h4>
        <p>RAII マクロ（<code>IRUFEMI_PROFILE_SCOPE</code>）とスレッドローカルバッファにより、非計測時は atomic 参照1回で即リターンする低オーバーヘッド設計。読み込み遅延やスパイク調査時に <strong>Perfetto 互換 JSON</strong> と降順サマリーを出力します。</p>
        <h4>C++20 <code>[[nodiscard]]</code> 付き DirectX 12 エラーハンドリング</h4>
        <p>回復可能エラー用の <code>IRUFEMI_CHECK_HR</code>（<code>[[nodiscard]]</code> 付与による静的検査）と致命的エラー用の <code>IRUFEMI_ASSERT_HR</code> に二分し、4つのビルド構成（Debug / Editor / Development / Release）ごとに即時ブレーク・エディタ未保存データ保護・ログ記録・製品版クリーン終了を切り替えています。</p>
        <h4>チーム運用を見据えた資産化</h4>
        <p>エンジンコアとゲーム固有ロジックの厳格な分離に加え、2万文字超（4,200行以上）の開発マニュアル <code>Manual.md</code> を整備・維持しています。</p>
      `
    }
  };

  const modal = document.getElementById('infoModal');
  const modalTitle = document.getElementById('modalTitle');
  const modalSubtitle = document.getElementById('modalSubtitle');
  const modalBody = document.getElementById('modalBody');
  const modalClose = document.getElementById('modalClose');

  function openModal(key) {
    const data = modalData[key];
    if (!data) return;

    modalTitle.textContent = data.title;
    modalSubtitle.innerHTML = `
      <div class="modal-sub-row">
        <span>${data.subtitle}</span>
        ${data.githubUrl ? `<a href="${data.githubUrl}" target="_blank" rel="noopener" class="modal-github-btn">📂 GitHubでコード原本を開く ↗</a>` : ''}
      </div>
    `;

    modalBody.innerHTML = `
      ${data.content}
      ${data.githubUrl ? `
        <div class="modal-footer-action">
          <a href="${data.githubUrl}" target="_blank" rel="noopener" class="btn btn-secondary">
            📂 GitHubで該当ファイル全体を閲覧する (${data.subtitle.split('/').pop()}) ↗
          </a>
        </div>
      ` : ''}
    `;

    modal.classList.add('active');
    document.body.style.overflow = 'hidden';
  }

  function closeModal() {
    modal.classList.remove('active');
    document.body.style.overflow = '';
  }

  document.querySelectorAll('[data-modal]').forEach(el => {
    el.addEventListener('click', () => {
      const key = el.getAttribute('data-modal');
      openModal(key);
    });
  });

  if (modalClose) {
    modalClose.addEventListener('click', closeModal);
  }

  window.addEventListener('click', (e) => {
    if (e.target === modal) {
      closeModal();
    }
  });

  window.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && modal.classList.contains('active')) {
      closeModal();
    }
  });

  // Scroll-spy for top navigation
  const navLinks = document.querySelectorAll('.nav-links a[href^="#"]');
  const sections = document.querySelectorAll('section[id]');

  window.addEventListener('scroll', () => {
    let current = '';
    sections.forEach(section => {
      const sectionTop = section.offsetTop - 120;
      if (window.pageYOffset >= sectionTop) {
        current = section.getAttribute('id');
      }
    });

    navLinks.forEach(link => {
      link.classList.remove('active');
      if (link.getAttribute('href') === `#${current}`) {
        link.classList.add('active');
      }
    });
  });
});
