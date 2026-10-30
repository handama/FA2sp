---
name: rmg-terrain-overhaul
overview: 以「崖片 footprint 不与水格/岸片格重叠」为唯一硬约束，修复水岸悬崖接缝的缺墙错砖裸格，并改造岸线/崖线走向、悬崖台地多样性、坡道形态与变体选择，使地形更自然曲折、重复结构显著减少。
todos:
  - id: terrain-shape-skeleton
    content: 新建 MapGenTerrainShape.cpp 与 MapGen.h 声明，加入坐标哈希变体选择器、3 个参数与双工程注册
    status: completed
  - id: cliff-rim-plateaus
    content: 实现多块多级台地、可砌墙边界修剪与崖线曲折，接入 MakeRegions 调用顺序
    status: completed
    dependencies:
      - terrain-shape-skeleton
  - id: cliff-seam-fix
    content: 修复落崖中止与落片放弃，加入 footprint 预检、单格降级链与接缝裁决审计
    status: completed
    dependencies:
      - cliff-rim-plateaus
  - id: coast-meander
    content: 用 [subagent:code-explorer] 盘点全部变体抽取点，实现岸线曲折并替换岸片与崖片变体选择
    status: completed
    dependencies:
      - terrain-shape-skeleton
  - id: ramp-variety
    content: 改造坡道候选评分、数量与朝向，新增落点开口度与封死检查
    status: completed
    dependencies:
      - cliff-seam-fix
  - id: island-variety
    content: 改造群岛为多岛、岛链与环礁，并为大陆线增加海湾
    status: completed
    dependencies:
      - coast-meander
  - id: build-verify
    content: 编译 FA2sp.sln x86 与 MapGenerator x64 确认 0 error，并跑同种子复现与审计自检
    status: completed
    dependencies:
      - cliff-seam-fix
      - ramp-variety
      - island-variety
---

## 用户需求

优化现有随机地图生成器（`MapGenerator`）的地形质量，解决四类观感与正确性问题，并提升自然度：水岸与悬崖**走向更曲折**，尽量不出现长直线。硬性前提：**崖片与水面/岸片只要求「不重叠占格」，不做任何邻接距离限制**；**全程不使用 `WaterCliffs` 族**。

## 产品概述

面向 FinalAlert2 / FA2sp 的随机地图生成器，生成结果从「模板化、块状、重复」变为「自然、多变、可复现」。已确认：可以完全偏离原版行为（不保留旧算法开关），可新增少量参数（≤3），交付后需做一次编译通过性检查。

## 核心功能

### 1. 水岸 × 悬崖接缝修复（唯一硬约束）

- **唯一判定**：任何崖片/坡道/岸片的落格集合不得覆盖 ① 水格、② 已铺岸片格、③ 任何已被其它片占用的格。**不判 8 邻、不判 4 邻、不设离水距离阈值**，崖壁允许紧贴岸线外侧。
- 消除缺墙、错砖、裸格：单块崖片放不下时按「多格片→单格片」逐级降级，不再因一次失败吞噬整条崖线。
- 台地边缘若低侧已被岸片/水占用（那里永远放不了崖壁），就把该高格削平回同一级，保证「每一段高差都有崖面」；仅削相邻的一格，不做整带压平。
- 生成后输出缺陷清单，其中「崖片落格覆盖水/岸片格」的数量必须为 0。

### 2. 地形走向变化（少直线）

- 海岸线与湖岸线不再长距离笔直前进，出现小海湾、小岬角、进退交替的自然岸段。
- 崖壁走向同样打破长直线：长直崖段插入凸出崖角与凹进崖湾。
- 新形状必须仍然「有解」：不产生无解阶梯接缝、不产生单格宽危险窄颈。

### 3. 悬崖块体多样性

- 内陆与山地地图生成 2~5 块相互独立、大小不一的台地，不再是「一整块」。
- 台地支持 1~3 层台阶式高差，形成「外层缓台 + 内层高地」；相邻格高差始终为一级（4），不出现无法出图的 8 级断崖。

### 4. 坡道形态多样化

- 不再是「一条直带、两侧坡肩被崖壁包死」。落点必须朝向开阔区域，拒绝把出口封在崖壁里。
- 同一台地可挂多条坡道，数量随台地周长增加；朝向优先与上一次不同，避免整图同向反复。

### 5. 岸片/崖面去重复

- 长直岸段稳定使用直片，中段不再周期性插入假转角。
- 相邻片主动避开相同变体；崖面三种朝向变体沿走向确定性错开，纠正阶段不再把同型片反复换到同一格。

### 6. 群岛/大陆形态多样化

- 群岛不再严格「一个网格块一个岛」：岛数、尺寸分档（大/中/小）、相对位置均有变化。
- 部分相邻小岛以窄地峡连成岛链，部分小岛中心挖内湖形成环礁；大陆线增加海湾。

### 7. 可调参数

- 仅新增 3 个：悬崖台地数量、台地层数、岸线曲折度。均有合理默认值，不配置也能正常生成；同随机种子 + 同参数必须可复现。

## 技术栈

| 项 | 选择 | 说明 |
| --- | --- | --- |
| 语言/标准 | C++20（现有） | MSVC v143，沿用 `RandomMapGenerator` 单类 + 按阶段拆文件的既有分层 |
| 目标平台 | Win32 x86（`FA2sp.vcxproj`）+ x64（`MapGenerator.vcxproj`） | **同一批 MapGen 源码被两个工程编译**，新增 cpp 必须双端注册 |
| 随机数 | 现有 `R250Random`（`MapGen.h:161-194`） | 变体选择改用**无状态坐标哈希**；原有 `rng_` 抽取保留不删，避免序列位移放大回归面 |
| 构建验证 | `msbuild FA2sp.sln /m /p:Configuration=Release /p:Platform=x86`；`msbuild MapGenerator/MapGenerator/MapGenerator.vcxproj /p:Configuration=Release /p:Platform=x64` | 0 error 为交付门槛 |


## 实现方案

新增一个翻译单元 `MapGenTerrainShape.cpp` 承载全部新 pass（台地、边界修剪、崖线曲折、岸线曲折、接缝裁决、确定性变体选择、终态审计）；既有文件只做**接入点改造**（调用新 pass、替换 `roll % 3`、修复中止语义）。新文件不直接引用 `MapGenRiver.cpp` 的 `static const` footprint 表，统一走 `MapGen.h` 新增的只读访问器，避免跨 TU 耦合。

### 管线顺序（LandType 3/4）

```mermaid
flowchart TD
    A[GenerateTerrain 灌水/长岛 或 GenerateSpecialTerrain 河湖] --> B[MeanderCoastline 岸线曲折]
    B --> C[SmoothWaterBody 铺岸]
    C --> D[DecorateWaterTiles + InitRegions]
    D --> E[BuildCliffPlateaus 多块多级台地]
    E --> F[TrimUnwallableCliffRim 可砌墙边界修剪]
    F --> G[EnforceMaxLevelStep 收敛到一级落差]
    G --> H[RebuildRegionBodies / ReseedRegions + CarveRegionRamps]
    H --> I[FixCliffLevels]
    I --> J[RoughenCliffEdges 崖线曲折]
    J --> K[PlaceCliffs 逐片落格预检 + 降级链]
    K --> L[CorrectCliffTiles / RepairCliffPieces]
    L --> M[ResolveTerrainSeams 接缝裁决]
    M --> N[FillGreenPlaceholders]
    N --> O[RecalculateCellAttributes]
    O --> P[FinalTerrainAudit 仅报告 或 硬门槛判定]
```

顺序上的四条硬约束：

1. **岸线曲折必须在铺岸之前**（`SmoothWaterBody` 之前），否则已铺岸片与新水陆边界不一致——这正是现存接缝 bug 的成因。
2. **台地与修剪必须在 `RebuildRegionBodies` 之前**，让 region 的 level 从新高程场重新推导，坡道机制无需改基座。此处也是**唯一允许降低 `Level` 的窗口**（region/ramp/`CliffMask` 尚未建立依赖）。
3. **崖线曲折只能抬不能降**：`PlaceCliffs` 的 pass1 会再跑一次 `CliffPass`（凹陷格 `Level += 4`），只做抬高不会被反噬。
4. **`PlaceCliffs` 失败不得中止扫描**：现行为 `break` 会让一次落片失败吞掉整条西北向崖线，是缺墙的最大放大器。

### 关键决策与权衡

| 决策 | 理由 | 代价 |
| --- | --- | --- |
| 变体选择用坐标哈希 + 走向推进，替代 `roll % 3` | 打散重复且不移动 `rng_` 序列；沿走向确定性轮转可保证相邻片不同 | 同一格永远同变体，需靠 `avoid` 参数与 run 上下文造变化 |
| 台地生成独立于 `CliffPass` | `CliffPass` 是递归填洼，天然把相邻高地并成一整块，是「只有一整块」的根因 | 必须用 `EnforceMaxLevelStep` 兜底禁止 8 级差 |
| 边界修剪只削 1 圈而非压平一条带 | 崖壁只能落在「低侧为占位格」的边界上，被岸片/水占住的低格永远无法砌墙；修剪是消除缺墙的最小平移 | 沿海台地边缘会退一圈，山地感需靠内陆台地补偿 |
| 落片「预检 + 降级链」代替事后换片 | `PlaceIsoTile` 对水格零容忍且失败会整片放弃（`MapGenRiver.cpp:2420-2423`、`2904`），必须先判可落再落 | 多一层 footprint 遍历（≤6 格，O(1)） |
| 参数在 `RollGlobalOptions` 末尾由既有值推导 | 不新增 `globalRng_` 抽取，避免整图参数错位 | 参数间存在耦合，需夹取区间 |


### 性能

- 所有新 pass 均为 **O(N)**（N = 菱形格数），单 pass 常数 ≤ 8 邻遍历；**不引入距离场或 BFS**（本轮已取消距离类约束）。
- 落片预检为 O(footprint 格数 ≤ 6)，降级链最多 3 次重试，可视为 O(1)。
- 变体选择 O(1)：一次整数哈希 + 至多 2 次避让比较，无排序、无分配。
- 新增内存：`cliffStamps_`（每片 1 条记录，含 footprint 副本）、每格 1 字节结果标记；不改 `MapCell` / `MapRegion` / `WorkCell` 布局（`[IsoMapPack5]` 写入依赖字段顺序）。
- 坡道候选从「最多 100 次随机试探」改为「≤12 个候选评分排序」，总耗时不升反降。

## 实现细节

### A. 确定性变体选择（去重复核心）

- `CoordHash(int x, int y, uint32_t salt)`：整数混合哈希（如 xorshift 乘加），同格同 salt 恒定。
- `PickVariant(int base, int count, int avoid1, int avoid2, uint32_t hash)`：先取 `hash % count`，命中 avoid 则顺序前移，确定性重试。
- **岸片走向推进**：`SelectShoreTile`（`MapGenRiver.cpp:2179`）的 `edgeRun`（`2218`）扩出参 `runLen`；当 `runLen >= 6` 时锁定该朝向的直片（E→12、W→28、S→4、N→20），彻底消除长直岸段上的周期性假转角；否则用 `PickVariant` 并避开上游 `lastVariant`。
- **崖片走向推进**：`PlaceCliffPiece`（`MapGenMakingSub.cpp:4285`）三处 `roll % 3 + base` 改为 `(runIndex + (hash & 1)) % 3 + base` 形式，保证相邻已落同型片不同变体；两处 `roll & 1` 改哈希位；`ResolveCliffVariant`（`4462`）的 `drawOneOrTwo` / `DrawZeroOrOne` 改哈希位，并新增「与相邻已落崖片同 slot 则换本簇下一个」检查。
- 原 `rng_` 抽取（`roll`）**保留但不再驱动变体**，维持后续阶段序列稳定。

### B. 台地与可砌墙边界

- `BuildCliffPlateaus()`：以 `CoordHash` 派生的候选点做 Poisson 式选址（最小间距 `mapWidth/6`，需过 `IsWithinUsableArea`），各向异性生长（椭圆核 + 半径抖动），**只抬不降**（`Level += 4`），只处理「陆地 + `Level == 0` + `IsPlaceholderTile`」的格。
- 因岸片已铺（非占位），台地生长天然无法进入岸带，**无需任何离水距离参数**。
- 内圈按 `cliffTerraces - 1` 层继续 +4，层间保留 ≥1 格壳层（保证高差为 4）。
- 数量以 `cliffMassifs` 为目标，连通块扫描后不足则重抽候选，过多则合并小台地；不把数量当无条件保证。
- `TrimUnwallableCliffRim()`：迭代 ≤4 轮。凡 `Level > 0` 且 `IsPlaceholderTile` 的格，若其 4 邻存在**非占位**低格（水、岸片、瀑布等），则把该高格 `Level = 0`。降低后该格自身变为可砌墙的自由低格，单轮即收敛；每轮记录修剪数，供审计观测。
- `EnforceMaxLevelStep()`：迭代 ≤4 轮，消除 4 邻 `|ΔLevel| > 4`：优先把中间环抬高 4，若中间格不可用则把高格降 4；禁止产生 8 级差（`CliffMask` 只认 +4，8 级差等于无崖面）。

### C. 落崖预检、降级链与失败传播

- 新增 `CliffFootprintFits(cell, slot)`：遍历该 slot 的 footprint 格，要求每格「存在 + 未被占用 + `IsoTileTypeIndex` 非水族 + 非岸片族」。
- `PlaceCliffPiece` 尾部：先 `CliffFootprintFits`，失败则走降级链 `kCliffFallbackSlots`（按掩码朝向选 `1×1` 片：`12/13/14/26/29/30/33/34/38/39/40`），最多 3 次；仍失败则记录 `cliffPieceFail_` 并 `return true`（**不中止扫描**）。
- `PlaceCliffs`（`4224-4231`）：`pass = PlaceCliffPiece(...)` 的 `break` 改为 `if (!PlaceCliffPiece(...)) ++cliffPieceFail_;`；pass1 `CliffPass` 失败同样改为跳过而非中断。
- `PlaceIsoTile`（`MapGenRiver.cpp:2893-2920`）：不改变 footprint 语义，只增加「先确认可写再提交」的预检查路径；`2904` 的整片 abandon 在**已被预检排除的情形**下不再触发；每次成功落片写入 `cliffStamps_`（族别、tile、anchor、Level、footprint、逐格结果），供接缝裁决与审计使用。

### D. 台地多样性之外：崖线曲折

- `RoughenCliffEdges()`（`FixCliffLevels` 后、`PlaceCliffs` 前）：扫描 Level-4 边界，统计相邻边界的直段长度；对长度 ≥8 的直段，按 `CoordHash` 与 `ruggedness` 每 4~7 格挑一个**外侧低格**抬高 4，形成凸角；每 9~13 格挑一个**内侧高格**降回 0，形成凹湾。
- 候选唯一附加条件（不是距离）：该格与其同侧低格 4 邻都必须是占位格，否则抬高后那条边无法砌墙；这自动排除临水与临岸带的格。
- 落地后复查 4 邻 `|ΔLevel| ≤ 4`，违反则放弃该次扰动。

### E. 岸线曲折 `MeanderCoastline(int genCode, int amplitude)`

显式调用 4 处：`MapGen.cpp:851` 前（amplitude 2）、`MapGenRiver.cpp:565` 前、`MapGenRiver.cpp:1241` 前、`MapGenLake.cpp:531` 前（amplitude 1）。**不放进 `SmoothWaterBody` 内部**，因为 `MapGen.cpp:1697` 的临时铺岸随后会被回收，不能改其形状。

- 直段识别：水掩码（`TileNeighbourMask` 语义）为 `0x22`（东西向水）或 `0x88`（南北向水）且两侧为陆的连续格，视为一段直岸。
- 在长度 ≥6 的段上，按 `coastMeander` 概率与 `CoordHash` 每 3~5 格做一次单格位移：「啃入」把陆地占位格改成 `waterTileIndex_`，「凸出」把水格改成 `0`（占位陆格，随后由铺岸与绿地补齐）。
- 守卫：只改「水格」或「占位陆格」，不碰岸片/崖片/瀑布；不改变 `IsWithinUsableArea` 之外的格；连续两次同向位移之间至少隔 2 格；改完做一次 4 邻连通检查，出现单格陆地或单格水道立即回滚该次位移。
- 之后照常执行 `FillStaircaseBends` / `FillUnsolvableShoreCorners` / 两遍 `SelectShoreTile`，保证新形状可解。

### F. 坡道多样化

- `CarveRegionRamps`（`MapGenMakingSub.cpp:1278`）：随机试探改为「采样 ≤12 个边界点 → 评分 → 按分降序尝试（同分用 `CoordHash` 定序）」；`want = clamp(1 + perimeter/40, 1, 4)`，仍受 `accessibility` 门控（`roll >= accessibility` 时为 0）。
- `RampLandingScore`：落点 3×3 内属于目标 region 且为占位格的格数 ×2 + `RampMask` 方向数；`owner` 格数 ≥6 时重罚（即「被崖壁包住」）；阈值由 `accessibility` 映射 3..6，低于阈值直接拒绝。
- `CarveRampAt`（`1446`）：固定 if 级联改为「生成 (mask → builder) 候选列表 → 与上次所用 builder 不同者优先 → 依序尝试」；几何与 `Level = ownerLevel - n - 1` 写值不变；保留「刻完回头验」。
- 新增 `CliffPieceEnclosesRamp(cell, slot)`（复用 `CliffPieceHitsRamp` 的 footprint 遍历）：若该片会把相邻坡道落点的开放出口数降到 0，则跳过该片并 `return true`。

### G. 接缝裁决 `ResolveTerrainSeams()`

插入点 `MapGenMaking.cpp:87`，`RepairCliffPieces()` 之后（仅 LandType 3/4）：

- **R1 占用重建**：用 `cliffStamps_` 重建崖片占用；岸片占用由 `IsoTileTypeIndex ∈ [shorePieces_, shorePieces_+42)` 直接推导（每格都记有同一 piece 编号，`Height` 区分 subcell），无需额外记录。
- **R2 双占用**：若某崖片 stamp 的任一格落在岸片/水族格上（正常应由预检拦住），整片删除（按完整 footprint 清理，不只改 anchor），恢复为镇地/绿地，`kind = OverlapRollback`。
- **R3 裸格填补**：`IsPlaceholderTile` 且 8 邻非空 ≥5 的格，临水补岸片、临崖补崖片单格片、其余补 `greenTileIndex_`；填补后校验 `Height`/`Level`/`SlopeIndex` 与 footprint 完整性。
- 所有修正写入 `seamDefects_` 并 `DiagLog`（沿用 `MapGenMakingSub.cpp:4433` 的日志接口），`kind` 区分 OverlapRollback / BareFill。

### H. 群岛/大陆

- `GenerateArchipelago`（`MapGen.cpp:945`）：保留 `SplitVisibleRectIntoBlocks` 保证散布；在此基础上：块内岛预算从尺寸阶梯取值（1 块大岛 0.9~1.1、1~2 块中岛 0.45~0.7、其余小岛 0.15~0.35），另抽 1~3 个小岛插入随机块间隙；相邻两块都存在且最近间距 ≤4 时，按 45% 概率沿中心连线用 2 格宽 `CarveIsthmus` 连成岛链；随机 1 个小岛中心挖 2~4 格内湖成环礁（挖完依赖其后的 `SmoothWaterBody(0,0)` 自动铺岸）。`GrowPatch` 签名不动。
- `GenerateContinent` / `GenerateTeamContinent`：尾部复用 `MeanderCoastline(0, 2)` 造海湾，并允许 2~3 处「伸入内陆的水道」按同一守卫规则挖出。

### I. 参数（3 个，仅追加字段）

`GlobalMapOptions`（`MapGen.h:388-445`）尾部追加带默认成员初始化器的 3 个 `int`：`cliffMassifs = 3` / `cliffTerraces = 2` / `coastMeander = 60`。在 `RollGlobalOptions`（`MapGenStartpoint.cpp:664+`）末尾由既有值推导、**不新增 `globalRng_` 抽取**：

- `cliffMassifs = clamp(1 + ruggedness / 25, 1, 6)`
- `cliffTerraces = ruggedness >= 70 ? 3 : (ruggedness >= 35 ? 2 : 1)`
- `coastMeander = clamp((waterAmount + ruggedness) / 2, 20, 100)`

读取处统一夹取区间，防止 FA2sp 外部注入越界值。不加 UI / ini 键。

## 架构设计

沿用现有分层：`RandomMapGenerator` 单一类 + 按文件拆分的阶段实现。新文件只新增**成员函数与私有状态**，不引入新类层次、不改 `MapCell` / `MapRegion` / `WorkCell` 布局、不改既有函数签名。唯一接口性新增是只读几何访问器与 footprint 逐格遍历模板。

```mermaid
flowchart LR
    subgraph 既有阶段
      G1[MapGen.cpp 地形/群岛]
      G2[MapGenRiver.cpp 岸线/河湖]
      G3[MapGenMakingSub.cpp 崖/坡]
      G4[MapGenRegion.cpp 区域]
    end
    subgraph 新增 MapGenTerrainShape.cpp
      N1[MeanderCoastline]
      N2[BuildCliffPlateaus + TrimUnwallableCliffRim + EnforceMaxLevelStep]
      N3[RoughenCliffEdges]
      N4[ResolveTerrainSeams + FinalTerrainAudit]
      N5[CoordHash / PickVariant]
      N6[CliffFootprintFits / CliffPieceEnclosesRamp]
    end
    G1 --> N1 --> G2
    G4 --> N2 --> G3
    G3 --> N3 --> G3
    G3 --> N4
    N6 -.落片前置检查.- G3
    N5 -.被 G2/G3 复用.- G2
    N5 -.被 G2/G3 复用.- G3
```

## 目录结构

```
FA2spHDM/
├── MapGenerator/MapGenerator/
│   ├── MapGenTerrainShape.cpp        # [NEW] 新 pass 容器：CoordHash/PickVariant 变体选择器；
│   │                                 #   MeanderCoastline 岸线曲折；BuildCliffPlateaus 多块多级台地；
│   │                                 #   TrimUnwallableCliffRim 可砌墙边界修剪（只削 1 圈）；
│   │                                 #   EnforceMaxLevelStep 一级落差收敛；RoughenCliffEdges 崖线曲折；
│   │                                 #   CliffFootprintFits/CliffPieceEnclosesRamp 落片前置检查；
│   │                                 #   ResolveTerrainSeams 接缝裁决（OverlapRollback/BareFill）；
│   │                                 #   FinalTerrainAudit 终态审计。全部 O(N)，不消耗 rng_，
│   │                                 #   不使用 WaterCliffs 族。
│   ├── MapGen.h                      # [MODIFY] 声明上述成员函数与只读 footprint 访问器；
│   │                                 #   新增 CliffStamp/SeamDefect 与 cliffStamps_/seamDefects_/
│   │                                 #   cliffPieceFail_；GlobalMapOptions 尾部追加
│   │                                 #   cliffMassifs/cliffTerraces/coastMeander（带默认值）。
│   ├── MapGen.cpp                    # [MODIFY] GenerateTerrain:851 前插 MeanderCoastline(0,2)；
│   │                                 #   GenerateArchipelago:945-999 改岛数/尺寸分档/地峡/环礁；
│   │                                 #   GenerateContinent/TeamContinent 加海湾与内陆水道。
│   ├── MapGenRiver.cpp               # [MODIFY] SelectShoreTile:2179 变体改 PickVariant、沿走向推进；
│   │                                 #   edgeRun:2218 增出参 runLen 与长直段锁直片；
│   │                                 #   PlaceIsoTile:2893 增加落片预检与 cliffStamps_ 记录；
│   │                                 #   565 与 1241 前插 MeanderCoastline。
│   ├── MapGenLake.cpp                # [MODIFY] 531 前插 MeanderCoastline(genCode,1)。
│   ├── MapGenMakingSub.cpp           # [MODIFY] PlaceCliffs:4224 失败不中止；PlaceCliffPiece:4285
│   │                                 #   变体改哈希 + 预检 + 单格降级链；ResolveCliffVariant:4462 改哈希位
│   │                                 #   并加邻片去重；CarveRegionRamps:1278 改候选评分与 want 随周长；
│   │                                 #   CarveRampAt:1446 改候选排序。
│   ├── MapGenMaking.cpp              # [MODIFY] MakeRegions:75 分支插入 BuildCliffPlateaus、
│   │                                 #   TrimUnwallableCliffRim、EnforceMaxLevelStep（均在建 region 前）、
│   │                                 #   RoughenCliffEdges（FixCliffLevels 后）、ResolveTerrainSeams
│   │                                 #   （RepairCliffPieces 后）。
│   ├── MapGenStartpoint.cpp          # [MODIFY] RollGlobalOptions 末尾由既有值推导 3 个新参数。
│   ├── MapGenRecalc.cpp              # [MODIFY] 在 RecalculateCellAttributes 之后调用 FinalTerrainAudit。
│   ├── MapGenerator.vcxproj          # [MODIFY] 注册新 cpp（ClCompile）。
│   └── MapGenerator.vcxproj.filters  # [MODIFY] 同上，归入与 MapGenRiver.cpp 相同的筛选器。
├── FA2sp.vcxproj                     # [MODIFY] 在 MapGenRiver.cpp 条目附近追加新 cpp（x86 必须同步，
│                                     #   否则 FA2sp.dll 缺定义链接失败）。
└── FA2sp.vcxproj.filters             # [MODIFY] 同上。
```

## 关键代码结构

```cpp
// [MapGen.h] 新增私有状态
struct CliffStamp { int16_t x, y; int tile; int level; uint8_t w, h; uint64_t mask; };
std::vector<CliffStamp> cliffStamps_;        // 每片一条，供接缝裁决与审计回查
struct SeamDefect { int16_t x, y; uint8_t kind; uint8_t from, to; };  // 1=OverlapRollback 2=BareFill
std::vector<SeamDefect> seamDefects_;
int cliffPieceFail_ = 0;                     // 落片失败但未中止的次数

// [MapGen.h] 只读几何访问器，供新翻译单元使用（不暴露 static 数组）
const IsoFootprint* FootprintForTile(int tile) const;
template <class Fn> void ForEachFootprintCell(const IsoFootprint* fp, int ax, int ay, Fn&& fn) const;

// [MapGen.h] GlobalMapOptions 尾部追加（带默认值，避免任何构造路径未初始化）
int cliffMassifs  = 3;    // 1..6   独立台地数量
int cliffTerraces = 2;    // 1..3   台地台阶层数
int coastMeander  = 60;   // 0..100 岸线曲折强度
```

## 风险与验证

- **硬门槛仅两项**：最终地图「崖片 stamp 覆盖水格或岸片格的片数 = 0」与「WaterCliffs 族 tile 数 = 0」。其余指标（裸格数、4 邻差 >4 数、台地连通块数、CliffSet slot 种类数、坡道落点开放出口数、修剪格数、落片失败数）**只统计报告，不作失败判据**。
- **复现性**：整链仅由 `cfg.mapRngSeed` + 参数决定；新判定全部走 `CoordHash`；原有 `rng_` 抽取保留不删，避免序列位移。
- **双工程**：新增 cpp 必须同时进 `FA2sp.vcxproj`（x86）与 `MapGenerator.vcxproj`（x64）；`/W4` 下不引入新告警。
- **主要风险：边界修剪吃掉台地边缘**。若某张地图台地几乎全部贴着岸带，`TrimUnwallableCliffRim` 会削掉最外一圈。缓解：台地选址时按「4 邻占位格比例」给候选点加权（优先内陆），并在修剪后统计剩余台地面积，低于阈值时改用新的候选点重抽，而不是放宽落片约束。
- **次要风险：降级到 1×1 片后观感偏「碎」**。仅当多格片放不下时触发，且 `kCliffFallbackSlots` 按掩码朝向选择同向单格片，保证接缝方向正确；需在审计里统计降级次数以评估比例。
- **回归自检**：同 seed 连生成两次比对输出 `.map` 的 SHA256；覆盖 Temperate/Snow、内陆/山地、有水/无水、群岛/大陆各固定 seed；观察「长直岸段是否仍有假转角」「崖线直段是否被打断」「坡道落点是否仍被封死」。

## Agent Extensions

### SubAgent

- **code-explorer**
- Purpose: 在改造 `SelectShoreTile` / `PlaceCliffPiece` / `ResolveCliffVariant` 的变体选择时，逐文件清点全部 `roll % 3`、`roll & 1`、`DrawZeroOrOne`、`drawOneOrTwo` 抽取点，以及所有直接引用 `kShoreFootprints` / `kCliffFootprints` 的位置，确保不遗漏、不误改无关随机逻辑。
- Expected outcome: 输出一份带绝对路径与行号的抽取点清单（区分「用于变体选择」与「用于槽位分支」），作为替换工作的唯一依据；改造后再次复核，确认无残留的 `roll` 驱动变体代码。