---
name: rmg-terrain-overhaul
overview: 修复随机地图生成器「水岸×悬崖」接缝处的缺墙/错砖/裸格，并系统性改造岸线、崖线、悬崖块体、坡道与变体选择，让地形走向更曲折、块体更多样、重复结构显著减少；新增不超过 3 个可调参数。
todos:
  - id: seed-params-variant-picker
    content: 新增3个地形参数与确定性变体选择器，并把新源文件注册进两套工程
    status: pending
  - id: seam-arbitration
    content: 修复水岸悬崖接缝：落崖失败不中止、落片冲突降级、新增接缝裁决与WaterCliffs补片
    status: pending
    dependencies:
      - seed-params-variant-picker
  - id: cliff-massifs
    content: 实现多块多级台地与崖线曲折pass，接入MakeRegions的调用顺序
    status: pending
    dependencies:
      - seam-arbitration
  - id: ramp-variety
    content: 改造坡道：候选评分与落点开口度约束、数量随周长、防止被崖壁围死
    status: pending
    dependencies:
      - cliff-massifs
  - id: coast-variety
    content: 实现岸线曲折pass，并把变体去重接入岸片选择、崖片选择与崖片纠正三处
    status: pending
    dependencies:
      - seam-arbitration
  - id: island-variety
    content: 改造群岛为多岛、岛链与环礁，大陆线增加海湾
    status: pending
    dependencies:
      - coast-variety
  - id: build-verify
    content: 用msbuild编译x86与x64两套工程确认0 error，并做同种子复现性自检
    status: pending
    dependencies:
      - cliff-massifs
      - ramp-variety
      - island-variety
---

## 用户需求

优化现有随机地图生成器（`MapGenerator`）的地形质量，解决四类观感与正确性问题，并要求自然度提升：水岸与悬崖**走向更曲折**，尽量不出现长直线。

硬性前提：**悬崖与水完全隔离**——崖片不得与水面相邻，岸片不得与崖片相邻，全程**不使用 `WaterCliffs` 族**。

## 产品概述

面向 FinalAlert2 / FA2sp 的随机地图生成器，生成结果的观感应从「模板化、块状、重复」变为「自然、多变、可复现」。用户已确认：可以完全偏离原版行为（不保留旧算法开关），可新增少量参数（≤3），交付后需做一次编译通过性检查。

## 核心功能

### 1. 水岸 × 悬崖彻底隔离（硬性约束）

- **目标：地图上不存在任何「悬崖片触水」的情况**。崖片 8 邻域内不得出现水格，岸片 8 邻域内不得出现崖片。
- 实现方式是从源头阻断，而不是事后换片：台地选址与生长都强制保留干燥缓冲区；`PlaceCliffs` 前的候选片逐一做触水预检查；已在落崖阶段写入的触水片一律回退。
- **完全不使用 `WaterCliffs` 族**：不读取 `waterCliffsIndex_`，不使用 `kCliffWaterFootprints`，不新增其选择、替换、占用或诊断逻辑；该族在本轮改造中视为不存在。
- 水边原本会形成高台的格，一律压平到与水面同一级（在 region 推导之前完成），因此不会再产生「悬崖落水」的几何。
- 消除岸片与崖片相接处的错砖、缺墙、裸格；单块崖片被坡道或其它片占位时只做局部降级修补，不再导致整条崖线缺失。
- 生成后输出缺陷清单，其中「崖片触水格数」必须为 0。

### 2. 地形走向变化（少直线）

- 海岸线与湖岸线不再长距离笔直前进，会出现小海湾、小岬角、进出交替的自然岸段。
- 崖壁走向同样打破长直线：在长直崖段上插入凸出的崖角与凹进的崖湾，形成进退错落的崖线。
- 新形状必须仍然「有解」：不产生无法铺砖的阶梯接缝、不产生单格宽的危险窄颈。

### 3. 悬崖块体多样性

- 内陆与山地地图不再基本只有一整块高地，而是生成 2~5 块相互独立、大小不一的台地。
- 台地支持 1~3 层台阶式高差，形成「外层缓台 + 内层高地」的多级结构，而不是单一高度的一整片。
- 任意相邻格的高差始终保持在可出图的一级落差，避免出现无法衔接的双级断崖。

### 4. 坡道形态多样化

- 坡道不再固定为「一条直带、两侧坡肩被崖壁包死」的样式。
- 坡道落点必须朝向开阔区域：落点周围要有可通行的出口，拒绝把坡道出口封在崖壁里。
- 同一块台地可挂多条坡道，数量随台地周长增加；坡道朝向优先与上一次不同，避免整图同一朝向反复出现。

### 5. 岸片/崖面去重复

- 长岸线的中段不再周期性重复同一转角图案，长直岸段稳定使用直片变体。
- 同一处转角不再连续复用同一变体，相邻已铺片之间主动避开相同变体。
- 崖面同理：同一段崖壁的三种朝向变体按位置错开分布，纠正阶段不再把同型片反复换到同一格。

### 6. 群岛/大陆形态多样化

- 群岛不再严格「一个网格块一个岛」：岛的数量、尺寸分档（大/中/小）、相对位置都有变化。
- 部分相邻小岛用窄地峡连成岛链，部分小岛中心挖出内湖形成环礁。
- 大陆线增加海湾，避免一条笔直的整段海岸。

### 7. 可调参数

- 新增不超过 3 个地形参数：悬崖台地数量、台地层数、岸线曲折度。
- 每个参数都有合理默认值，不配置也能正常生成；同一随机种子 + 同一参数必须可复现。

## 技术栈

| 项 | 选择 | 说明 |
| --- | --- | --- |
| 语言/标准 | C++20（现有） | `MapGenerator.vcxproj` 与 `FA2sp.vcxproj` 均为 MSVC v143 |
| 目标平台 | Win32 x86（FA2sp.sln）+ x64（MapGenerator.vcxproj） | **同一批 MapGen 源码被两个工程编译**，改动必须双端通过 |
| 随机数 | 现有 `R250Random`（`MapGen.h:161-194` / `MapGen.cpp:108-260`） | 新几何判定改用**无状态坐标哈希**，不额外消耗 `rng_` |
| 构建验证 | `msbuild FA2sp.sln /m /p:Configuration=Release /p:Platform=x86`；`msbuild MapGenerator/MapGenerator/MapGenerator.vcxproj /p:Configuration=Release /p:Platform=x64` | 0 error 为交付门槛 |


## 实施策略

新增一个翻译单元 `MapGenTerrainShape.cpp` 承载全部新 pass（岸线曲折、台地、崖线曲折、接缝裁决、确定性变体选择）；既有文件只做**接入点改造**（呼叫新 pass、替换 `roll % 3`、修复中止/放弃语义）。新文件不得直接引用 `MapGenRiver.cpp` 的文件局部 footprint 表，统一通过头文件声明的 footprint 查询/遍历接口访问。这样既避免把 200KB 级的 `MapGenRiver.cpp` / `MapGenMakingSub.cpp` 继续膨胀，又让回退边界清晰（删除新文件的调用即回到旧行为，但**不设运行时开关**）。

### 管线顺序（关键决策）

```mermaid
flowchart TD
    A[GenerateTerrain 灌水/长岛] --> B[MeanderCoastline 岸线曲折]
    B --> C[SmoothWaterBody 铺岸]
    C --> D[GenerateSpecialTerrain 河/湖<br/>每处水岸前也插 MeanderCoastline]
    D --> E[DecorateWaterTiles + InitRegions]
    E --> F[BuildCliffPlateaus 多块多级台地<br/>强制离水缓冲区]
    F --> F2[FlattenWaterEdgeHighGround 压平临水高地]
    F2 --> F3[EnforceMaxLevelStep 收敛高度差]
    F3 --> G[RebuildRegionBodies / ReseedRegions<br/>CarveRegionRamps 坡道]
    G --> H[FixCliffLevels]
    H --> I[RoughenCliffEdges 崖线曲折]
    I --> J[PlaceCliffs 落崖<br/>逐片触水预检查]
    J --> K[CorrectCliffTiles / RepairCliffPieces]
    K --> L[ResolveTerrainSeams 接缝裁决<br/>触水崖片回退]
    L --> M[FillGreenPlaceholders]
    M --> N[RecalculateCellAttributes + FinalTerrainAudit]
```

顺序上的四个硬约束：

1. **岸线曲折必须在铺岸之前**（`SmoothWaterBody` 之前），否则已铺的岸片与新的水陆边界不一致 —— 这正是现存接缝 bug 的成因。
2. **台地必须在 `RebuildRegionBodies` 之前**，让 region 的 level 从新高程场重新推导，坡道机制无需改基座。
3. **压平临水高地必须在 `RebuildRegionBodies` 之前、台地生成之后**：这是唯一允许「常规降低 Level」的阶段，因为此刻还没有 region/ramp/cliff 依赖该高度；晚于此阶段再降 Level 会破坏 `CliffMask` 与坡道判定。`ResolveTerrainSeams` 的触水回退只允许作为兜底路径降 Level，且必须记为严重缺陷、计入审计失败。
4. **崖线曲折只能"抬"不能"降"**：`PlaceCliffs` 的 pass1 会再跑一次 `CliffPass`，它会把凹陷格 `Level += 4`；只做抬高就不会被它反噬。

### 关键决策与权衡

| 决策 | 理由 | 代价/权衡 |
| --- | --- | --- |
| 变体选择用**坐标哈希**而非 `rng_` | 保持同种子可复现，且不移动 `rng_` 序列（历史教训：一处抽取错位会扩散到整个后续阶段） | 同一格永远同变体，需要靠 `avoid` 参数+走向上下文造变化 |
| 台地生成独立于 `CliffPass` | `CliffPass` 是递归填洼，天然把相邻高地合并成一整块 | 需要在 `PlaceCliffs` 前保证无「双级断崖」，用 `EnforceMaxLevelStep` 兜底 |
| 接缝靠**事后裁决 pass** 而非重排整体流水 | 改动面最小，不动现有 40/42 片映射与 8 位掩码语义 | 治标为主，但配合「岸线先曲折」从源头减少冲突 |
| `PlaceCliffs` 失败不再中止 | 现行为 `break` 会让一次落片失败吞掉整条西北向崖线，是缺墙的最大放大器 | 会多出需要修补的局部，故必须同时落地接缝裁决 |
| **彻底禁止崖片触水**，且完全不使用 `WaterCliffs` | 只要崖片与水相邻就必须选水崖专用美术，而该族本轮明确不做；因此唯一自洽的做法是让悬崖在几何上远离水面，从根本上消除「水崖接缝」这一类问题 | 临水区域的立体感会下降；部分原本靠落水崖片撑起的高台需压平，山地感要在离水更远的位置补回来 |
| 触水处理统一为**崖片退让** | 岸片与水陆边界必须连续，逻辑上不可退让；崖片退让后可恢复为平地/绿地，不产生无效 tile | 会形成「高地边缘离水留一段缓坡」的样式，需要在台地生长阶段就预留缓冲区，避免大面积事后回退 |
| 参数在 `RollGlobalOptions` 末尾**由既有值推导**，不新增抽取 | 不改变 `globalRng_` 抽取序列，避免整图参数错位 | 参数间存在耦合（如 ruggedness 同时影响山丘），需要夹取到合理区间 |


### 性能

- 所有新 pass 均为 **O(N)**（N = 菱形格数），单 pass 常数 ≤ 8 邻域遍历；`ResolveTerrainSeams` 的占用重建只处理 ShorePieces/CliffSet 两类 footprint，仍是 O(N)。
- 离水距离用一次多源 BFS 缓存为每格 1 字节（距离上限截断到 `kCliffWaterBuffer`），台地选址、崖线扰动、坡道选点共用该缓存，不重复 BFS。
- 变体选择为 O(候选数 ≤ 3)，无排序、无分配。
- 新增内存：每格 1 字节 `uint8_t` 冲突标记 + 少量 `std::vector`，最大约 数十字节/格；不触碰 `MapCell` 布局（存档 `[IsoMapPack5]` 写入依赖其字段顺序）。
- 无 N? 全图两两扫描；坡道候选从 100 次随机试探改为 ≤12 个候选评分，**总耗时不升反降**。

## 实现细节（执行要点）

### A. 确定性变体选择（去重复核心）

```cpp
// [MapGenTerrainShape.cpp] 无状态坐标哈希：同格同 salt 恒定，不消耗 rng_
uint32_t CoordHash(int x, int y, uint32_t salt);   // salt 常量区分岸片/崖片/纠正面
// count<=3：先按 hash 取，再与 avoid1/avoid2 比较，命中则顺序前移（确定性重试）
int PickVariant(int base, int count, int avoid1, int avoid2, uint32_t hash);
```

- `SelectShoreTile` 三处 `roll % 3 + base` → `PickVariant(base,3,runPrev,perpPrev,CoordHash(x,y,kShoreSalt))`；两处 `roll & 1` → `CoordHash(...)&1`（去掉白噪声式抖动，改为空间相干）。
- **长直段抑制**：`edgeRun`（`MapGenRiver.cpp:2218`）扩为带出参 `int* runLen, int* lastVariant`，当 `runLen >= 6` 时把候选集收窄到该走向的**直片子集**，长岸线不再周期性插入转角。
- `PlaceCliffPiece`（`MapGenMakingSub.cpp:4285`）所有 `roll % 3` / `roll & 1` 同步替换；`ResolveCliffVariant`（`4462`）的 `drawOneOrTwo` / `DrawZeroOrOne` 改为哈希位，并新增「与相邻已落崖片同 slot 则换下一个」的检查。

### B. 接缝裁决 `ResolveTerrainSeams()`

插入点：`MapGenMaking.cpp:87`，`RepairCliffPieces()` 之后（仅 LandType 3/4 分支）。四条规则：

- **R1 占用重建**：不通过 `(tile, Height)` 猜测锚点。每次 `PlaceIsoTile()` 成功、部分成功或失败都记录统一的 stamp（族别、tile、anchor、Level、footprint、逐格结果）；裁决阶段直接用 stamp 重建 `ShorePieces` / `CliffSet` 占用。现有文件局部 footprint 表通过共享访问接口提供，禁止新翻译单元直接引用 `MapGenRiver.cpp` 的静态数组。
- **R2 双占用格**：同格被岸片与 CliffSet 同时占用时，**崖片无条件退让**：删除该 CliffSet stamp 覆盖的全部格（按完整 footprint 清理，不允许只改 anchor cell），把 anchor 及受影响格恢复为平地/绿地，再按需要补岸片。禁止在此处选择「保留崖片」的路径。
- **R3 裸格填补**：`IsPlaceholderTile` 且 8 邻非空 ≥5 → 临水补现有岸片、临崖**且 8 邻无水**补 CliffSet 单格/兼容片、其余补绿地（`greenTileIndex_`）；填补后重新校验 `Height`、`Level`、`SlopeIndex` 和 footprint 完整性。
- **R4 触水崖片回退（兜底，正常应为 0 次触发）**：遍历全部 CliffSet stamp，任一片的 footprint 格 8 邻域含水即整片回退：清除该片 tile、恢复为平地/绿地、必要时补岸片。由于此阶段 region/ramp 已建立，**不得常规下调 `Level`**；仅当该格已无崖片承载且仍高于水面时，才对该格压平到水面级，并把 `kind` 标为 `SevereWaterCliff` 计入审计失败项。**不读取 `waterCliffsIndex_`、不使用 `kCliffWaterFootprints`、不生成任何 WaterCliffs tile**。若回退后本地块无法成片，可整体退化为平地，不强行凑片。
- 所有修正写入 `std::vector<SeamDefect> seamDefects_` 并 `DiagLog`（沿用 `MapGenMakingSub.cpp:4433` 的既有日志接口）；其中 `kind` 区分「触水回退 / 双占用 / 裸格填补」，供最终审计断言「触水回退残量 = 0」。

### C. 失败传播修复

- `PlaceCliffs`（`MapGenMakingSub.cpp:4224-4231`）：`pass = PlaceCliffPiece(...)` 的 `break` 改为记录失败后继续扫描：`if (!PlaceCliffPiece(cell, -1)) ++cliffPieceFail_;`；pass1 的 `CliffPass` 失败同样改为跳过而非中断。因触水而跳过的片**不计入失败**，单独累计 `cliffWaterContact_`。
- `PlaceIsoTile` 不直接改成“失败后继续写剩余 footprint”。先增加统一 stamp 记录与 footprint 预检查：完整确认当前片可写后再提交；发现阻塞时不写入新格，或清理本次已写入格，避免半片残留。`placed`、返回值和 stamp 逐格状态必须分别记录，不能把 `false` 等同于“没有修改”。`RepairCliffPieces` + `ResolveTerrainSeams` 只处理已明确记录的局部失败。
- 触水判定的优先级高于其它预检查：`CliffPieceTouchesWater` 为真时直接放弃该片并尝试下一个候选 slot，**绝不把带水的 footprint 交给 `PlaceIsoTile`**。

### D. 台地与崖线曲折

- `BuildCliffPlateaus()`：Poisson-disk 选址（最小间距 `mapWidth/6`、`IsWithinUsableArea` 通过），各向异性生长，**只抬不降**（`Level += 4`），只改陆地且 `Level == 0` 且 `IsPlaceholderTile` 的格。
  - **硬性离水缓冲**：先对全图算一次「到最近水格的 4 邻距离」（一次 BFS，O(N)），任何台地格与台地生长候选格都要求距离 ≥ `kCliffWaterBuffer`（默认 3）；缓冲带内的陆地保持 `Level == 0`，永不进入台地。生长时一旦候选越界即停止该方向，不允许穿过缓冲带把台地推向水面。
  - 内圈台地按 `cliffTerraces-1` 层继续 +4，层间留 ≥1 格壳。
  - 最终以连通块扫描确认目标数量；若合并或不足，则缩小/重选候选并限制在 `cliffMassifs` 范围内，不能把目标数量当作无条件保证。
- `FlattenWaterEdgeHighGround()`（新 pass，`BuildCliffPlateaus` 之后、`RebuildRegionBodies` 之前执行）：扫描全图，凡「8 邻域含水且 `Level > 0` 且 `IsPlaceholderTile`」的陆地格，把 `Level` 压回水面级（`0`），并向外扩展到 `Level` 仍高于水面且与水面距离 < `kCliffWaterBuffer` 的格，形成连续缓坡带。此 pass 是**唯一允许常规降低 Level 的位置**（异常兜底见 R4），因为此后 region level、坡道、`CliffMask` 都还没建立依赖。
- `EnforceMaxLevelStep()`：在 `BuildCliffPlateaus()` 与 `FlattenWaterEdgeHighGround()` **两者之后**各跑一次（压平可能产生新的高差）。迭代 ≤4 轮，优先通过抬高中间缓冲格或扩大台地过渡壳层消除 4 邻差为 8；默认不下调已有 Level。只有候选格是本轮新建且尚未参与 region/ramp 计算时，才允许回退其高度，并记录诊断原因，直到稳定。
- `RoughenCliffEdges()`：在 `FixCliffLevels()` 后、`PlaceCliffs()` 前，统计 Level-4 边界直段长度，在 ≥8 的直段上按哈希+`ruggedness` 每隔 4~7 格把一个**外侧低格**抬高 4；抬高候选必须**到最近水格距离 ≥ `kCliffWaterBuffer`**（不是「8 邻不含水」），落地后复查 4 邻差 ≤4。
- `CliffPieceTouchesWater(cell, slot)`（新增，与 `CliffPieceHitsRamp` 同模板，遍历 `IsoFootprint`）：只要该 CliffSet 片任一 footprint 格 8 邻域含水，`PlaceCliffPiece` 直接跳过该片并记录 `cliffWaterContact++`，不进入 `PlaceIsoTile`。这是「禁止崖片触水」的第一道闸门。
  - 两级缓冲的分工：**台地层用 `kCliffWaterBuffer = 3` 的干距离**（保证有空间放完整崖片+过渡带）；**单片层用 8 邻（等价 1 格）硬判定**，因为它直接决定「崖片是否触水」。两者都不允许放宽。

### E. 坡道多样化

- `CarveRegionRamps`（`MapGenMakingSub.cpp:1278`）：随机试探改为「采样 ≤12 个边界点 → `RampLandingScore` 评分 → 按分数降序尝试（同分用 `CoordHash` 定序）」；`want` 改为 `clamp(1 + perimeter/40, 1, 4)`，仍受 `accessibility` 门控。
- `RampLandingScore`：落点 3×3 内属于目标 region 且非占位/非崖的格数 ×2 + 掩码方向数，`owner` 格 ≥6 时重罚（即「被崖壁包住」）；阈值由 `accessibility` 映射到 3..6，低于阈值直接拒绝该候选。落点同时要求离水距离 ≥ `kCliffWaterBuffer`，否则该候选直接淘汰——坡道必然带着崖片，靠近水就会违反「崖片不得触水」。
- `CarveRampAt`（`1446`）：把固定 if 级联改成「生成 (mask → builder) 候选列表 → 与上次所用 builder 不同者优先 → 依序尝试」，几何与 `Level = ownerLevel - n - 1` 写值不变。
- 新增 `CliffPieceEnclosesRamp(cell, slot)`（复用 `CliffPieceHitsRamp` 的 footprint 遍历）：若该片会把相邻坡道落点的开放出口数降到 0，则跳过该片并 `return true`（不中止扫描）。

### F. 岸线曲折 `MeanderCoastline(int genCode, int amplitude)`

显式调用 4 处：`MapGen.cpp:851` 前（amplitude 2）、`MapGenRiver.cpp:565` 前、`MapGenRiver.cpp:1241` 前、`MapGenLake.cpp:531` 前（amplitude 1）。**不放进 `SmoothWaterBody` 内部**，因为 `MapGen.cpp:1697` 的 `SmoothWaterBody(genCode_,1)` 是 `GrowPatch` 的临时铺岸（随后会被回收），不能改其形状。

- 判直边：水掩码 `== 0x22`（东西向水）或 `== 0x88`（南北向水）；在长度 ≥6 的直段中段按 `CoordHash` + `coastMeander` 概率做 1 格「啃入」（陆→水）或「凸出」（水→陆）。
- 守卫：不改 `!IsPlaceholderTile` 的格；不改 `!IsWithinUsableArea` 的格；啃入要求该水格水深 ≥2；改完复查 4 邻连通，避免生成单格窄颈。
- 之后照常执行 `FillStaircaseBends` / `FillUnsolvableShoreCorners` / 两遍 `SelectShoreTile`，保证新形状可解。

### G. 群岛/大陆

- `GenerateArchipelago`（`MapGen.cpp:945`）：保留 `SplitVisibleRectIntoBlocks` 保证散布，但岛数 = `blocks + extra(1..3)`；尺寸分档（1 大 0.9~1.1、1~2 中 0.45~0.7、其余小 0.15~0.35）；相邻块小岛按 45% 用 2~3 格宽 `CarveIsthmus` 连成岛链；随机 1 个小岛挖内湖成环礁。`GrowPatch` 签名不动。
- `GenerateContinent` / `GenerateTeamContinent`：尾部复用 `MeanderCoastline(0, 2)` 造海湾。

### H. 参数（3 个，仅追加字段）

`GlobalMapOptions`（`MapGen.h:388-445`）**尾部**追加带默认成员初始化器的 3 个 `int`（`cliffMassifs=2` / `cliffTerraces=2` / `coastMeander=60`），保证任何构造路径都有确定值；在 `RollGlobalOptions`（`MapGenStartpoint.cpp:730` 之后）由既有值推导、**不新增 RNG 抽取**：
`cliffMassifs = clamp(2 + ruggedness/34, 1, 6)`、`cliffTerraces = (ruggedness >= 70 ? 3 : 2)`、`coastMeander = clamp(waterAmount/2 + ruggedness/3, 20, 100)`。不新增 UI / ini 键。

## 架构设计

沿用现有分层：`RandomMapGenerator` 单一类 + 按文件拆分的阶段实现。新文件只新增**成员函数与私有状态**，不引入新类层次、不改 `MapCell` / `MapRegion` / `WorkCell` 布局、不改任何既有函数签名（`PlaceIsoTile` / `SelectShoreTile` / `CliffMask` 全部保持原样，行为在内部替换）。唯一的接口性新增是只读 footprint 访问器 `const IsoFootprint* FootprintForTile(int tile) const`，用于跨翻译单元查询几何，不暴露任何 `static` 数组本身。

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
      N2[BuildCliffPlateaus + EnforceMaxLevelStep]
      N3[RoughenCliffEdges]
      N4[ResolveTerrainSeams]
      N5[CoordHash / PickVariant]
      N6[FlattenWaterEdgeHighGround]
      N7[CliffPieceTouchesWater]
      N8[FinalTerrainAudit]
    end
    G1 --> N1 --> G2
    G4 --> N2 --> N6 --> G3
    G3 --> N3 --> G3
    G3 --> N4 --> G3
    N7 -.落崖前置检查.- G3
    N5 -.被 G2/G3 复用.- G2
    N5 -.被 G2/G3 复用.- G3
```

所有新函数都在 `MapGenTerrainShape.cpp` 内实现、在 `MapGen.h` 内声明；`MapGenRiver.cpp` / `MapGenMakingSub.cpp` 只保留调用点。涉及 `IsoFootprint` 的部分统一走 `MapGen.h` 里的 footprint 查询接口（`FootprintForTile(tile)` 与 `ForEachFootprintCell(fp, fn)`），新文件不直接引用任何 `static const` footprint 数组。

## 目录结构

```
FA2spHDM/
├── MapGenerator/MapGenerator/
│   ├── MapGenTerrainShape.cpp        # [NEW] 新 pass 容器。实现：CoordHash/PickVariant 变体选择器；
│   │                                 #   MeanderCoastline 岸线曲折；BuildCliffPlateaus + EnforceMaxLevelStep
│   │                                 #   多块多级台地（含离水缓冲）；FlattenWaterEdgeHighGround
│   │                                 #   临水高地压平；RoughenCliffEdges 崖线曲折；ResolveTerrainSeams
│   │                                 #   接缝裁决（仅 ShorePieces/CliffSet，崖片触水一律回退）；
│   │                                 #   CliffPieceTouchesWater；RampLandingScore/CliffPieceEnclosesRamp；
│   │                                 #   FinalTerrainAudit 终态审计（触水/裸格/高度差/WaterCliffs=0）。
│   │                                 #   全部 O(N)，不消耗 rng_，不使用 WaterCliffs。
│   ├── MapGen.h                      # [MODIFY] 声明上述函数 + 只读 footprint 访问器；新增 SeamDefect
│   │                                 #   结构与 seamDefects_/cliffPieceFail_/cliffWaterContact_/
│   │                                 #   shoreRun 状态；GlobalMapOptions 尾部追加
│   │                                 #   cliffMassifs / cliffTerraces / coastMeander（带默认值）。
│   ├── MapGen.cpp                    # [MODIFY] GenerateTerrain:851 前插入 MeanderCoastline(0,2)；
│   │                                 #   GenerateArchipelago:945-999 改为岛数/尺寸分档/地峡/环礁；
│   │                                 #   GenerateContinent/TeamContinent 尾部加海湾调用。
│   ├── MapGenRiver.cpp               # [MODIFY] SelectShoreTile:2179 变体改 PickVariant、edgeRun:2218 增出参
│   │                                 #   与长直段收窄；PlaceIsoTile:2904 增加 stamp/预检查或失败清理；
│   │                                 #   565 与 1241 前插入 MeanderCoastline。
│   ├── MapGenLake.cpp                # [MODIFY] 531 前插入 MeanderCoastline(genCode,1)。
│   ├── MapGenMakingSub.cpp           # [MODIFY] PlaceCliffs:4224 失败不再 break；PlaceCliffPiece:4285
│   │                                 #   变体改 PickVariant + 新增 CliffPieceTouchesWater /
│   │                                 #   CliffPieceEnclosesRamp 前置检查；
│   │                                 #   ResolveCliffVariant:4462 改哈希位并加邻片去重；
│   │                                 #   CarveRegionRamps:1278 改候选评分 + want 随周长；
│   │                                 #   CarveRampAt:1446 改候选排序。
│   ├── MapGenMaking.cpp              # [MODIFY] MakeRegions:75 分支内插入 BuildCliffPlateaus（最前）、
│   │                                 #   FlattenWaterEdgeHighGround（台地后、RebuildRegionBodies 前）、
│   │                                 #   RoughenCliffEdges（FixCliffLevels 后）、ResolveTerrainSeams
│   │                                 #   （RepairCliffPieces 后）。
│   ├── MapGenStartpoint.cpp          # [MODIFY] RollGlobalOptions:730 后由既有值推导 3 个新参数。
│   ├── MapGenerator.vcxproj          # [MODIFY] 注册新 cpp（ClCompile）。
│   └── MapGenerator.vcxproj.filters  # [MODIFY] 同上，归入与 MapGenRiver.cpp 相同的筛选器。
├── FA2sp.vcxproj                     # [MODIFY] 第 396 行附近追加新 cpp（x86 构建必须同步，
│                                     #   否则 FA2sp.dll 缺定义链接失败）。
└── FA2sp.vcxproj.filters             # [MODIFY] 同上。
```

## 关键代码结构

```cpp
// [MapGen.h] 新增私有状态（其余保持原样）
struct SeamDefect { int16_t x, y; uint8_t kind; uint8_t from, to; };
std::vector<SeamDefect> seamDefects_;   // ResolveTerrainSeams 的产出，供 DiagLog 汇总
int  cliffPieceFail_ = 0;               // PlaceCliffs 中失败但不中止的计数
int  cliffWaterContact_ = 0;            // 因触水被放弃/回退的崖片数（最终应为 0 残留）

// [MapGen.h] 隐私常量：崖片/台地到水面的最小干缓冲（格）
static constexpr int kCliffWaterBuffer = 3;

// [MapGen.h] 只读几何访问器，供新翻译单元使用（不暴露 static 数组）
const IsoFootprint* FootprintForTile(int tile) const;

// [MapGen.h] GlobalMapOptions 尾部追加（带默认值，避免任何构造路径未初始化）
int cliffMassifs   = 2;    // 1..6  独立台地数量
int cliffTerraces  = 2;    // 1..3  每个台地的台阶层数
int coastMeander   = 60;   // 0..100 岸线曲折强度
```

## 风险与验证

- **复现性**：整链只由 `cfg.mapRngSeed` + 参数决定；新判定全部走 `CoordHash`，不移动 `rng_` 序列。
- **双工程**：新增 cpp 必须同时进 `FA2sp.vcxproj`（x86）与 `MapGenerator.vcxproj`（x64），否则一边链接失败。
- **编译门槛**：两套 msbuild 均 0 error；`/W4` 下不引入新的 C4100/C4189 级告警。
- **禁止项自检（硬门槛）**：最终地图中「CliffSet 片任一 footprint 格 8 邻含水」的数量必须 **= 0**；「WaterCliffs 族 tile 数量」必须 **= 0**；「岸片与崖片 8 邻直接相接」的数量必须 **= 0**。这三项任一不为 0 即视为未完成，不能靠放宽阈值通过。
- **回归自检**：同 seed 连生成两次，比对输出 `.map` 的 SHA256 相等；Temperate/Snow、内陆/山地、有水/无水、群岛/大陆各取固定 seed。每张另统计「孤立裸格数 = 0」「无效 tile/残缺 footprint 数 = 0」「不同 CliffSet slot 使用种类」「台地连通块数尽量落在 [2,5]」「4 邻高度差超过 4 的数量 = 0」「坡道落点开放出口 ≥ 1」「生成耗时」。审计必须在 `FillGreenPlaceholders()` 后的 `RecalculateCellAttributes()` 之后执行。
- **观感验收**：临水区域允许出现「高地→缓坡→岸→水」的过渡带，这是禁止崖片触水的必然代价；需确认过渡带不会退化成大片纯平地，否则调大 `cliffMassifs`/向内陆偏移台地中心来补偿。
- **主要风险：崖线被离水缓冲切碎**。`kCliffWaterBuffer = 3` 会让沿海与湖周的台地边缘大量退出，可能出现「崖线断成一截截」。缓解手段：台地选址时按离水距离给权重（优先内陆）、缓冲带内允许 `Level = 0` 的平地缓坡、必要时把该参数降到 2；但**不允许**为了观感把崖片放回水边。若某张地图无法在缓冲约束下形成有效台地，允许该图**完全不生成悬崖**，而不是降低约束。