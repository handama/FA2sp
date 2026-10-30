# FA2 随机地图生成器与原版行为对照及多样化设计

日期：2026-10-23

## 0. 文档范围与前提

本文整理两项结论：

1. 项目内 `MapGenerator`（FA2 集成版，下称 **A**）与 `RandomMapGen`（下称 **B**）的核心逻辑差异。
2. 在保留两者优势的前提下，如何做一个地形变化更多样、悬崖与海岸更自然的生成器。

前提：

- **B 是原版行为的完美复刻**，本文把 B 当作原版语义的基准；不再讨论“谁更接近原版”，只讨论 A 相对原版的偏离。
- 忽略 FA2 适配层带来的表面差异（INI 读取、宿主 TMP 注入、UI、日志等）。
- A 的 `fa2sp` 分支本身只做了 INI 源替换、宿主数据注入和显式尺寸覆盖，没有改生成算法；真正的偏离在基础移植层。

参考仓库：

- A：`https://github.com/handama/MapGenerator`，分支 `fa2sp`
- B：`https://github.com/Topo-RA2/RandomMapGen`

---

## 1. 结论摘要

两者同源：都以原版 `sub_598960` 的阶段链为骨架，R250 随机数、菱形坐标、`W'=W+4 / H'=H+12`、区域 400 格下限、Tiberium 预算公式、高度噪声、树预算等大量细节一致。

差异的本质：

- **A 是“函数级反编译移植 + 产品化整形”**：函数结构、地址注释、RNG 调用顺序贴着原版，但叠加了一批 port-only 修形和玩法增强。
- **B 是“行为级 conformance core”**：用展开源码哈希和原版 `.map` 字节做门禁，行为可信、可差分。

一句话概括：**A 的结构更像原版，B 的行为更像原版。**

A 相对原版的偏离集中在四类：

1. 输入契约：地图 Seed、隐藏参数抽取、参数区间与调参。
2. 玩法保证：出生点连通性、科技建筑平坦围裙、矿/科技净场、群岛矿柱。
3. 事后整形：崖片修补、ramp 清理、岸线填角、树清理。
4. 阶段组织：区域构造、LAT/surface 路径、特殊地形记账模型、最终属性重算。

---

## 2. A 相对原版的核心偏离

### 2.1 输入与随机数契约

这是影响最大的一层，因为它会让后续所有阶段整体错位。

#### 2.1.1 地图 RNG 的种子语义

- A：`GenerateMapBody()` 中 `rng_.Seed(cfg.mapRngSeed)`，默认 `mapRngSeed = 0`；注释认为原版在 `0x58B770` 用常量 0 播种。
  - 位置：`MapGenerator/MapGenerator/MapGen.cpp:704-773`
- B/原版：`generate()` 直接 `NativeRandomizer rng(options.seed)`；`game-native` 模式用最后一次抽出的 16 位 `Seed` 作为地图 RNG 种子。
  - 位置：`src/native_generator_detail/pipeline.inc:23`、`src/native_game_options.cpp:194-202`

**结论：A 的界面 Seed 默认不驱动地形，原版则驱动。** 这是最根本的语义偏离。A 只有在把 UI 的“地形主体种子”手动填成派生 Seed 时才可能对齐。

#### 2.1.2 全局选项抽取顺序

- A：在抽隐藏选项前，先抽了 5 个值：`flag010`、`n3`、`value020`、`value018`、`value03C`，然后才抽 `WaterAmount`、`Ruggedness`、`UrbanPresence`、`Accessibility`、`RegionSize`、`TiberiumLayout`、`Vegetation`、`Seed`。
  - 位置：`MapGenerator/MapGenerator/MapGenStartpoint.cpp:664-734`
- B/原版：从 `randomizationSeed` 直接抽 8 项隐藏选项，没有这 5 次额外抽取。
  - 位置：`src/native_game_options.cpp:194-202`

**结论：A 多消耗 5 次全局 RNG，且 `n3` 进入后续逻辑；同一输入下派生出的水量、可达性、Seed 全部不同。**

#### 2.1.3 隐藏参数区间表的索引与调参

- A 用随机抽出的 `n3` 索引水量/可达性/区域尺寸表，而不是 UI 选择的环境。
- B/原版用 `terrainType` 索引，且山地 `Accessibility` 是原版 `0..20`。
- A 还主动改了两行：
  - Inland `Accessibility`：`0..100` → `35..100`
  - Mountainous `Accessibility`：`0..20` → `30..55`

A 的注释写明这是用户调参，`0/1/2` 保持不变。

**结论：水量/可达性/区域尺寸的分布不同，且因 `RandomRanged` 是拒绝采样，区间变化会让后续整条 RNG 流错位。这是 A 与原版行为差异的第二大来源。**

#### 2.1.4 浮点与数值复刻精度

- A 的高斯用 `std::log` + `std::sqrt`，`RandomFloatRange` 用普通 double 运算。
  - 位置：`MapGenerator/MapGenerator/MapGen.cpp:209-283`
- B 显式复刻 x87 PC53 / RC_CHOP，并使用近似 sqrt/atan 查表。
  - 位置：`src/randomizer.cpp:367-382`、`src/randomizer.cpp:399-533`

平时只差 1 ULP，但高斯驱动河流角度、宽度、山丘噪声，临界值处会分叉并级联到整张图。

### 2.2 地图结构与玩法层

#### 2.2.1 区域模型

- A：
  - `InitRegions()` 忠实复刻 `sub_58CF90`：只从水族/绿地格播种，DFS 要求同 `Level`、同 family，<75 格回滚。
  - 出生阶段再用 `Passable + GetMoveError == 参考值` 重建区域。
  - 位置：`MapGenerator/MapGenerator/MapGenRegion.cpp:195-217`、`MapGenerator/MapGenerator/MapGenStartpoint.cpp:2504-2560`
- B/原版：
  - `buildPassableRegions()` 走 base-zone flood（passability、`|level 差|<2`），按 Normal 移动类筛选，再 8 邻泛洪成区域，最后 `max(400, 0.03WH)` 过滤，并做相邻区域合并。
  - 位置：`src/native_generator_detail/regions.inc:760-970`

**结论：区数、区大小、出生配额、矿配额都会不同。**

#### 2.2.2 出生点

- A：在 vanilla 选点之后叠加了 `EnsureStartingPointsConnected()` 和三个 relocator：
  - 群岛：一岛一点
  - 团队大陆：分摊到两块最大陆地
  - 大陆/内陆/山地：强制陆路连通，可跨高程
  - 位置：`MapGenerator/MapGenerator/MapGenStartpoint.cpp:2210-2245`
- 原版：只有最远点采样 + 区域配额，允许出生点彼此不连通、不强制同一高程平面。

**结论：A 会直接改写出生点坐标，是最大的玩法级改动。这些函数不消耗 RNG。**

#### 2.2.3 科技建筑

- A：
  - `LandType == 0`（群岛）整个阶段直接 `return`。
  - 先要求 1 格平坦围裙，失败再多采样 100 次。
  - 类型读 rules `NeutralTechBuildings`。
  - 位置：`MapGenerator/MapGenerator/MapGenTech.cpp:56-93`、`MapGenerator/MapGenerator/MapGenStartpoint.cpp:3047-3077`
- 原版：
  - MapType 0 有单独的 zero-quota 逐区分支，仍会放科技。
  - 没有平坦围裙。
  - 类型是原版固定 7 种。

**结论：科技建筑数量、位置和之后的所有 RNG 都会不同；“群岛是否放科技”上 A 与原版直接冲突。**

#### 2.2.4 Tiberium / 矿

- A：
  - 矿田避开 18x18 出生净场和科技建筑地基。
  - 群岛矿柱改由 `PlaceArchipelagoOrePillars()` 等量放置。
  - 首格 TIBTRE 之后仍写矿。
- 原版：
  - 只避开 400 格 spawn exclusion。
  - 首格 TIBTRE 会清掉该格 overlay。
  - 矿田内仍随机撒树。

**结论：矿的分布、数量、矿柱位置都会不同。**

#### 2.2.5 出生/矿净场

- A：400 格出生保护区 + `6x6` 出生净场 + `18x18` 矿区净场 + 科技建筑地基外扩。
- 原版：统一的 `spawnExclusion` 400 格 key 集，贯穿高度、树、科技、矿各阶段，没有额外矩形。

### 2.3 事后整形（A 的 port-only 改动）

以下均为 A 明确标注 `port-only` / `移植侧` 的改动，原版没有：

1. `RepairCliffPieces()`：补被吞掉的崖片。
   - `MapGenerator/MapGenerator/MapGenMaking.cpp:87`
2. `RemoveCliffsOverRamps()`：清掉骑在 ramp 上的崖墙。
   - `MapGenerator/MapGenerator/MapGenHills.cpp:1143-1162`
3. `FillStaircaseBends()` / `FillUnsolvableShoreCorners()`：把对角水角填回陆地。
   - `MapGenerator/MapGenerator/MapGenRiver.cpp:1486-1492`
4. `CarveRampAt()` 的“回头验”回滚 + `CarveRegionRamps()` 的 ramp 发放调参。
   - `MapGenerator/MapGenerator/MapGenMakingSub.cpp:1363-1371`、`1461-1471`
5. `PruneTerrainTrees()`：最终属性重算后再剔树、清 overlay。
   - `MapGenerator/MapGenerator/MapGenLAT.cpp:1078-1220`
6. `MarkTechBuildingProtection()`、坡面合并守卫、悬崖边守卫。
   - `MapGenerator/MapGenerator/MapGenHills.cpp:110-152`、`1092-1125`、`950-989`

这些都会改变崖/坡/水陆边界/树分布，属于产物级偏离。

### 2.4 阶段组织与输出

#### 2.4.1 LAT / 地表 / 植被

- A：固定执行 `sub_5A38C0 → sub_5A3AE0 → 密度复位 → sub_5A4280`，包含 LAT blob、第一轮树 patch、overlay 168..177、第二轮树 patch、Rocks。
  - 位置：`MapGenerator/MapGenerator/MapGenLAT.cpp:109-115`
- B/原版：按 theater 走 rich/simple，再单独 `placeTrees`、`placeSurfaceGrass`。
  - 位置：`src/native_generator_detail/height_surface.inc:848`、`src/native_generator_detail/trees.inc:398`

**结论：RNG 顺序和雪地/温带路径不同；A 的两轮树 patch + rocks 与 B 的 rich/simple 分支不能同时等价。**

#### 2.4.2 特殊地形记账模型

- 底层都是同一组例程：`0x59D510`、`0x59E740`、`0x59C920`；命名不同（A 叫 river/delta/lake，B 叫 cliff line/plateau/ore chain），不算逻辑差异。
- A 直接写 `MapCell` + `genCode_` 回滚；B 用 `IsoTileOverride` + zone/scratch 工作区 + 快照回滚。
- A 的 `PlaceCliffs()`（`0x578E60`）+ `CorrectCliffTiles()` 在 `MakeRegions` 里统一落崖；B 在区域边界 `0x590970` 成对放崖，再走 `calculateNativeFlatCellLevels()`、`randomizeNativeCliffTileVariants()`、最终 `rebuildCliffPieceTiles()`。

**结论：原料相同，但落崖/回滚/区域联动的实现路径不同，最终崖-坡-水拓扑会有结构差异。**

#### 2.4.3 最终属性重算

- A 跑 4 次 `RecalculateCellAttributes()`，最后再 `PruneTerrainTrees()`，并且会把没有 TMP 帧的格清成 `0xFFFF / Height=0`。
- B/原版在 final 阶段按 TMP slot 推导 LandType，并单独做 `CliffBackImpassability` 六邻处理。
  - 位置：`src/native_generator_detail/pipeline.inc:561-628`

#### 2.4.4 输出层

- A：LF 换行、缺 `[SpecialFlags] / [Ranking] / [Digest] / [AI]`、`[Lighting]` 只有 5 个 key、IsoMapPack5 只写存在的 slot，另出 `radar_preview.png`。
  - 位置：`MapGenerator/MapGenerator/MapGenMapFile.cpp:640-1150`
- B/原版：CRLF、完整 section、整 display 矩形补空、`[Digest]`、699/700 回家点。
  - 位置：`src/map_writer.cpp:1272-1298`、`1600-1637`

---

## 3. 明确不算核心差异的部分

以下只是实现方式或命名不同，按 B=原版的前提，不应算作行为差异：

- R250 的 `Seed / Next / RandomRanged / Unit` 算法。
- 菱形坐标、`CellIterator` 顺序、`CellExists`。
- 尺寸插值表、`W'=W+4 / H'=H+12`、400 格下限。
- flood 的最小堆、邻居顺序、fringe 提交时机。
- Tiberium 预算公式、高度噪声公式、树预算公式、区域 `max(400, 0.03WH)` 阈值。
- `GenerateRiver` vs `placeCliffLine`、`GenerateDelta` vs `plateau`、`GenerateLake` vs `ore chain` 的命名。
- `fa2sp` 分支的 INI 源替换、宿主数据注入、显式尺寸覆盖。

---

## 4. 结合两者优势的多样化生成器设计

### 4.1 分工原则

不要直接把 B 的代码搬进 A。更合理的分工：

- **B 继续做冻结的原版基准与验证器**。B 的文档明确要求新策略不要接进 `NativeMapGenerator` 的 RNG 和阶段顺序；它的价值是“可复现、可差分、字节级可信”。
- **A 做可扩展的产品壳**：FA2 集成、宿主 INI/TMP 数据、repair/polish 层、UI 和玩法保证。
- **新的多样性能力放在两者之外的独立 macro-shaping 层**：输入 `MapSeedOptions`，输出“海岸距离场 / 高度场 / 地貌省 / 特征列表”，A 和 B 都能消费它做对照。

### 4.2 总体架构

```text
seed
 ├─ vanilla stream (B 语义)  → 基础地图 / 回归对照
 ├─ macro stream             → 海岸 SDF、构造高度场、地貌省、特征语法
 ├─ feature stream           → 湾/岬/沙嘴/台地/峡谷等实例参数
 └─ detail stream            → 岸片/崖片的变体选择
        ↓
  constrained vanilla synthesis (A 的现有阶段)
        ↓
  grammar + repair/polish (A 的 port-only 层 + B 的 rebuildShore/CliffPieceTiles)
        ↓
  evaluator (B 的 map_evaluation + 新增多样性指标) → 择优/重采样
```

### 4.3 为什么现在会重复

现有实现（无论 A 还是原版）的重复感来自五个结构性原因：

1. **单尺度随机**：只有一条 RNG、均匀分布，没有大尺度结构；地形是局部贪心堆出来的。
2. **网格化播种**：群岛按可见矩形切块，每块中心长一个岛，布局天然重复。
3. **海岸是局部规则平滑**：`SmoothWaterBody` 的四趟模板只看 8 邻居，没有全局曲率/朝向控制，容易 stair-step，岸片反复用同一批。
4. **悬崖跟着区域边界走**：区域由 passability/level 泛洪得到，`PlaceCliffs` 再用固定 mask + 随机 0..5 选片，缺少构造线，容易长直墙和重复转角。
5. **没有全局评价与拒绝**：第一张图直接采用，没有“多样性分数”来淘汰模板化结果。

解决思路：把“大尺度形状控制”和“局部瓦片合法性”分开——用场/语法决定形状，用约束系统决定瓦片。

### 4.4 海岸自然化

#### 4.4.1 海岸距离场（SDF）

在菱形格上（或先在 2x 方形网格算再采样）构造：

```text
SDF(p) = min_i( anisotropic_distance(p, seed_i) / radius_i )
       + warp_fbm(p) - threshold
```

- `seed_i` 用 Poisson-disk / 蓝噪声撒，而不是矩形块中心；半径和长轴方向随机，避免群岛按网格重复。
- `warp_fbm` 用 domain warping（用另一层 fBm 扰动采样坐标），避免椭圆/圆形岛。
- 大陆型用一个大的基础 blob + 多个次级 blob；群岛型提高 seed 数量、降低 threshold。

#### 4.4.2 海岸侵蚀 CA

对 SDF 阈值化后，跑若干轮“波浪侵蚀/沉积”：

- 统计每个海岸格在半径 R 内的水格比例，作为暴露度。
- 暴露高的陆地格按概率侵蚀， sheltered 的水格按概率沉积。
- 加 longshore drift：沿当地岸线切向把沉积物搬向下游，形成沙嘴、障壁岛、潟湖。

这比单纯调 flood 优先级更能产生“岬—湾—沙嘴”的自然序列，而不是一圈圈相似的凸起。

#### 4.4.3 曲率感知的岸片选择

不要再用“8 邻居 mask → 随便抽一个变体”。改成：

```text
(land/water 8-neighbor mask, 有符号曲率 bin, 岸线朝向 bin, theater)
    → 一组合法岸片变体 → 按权重抽
```

- 用 marching squares 提取海岸折线，计算每段的有符号曲率，分凸岸/凹岸/直岸。
- 凸岸优先用“岬角/礁石”类变体，凹岸优先用“湾/沙滩”类。
- 用 Wang tile / 边匹配约束保证相邻岸片接缝合法。
- 每个格再用 `hash(seed, x, y)` 做微抖动，避免同一变体连片。

B 的 `shore_pieces.cpp` 已有岸片模板和合法性表，可直接作为变体目录；A 的 `SmoothWaterBody`（`MapGenerator/MapGenerator/MapGenRiver.cpp:1441`）保留为 fallback/修复层。

#### 4.4.4 海岸特征语法

特征库中每个特征是一个局部 SDF/高度修改算子：

- 湾（bay）、岬（cape）、沙嘴（spit）、连岛沙洲（tombolo）、潟湖（lagoon）、障壁岛（barrier island）、峡湾（fjord）、三角洲（delta）、海蚀柱（sea stack）。

在海岸线上按 Poisson 采样放特征，参数（长度、朝向、开口宽度、曲折度）逐实例随机；放置后用侵蚀 CA 再跑 1-2 轮收尾。这样大尺度轮廓由“特征组合”决定，而不是同一种 flood 形状反复出现。

### 4.5 悬崖自然化

#### 4.5.1 构造高度场

在 vanilla 高度阶段之前先算一个 macro height field：

```text
H = ridged_multifractal(p) * mountain_mask
  + plateau_mask(p) * plateau_height
  + warp_fbm(p)
  + hydraulic_erosion / thermal_erosion
```

- ridged noise 生成山脊线，避免各向同性噪声的“馒头山”。
- plateau/mesa mask 用 warped Voronoi 或大尺度噪声生成台地。
- droplet hydraulic erosion 刻出沟谷、冲积扇。
- thermal erosion 生成碎石坡（talus）。
- 然后量化到 RA2 的 Level 步长（4）：`L = round(H/4)*4`，只有跨级差才落崖。

#### 4.5.2 等高线追踪 + 崖线语法

- 对 `H` 在 `L` 的等值面上跑 marching squares，得到崖线折线。
- Douglas-Peucker 简化后用 fBm 做小幅扰动，避免机械直线。
- 按段分类：直崖、凸崖（岬角）、凹崖（凹谷）、鞍部。
- 每段用一个“崖相”模板：escarpment / mesa / butte / canyon / amphitheater / terrace / hogback。
- 崖片选择：`(高/低邻居 mask, 段曲率, 段朝向, 高度差 4/8/12)` → CliffSet 合法变体；用 Wang tile 约束转角。

这比 A 现在“区域边界上按 mask 抽 0..5”的方式多了一层构造方向，长直墙会被鞍部和凸凹段打断，转角也不会全是同一种 90 度片。

#### 4.5.3 Ramp 与连通性

- 在等高线的鞍部、低曲率段、或两区域之间的最低势垒处找 ramp 候选。
- 复用 A 的 `CarveRegionRamps()` / `CarveRampAt()`，但候选从“区域边界随机点”换成“等高线鞍点 + 势垒最小点”。
- 保留 A 的 `EnsureStartingPointsConnected()` 作为最后兜底，但让 ramp 先生成，减少“强行拉平/搬点”的比例。

B 的 `cliff_pieces.cpp` 提供崖片模板、sub-tile 映射和 `rebuildCliffPieceTiles()`，可直接作为最终合法性重建；A 的 `RepairCliffPieces()` / `RemoveCliffsOverRamps()` 作为修补层保留。

### 4.6 增加地形变化多样性的系统性手段

1. **世界原型采样**：先抽一个 archetype，再生成。
   - 群岛、大陆、内陆海、峡湾海岸、Canyonlands、台地高原、海岸山脉、三角洲湿地等。
   - 每个 archetype 只改 macro 参数（seed 数、SDF 阈值、侵蚀强度、台地比例、崖密度、province 数），不改核心算法。
2. **地貌省（province）**：用 warped Voronoi 把地图分成 3-6 个省，每省有独立的 ruggedness / cliff density / coast style / vegetation；在边界做带噪声的混合。这样一张图内部就有区域差异，而不是全图一个统计分布。
3. **多 RNG 流**：`base / macro / feature / detail` 分开播种（`hash(masterSeed, streamId)`）。这样调多样性参数不会破坏基础地图的复现，也方便 A/B 差分。
4. **蓝噪声放置**：岛、崖相、矿、树、岩石都用 Poisson-disk，而不是均匀随机或网格；显著降低“等距重复”。
5. **Hash 抖动 + Wang tile**：每个格的瓦片变体用 `hash(seed, x, y)` 选，配合边匹配约束，避免同变体连片。
6. **生成-评分-择优**：
   - 用固定子种子生成 K 张（K=4-8）。
   - 用 B 的 `map_evaluation.cpp` + 新增指标打分：
     - 海岸分形维数 / 曲率熵
     - 崖线朝向直方图熵
     - 岸片/崖片 bigram 熵（重复度）
     - 特征数量与分布均匀度（Poisson 检验）
     - 自相关/对称性（检测模板化）
   - 取最高分；失败则换子种子重来。全过程确定性，因为 K 和种子序列固定。

### 4.7 代码接入点

| 目标 | A 侧入口 | B 侧可复用 |
|---|---|---|
| 海岸宏观形状 | `GenerateTerrain()` / `GenerateArchipelago()` / `GenerateContinent()` / `GrowPatch()`（`MapGen.cpp:797`、`941`、`1505`） | `shore_pieces.cpp` 合法性表 |
| 海岸局部平滑/岸片 | `SmoothWaterBody()`（`MapGenRiver.cpp:1441`） | `rebuildShorePieceTiles()` |
| 悬崖主生成 | `MakeRegions()` / `PlaceCliffs()` / `PlaceCliffPiece()`（`MapGenMakingSub.cpp:4181`） | `cliff_pieces.cpp`、`rebuildCliffPieceTiles()` |
| 高度场 | `CreateHills()`（`MapGenHills.cpp:73`） | `smoothHeightsAndAssignSlopes()` 的 x87 数值实现 |
| 地表/树/岩石密度 | `CreateLATs()`（`MapGenLAT.cpp:109`） | `placeSurfaceAndVegetation()` / `placeTrees()` |
| 出生点兜底 | `EnsureStartingPointsConnected()`（`MapGenStartpoint.cpp:2210`） | - |
| 回归/差分 | 阶段快照 | `stage_report.inc`、`native_trace`、`map_evaluation.cpp` |

推荐接入方式：

- 把 macro-shaping 做成独立模块，输出 `CoastField / HeightField / ProvinceMap / FeatureList`。
- A 在 `GenerateTerrain()` 之前调用它，把 SDF 作为 flood 的附加势能项（`priority += lambda * SDF`），而不是替换 flood。
- 在 `CreateHills()` 之前把 macro height field 注入，vanilla 噪声只作为细节叠加。
- 在 `PlaceCliffs()` 之前用等高线生成“候选崖线 mask”，`PlaceCliffPiece()` 只在候选带上工作。
- 最后用 B 的 rebuild + A 的 repair 做合法性收尾。

这样既保留 A 的 FA2 集成和玩法保证，也保留 B 的原版语义作为可对照的底图。

### 4.8 分阶段实施建议

- **Phase 0：先修输入契约**。把 A 的地图 Seed、隐藏参数区间、Accessibility 调参和 B 对齐，否则后面任何多样性都无法做 A/B 差分。
- **Phase 1：只加场，不改算法**。生成 SDF/HeightField/Province 并可视化，验证确定性和性能；A 仍走原流程。
- **Phase 2：海岸**。SDF 偏置 flood + 侵蚀 CA + 曲率岸片 + 海岸特征语法；用 B 的岸片表做合法性校验。
- **Phase 3：悬崖**。等高线驱动的崖线 + 崖相语法 + 鞍部 ramp；用 B 的崖片表做最终重建。
- **Phase 4：多样性与择优**。多流 RNG、蓝噪声、province、generate-and-score；在 FA2 UI 暴露“海岸风格 / 崖密度 / 地貌省数 / 特征频率”几个旋钮。

### 4.9 风险与约束

1. **RA2 瓦片合法性**：任何新海岸/悬崖形状都必须映射到合法 tile；用 B 的目录和 `rebuild*PieceTiles()` 做最终校验，不能自由造形状。
2. **确定性**：多流 RNG、固定迭代次数、避免 `unordered_map/set` 遍历顺序进入生成结果；保留 B 的阶段快照/哈希。
3. **性能**：等高线追踪、侵蚀和 K 候选评分要做粗网格、缓存和上限（K=4-8）；FA2 是 x86，B 的原生 x87 helper 需要 x86 构建或替换。
4. **玩法**：出生点必须连通/公平，矿与科技不能被新地形埋掉；A 的连通性兜底和净场逻辑保留。
5. **Mod 兼容**：不同 theater 的 tile 集合不同，变体选择必须由 INI/TMP catalog 驱动，不能硬编码 tile index。

---

## 5. 优先级建议

如果目标是“尽快看到更自然的海岸/悬崖”，建议顺序：

1. 先做 **Phase 0**（种子与参数契约对齐），否则无法判断改进是否来自新算法。
2. 再做 **海岸 SDF + 侵蚀 CA + 曲率岸片**，因为海岸是玩家第一眼看到的部分，收益最大。
3. 然后做 **构造高度场 + 等高线崖线**，同时用 A 的 ramp/repair 层兜底。
4. 最后做 **generate-and-score**，用指标自动淘汰模板化结果。

如果目标是“恢复原版 1:1”，则应反向操作：先回退 A 的输入契约（种子、5 次额外抽取、区间索引与 Accessibility 调参），再处理出生点/科技/矿/区域，最后逐项核对 port-only 整形与输出层。
