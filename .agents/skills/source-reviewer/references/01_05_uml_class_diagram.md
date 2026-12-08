# 単元: 01_05 UMLクラス図 (UML Class Diagram)

学校の授業資料 `[確認課題] 01_05.UMLクラス図`（スライド全15枚）に基づく、課題要件・UML記法ルール・採点基準および本プロジェクト（SR1 / Gravity Shooter）の模範クラス図リファレンスです。

---

## 1. 課題概要と提出要件

### 課題内容
> **個人就職作品のプロジェクトについて、一部のクラス設計を UMLクラス図 で表現した画像を作成・提出せよ。**
> 
> * **※1 推奨範囲**: **`01_04. デザインパターン`** か **`01_02. ポリモーフィズム`** で提示した部分が望ましい。
> * **※2 提出形式**: `.jpg`, `.png`, `.pdf` のいずれかの形式（画像ファイル化はスクリーンショット等を推奨）。
> * **※3 推奨ツール**: **Mermaid Live Editor**（Mermaid記法によるテキスト編集でブラウザ上で直接クラス図を生成・編集可能）。

### 判定用の補足（採点基準・絶対合格要件）
- **継承** や **集約** または **コンポジション** の記号は、**専用の記号を正しく使っていることを必須** とする。
- 集約（`o--`）とコンポジション（`*--`）のどちらを選択するかは判定が微妙な場合があるため、**どちらかを使っていればよい** こととする。
- **継承と、集約またはコンポジションのどちらか片方でも可**（両方含まれていれば満点）。

---

## 2. UML クラス図の関係性（Relationship）と記法ルール

スライド資料で明示されている 5 大関係性と Mermaid 記法の対応表です。

| 関係性 (Relationship) | 記号の意味 | Mermaid 記法 | C++ 実装での対応・ライフサイクルの特徴 |
| :--- | :--- | :---: | :--- |
| **継承・汎化<br>(Inheritance / Generalization)** | 白抜き三角形の矢印<br>（根本から先端のスーパークラスへ向かう） | `SubClass --|> SuperClass`<br>または `SuperClass <|-- SubClass` | `class Derived : public Base`<br>is-a 関係。「SubClass は SuperClass を継承する (extends)」 |
| **コンポジション<br>(Composition)** | **黒い（塗りつぶした）菱形**<br>（全体・所有者側に菱形がつく） | `Whole *-- Part` | **強い所有**。寿命が完全に一体。<br>C++ では **値メンバ**（`T member_`）または排他的所有（`std::unique_ptr<T>`）。「Whole は Part を持つ (has)」 |
| **集約<br>(Aggregation)** | **白い（塗りつぶさない）菱形**<br>（全体・所有者側に菱形がつく） | `Whole o-- Part` | **弱い所有**。寿命の結びつきが弱い。<br>C++ では **ポインタや参照**（`T* member_` / `std::shared_ptr<T>` / `std::weak_ptr<T>`）。対象が消えても所有者は残りうる。 |
| **関連<br>(Association)** | **実線の矢印**<br>（参照元から参照先へ向かう） | `ClassA --> ClassB` | **継続的な関連**。所有はしないが、メンバ変数としてポインタ等を保持し継続的に参照・追跡し続ける関係。 |
| **依存<br>(Dependency)** | **破線の矢印**<br>（利用元から利用先へ向かう） | `ClassA ..> ClassB` | **一時的な依存**。関数の引数（`void Func(ClassB& b)`）やローカル変数として、その瞬間だけ一時的に参照・利用する関係。 |

> [!CAUTION]
> **菱形（コンポジション／集約）の向きの注意点**:
> 全体（所有者）側に菱形がつき、部品（所有される側）に向かって線が伸びます。逆向きに書かないよう注意が必要です。

---

## 3. 本プロジェクト（SR1）における模範クラス図

学校課題の指定「*01_04. デザインパターン か 01_02. ポリモーフィズム で提示した部分が望ましい*」および「*継承と、集約またはコンポジションの両方を正しく使用する*」要件を満たす、本プロジェクトの推奨クラス図 2 選です。

### 案 A【超推奨】: BossComponent の State Pattern（状態遷移パターン & ポリモーフィズム）
- **該当単元**: `01_02 ポリモーフィズム` ＆ `01_03 / 01_04 デザインパターン (State Pattern)`
- **特徴**: スーパークラス `IBossState` に対する各 State の **継承（`--|>`）**、`BossComponent` による State の **コンポジション/集約（`*--` / `o--`）**、各 State からのオーナー一時参照 **依存（`..>`）** がすべて登場し、課題の全採点基準を完璧に満たします。

```mermaid
classDiagram
    direction TB

    class BossComponent {
        -std::unique_ptr~IBossState~ currentState_
        -DebrisManagerComponent* debrisManager_
        -DroneManagerComponent* droneManager_
        -BossBulletManagerComponent* bulletManager_
        -EnemyBeamComponent* beamComponent_
        -float hp_
        -float maxHp_
        +Initialize() void
        +Update() void
        +ChangeState(std::unique_ptr~IBossState~ newState) void
        +ApplyCoreDamage(float damage) void
        +GetHp() float
    }

    class IBossState {
        <<abstract>>
        +~IBossState()*
        +Enter(BossComponent* boss)* void
        +Update(BossComponent* boss, float dt)* void
        +Exit(BossComponent* boss)* void
        +GetStateName()* string
    }

    class BossStateIdle {
        -float attackTimer_
        +Enter(BossComponent* boss) void
        +Update(BossComponent* boss, float dt) void
        +Exit(BossComponent* boss) void
    }

    class BossStateCoreExposed {
        -float exposedTimer_
        +Enter(BossComponent* boss) void
        +Update(BossComponent* boss, float dt) void
        +Exit(BossComponent* boss) void
    }

    class BossStateDestroyed {
        -float explosionTimer_
        +Enter(BossComponent* boss) void
        +Update(BossComponent* boss, float dt) void
        +Exit(BossComponent* boss) void
    }

    class DebrisManagerComponent {
        +Update() void
    }

    class DroneManagerComponent {
        +Update() void
    }

    class BossBulletManagerComponent {
        +Update() void
    }

    class EnemyBeamComponent {
        +Update() void
    }

    %% 関係性の定義（採点基準完全準拠・最新コード整合済）
    BossComponent *-- IBossState : currentState_ (Composition: 強所有)
    BossComponent o-- DebrisManagerComponent : debrisManager_ (Aggregation: 弱所有)
    BossComponent o-- DroneManagerComponent : droneManager_ (Aggregation: 弱所有)
    BossComponent o-- BossBulletManagerComponent : bulletManager_ (Aggregation: 弱所有)
    BossComponent o-- EnemyBeamComponent : beamComponent_ (Aggregation: 弱所有)

    IBossState <|-- BossStateIdle : extends (Inheritance: 継承)
    IBossState <|-- BossStateCoreExposed : extends (Inheritance: 継承)
    IBossState <|-- BossStateDestroyed : extends (Inheritance: 継承)

    IBossState ..> BossComponent : Update/Enter引数 (Dependency: 一時依存)
```

---

### 案 B: RailShooterEnemyComponent の Strategy Pattern（戦略パターン ＆ ビルダー）
- **該当単元**: `01_04 デザインパターン (Strategy Pattern & Builder Pattern)`
- **特徴**: 攻撃・照準戦略 `IEnemyAttackStrategy` の多態的切り替え（ポリモーフィズム＆ストラテジー）、ウェーブ構築 `EnemyBuilder` との生成関係。

```mermaid
classDiagram
    direction TB

    class RailShooterEnemyComponent {
        -std::unique_ptr~IEnemyAttackStrategy~ attackStrategy_
        -EnemyConfig config_
        -float shootTimer_
        +Initialize() void
        +Update() void
        +SetAttackStrategy(std::unique_ptr~IEnemyAttackStrategy~ strategy) void
        +FireBullet() void
    }

    class IEnemyAttackStrategy {
        <<abstract>>
        +~IEnemyAttackStrategy()*
        +UpdateAndShoot(RailShooterEnemyComponent* enemy, float dt)* void
        +GetStrategyName()* string
    }

    class EnemyAttackStrategyNormal {
        +UpdateAndShoot(RailShooterEnemyComponent* enemy, float dt) void
    }

    class EnemyAttackStrategyPredictiveSniper {
        -float lockOnTimer_
        +UpdateAndShoot(RailShooterEnemyComponent* enemy, float dt) void
    }

    class EnemyAttackStrategyDiveBomb {
        -float diveSpeed_
        +UpdateAndShoot(RailShooterEnemyComponent* enemy, float dt) void
    }

    class EnemyBuilder {
        -EnemySpawnerComponent* spawner_
        +WithHp(float hp) EnemyBuilder&
        +WithBehaviorType(EnemyBehaviorType type) EnemyBuilder&
        +Build(Vector3 pos, Vector3 rot, float scale) GameObject*
    }

    %% 関係性の定義（最新コード整合済）
    RailShooterEnemyComponent *-- IEnemyAttackStrategy : attackStrategy_ (Composition: 強所有)
    IEnemyAttackStrategy <|-- EnemyAttackStrategyNormal : extends (Inheritance: 継承)
    IEnemyAttackStrategy <|-- EnemyAttackStrategyPredictiveSniper : extends (Inheritance: 継承)
    IEnemyAttackStrategy <|-- EnemyAttackStrategyDiveBomb : extends (Inheritance: 継承)

    EnemyBuilder ..> RailShooterEnemyComponent : generates (Dependency: 生成・注入)
    IEnemyAttackStrategy ..> RailShooterEnemyComponent : enemy引数 (Dependency: 一時依存)
```

---

## 4. 提出用画像（PNG/JPG/PDF）の出力手順

1. **Mermaid Live Editor**（`https://mermaid.live/`）を開く。
2. 上記の `classDiagram` のコードを左側のエディタに貼り付ける。
3. プレビュー画面で図が正しくレンダリングされていることを確認する。
4. 画面右上の「Actions」➔ **「Download PNG」**（または画面全体のスクリーンショット保存）を実行する。
5. ファイル名を `01_05_UML_BossStatePattern.png` などの適切な名前で保存・提出する。
