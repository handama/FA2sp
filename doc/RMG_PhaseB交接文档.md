# FA2 随机地图生成器 Phase B 交接文档

日期：2026-10-25
范围：悬崖与河岸解耦、形状多样性、微观变化、多层/凹坑、生成性能、坡道旁 `C22→C13` 错片

## 0. 一句话现状

六项需求均已落到代码并重新构建 `Release/FA2sp.dll`（x86 Release）。三组专项回归与宿主单元测试通过；**但截图报告的两个坐标未能在独立夹具中复现原始错片布局，画面效果仍需用户在编辑器复核**。

## 1. 仓库状态

- 仅修改子模块 `MapGenerator` 的 6 个文件；父仓库与 `FA2pp` 均未改动。
- **未 commit、未 push**。`.codebuddy` 未动。
- 父仓库工作区干净，`MapGenerator` 工作区 = 本轮全部改动。

| 文件 | 净变化 | 作用 |
|---|---|---|
| `MapGenerator/MapGenTerrainShape.cpp` | +707 | 形状/多层/凹坑、退岸、宽度与布局预检、岸侧坡道、性能缓存 |
| `Tests/TerrainTests.cpp` | +354 | 12 个新/改回归 + 计时夹具 |
| `MapGenerator/MapGenHills.cpp` | +74 | `RemoveCliffsOverRamps` 子格高度判定、C8 双列、坡顶接缝、分组索引 |
| `MapGenerator/MapGenRiver.cpp` | +31 | `CliffSubCellZ`、C8 双列（Repair/Trim）、同族交叠继续铺、方向归一化 |
| `MapGenerator/MapGen.h` | +12 | 新接口、缓存指针、计数器 |
| `MapGenerator/MapGenMaking.cpp` | +2 | 退岸前移、岸侧坡道接入 |

合计约 +926 / ?254。`Release/FA2sp.dll` 已按 x86 重新构建。

## 2. 验证边界（重要，勿外推）

**仅验证 x86/Win32**，用户明确不要求 x64。`Tests/RunTerrainTests.ps1` 默认平台已是 `Win32`。

已通过：

- `RMG_TEST_CASE=terrain-variety`
- `RMG_TEST_CASE=initial-integration`
- `RMG_TEST_CASE=cliff-performance`
- 宿主单元测试 `Scripts/RunUnitTest.bat`：**27/27**

未运行 / 不成立：

- **默认全量地形回归（不设 `RMG_TEST_CASE`）未在本轮最终代码上重跑**，其中含水量配额 `WaterQuota` 与长坡道组。不得声称"全量通过"。
- 用户种子 `794160468 / 748800788`、`100×100`、水 `20`、悬崖 `100` 的 `(96,91)`、`(100,156)`：**没有复现出截图中的原始错片布局**（夹具中两点分别为全平与 `C38` 基线，无坡道冲突）。当前只证明了同类几何的合成用例通过。
- 该种子的计时夹具输出 `riverbank placed=0`：岸带未找到合法坡道落点，所以"沿河悬崖出现坡道"**尚未在该种子实证**。

## 3. 需求 → 实现对照

| 需求 | 实现 |
|---|---|
| 悬崖不再完全贴着河走，可随机远离，保留原最近距离 | `CoastalCliffClearance`：`3 + min(15, (noise+64)*15/128)`，尺度 64，实际范围 **3..18**，相邻格差 ≤1（连续过渡，不是逐格白噪声） |
| 岸侧有机会放悬崖斜坡 | 新增 `PlaceRiverbankRamps()`：8 邻 BFS 到水/岸的 Chebyshev 距离场选锚点，仍走 `StraightRampAt` 全套走廊+Builder 矩形校验 |
| 不只圆形/半环，要有长条、十字、Z、T 等，且不要硬编码字母 | 底座改为哈希叶并集 + 域扭曲，主峰随机 30..41 半径、可带长轴偏移；形状由连续噪声+叶并集产生，**无字母模板** |
| 多片悬崖融合成一片 | 底座允许重叠融合；候选按 4×4 桶保留若干备选，`usable` 仍按完整轮廓逐格检查 |
| 微观更少直来直去 | 轮廓扰动幅度按层数分档（多层收敛、单层放开），`PlateauWidthFits` 保留斜接核；短直臂预检拒绝 2×3/3×2 |
| 多层不只向上叠，也可向下挖成空心环 | `basin` 候选：外圈抬高 4、内庭下挖到当地可挖高度；底座内也可生成独立凹坑 |
| 避免同心圆 | 去掉"上层沿同一轮廓逐层缩圈"；主峰 30 上限、其余峰 7..12 半径并保持 4 格实体间隔，形成多个偏心山顶/凹坑 |
| 允许部分方向两层更近 | 层距阈值仍带随机与倾斜项，且必须先通过 `PlateauWidthFits` + 坡道出口 |
| 新第一层可更大更自由，上面叠多个二层或凹坑 | `broad` 底座 + 独立 `centers`（`PlateauElevations` 只给主峰承载上层，其余为独立小峰/坑） |

## 4. 流水线顺序变化（`MakeRegions`）

```
RebuildRegionBodies
NormalizeTerrainDatum
TrimUnwallableCliffRim      ← 新增：先退岸，再选台地
BuildCliffPlateaus
SmoothCliffShape
TrimUnwallableCliffRim      （原位置保留）
EnforceMaxLevelStep
ReseedRegions / ConnectRegions
FixCliffLevels
PlaceRiverbankRamps         ← 新增：岸侧坡道
EnsurePlateauReachability
```

**为什么要前移退岸**：原顺序是"先选点抬高、最后才退岸"，退岸会把候选边缘切掉，产生孤立单格高地并破坏已通过预检的出口。前移后候选看到的是最终岸带。

## 5. 关键接口（`MapGen.h`）

```cpp
std::vector<int> PlateauContour(int rx, int ry, int layers, uint32_t seed) const;
std::vector<int> PlateauElevations(const std::vector<int>& distance, int rx, int ry,
                                  int layers, int base, uint32_t seed, bool basin) const;
static int ShapeNoise(int x, int y, int scale, uint32_t seed);
int CoastalCliffClearance(int x, int y) const;
int CoastalCliffLevelLimit(int x, int y) const;      // 带 Build 作用域缓存
int PlaceRiverbankRamps();

bool PlateauWidthFits(const std::vector<std::pair<MapCell*,int>>& proposed) const;
bool CliffLayoutFits(const std::vector<std::pair<MapCell*,int>>& proposed,
                     bool requireExit = false) const;

int CliffSubCellZ(int slot, int subCell) const;      // footprint z，墙=4/脚=0
bool HasRampTopSeam(int wx, int wy, int wallLevel, int faceDX, int faceDY) const;

mutable std::vector<int>* coastalCliffLimitCache_ = nullptr;  // 仅 Build 内挂载
int generatedBasins_ = 0, generatedNetworks_ = 0;             // 供测试统计
```

- `PlateauWidthFits`：每级等高面必须有菱形内核（`|dx|+|dy| <= 2`）且最大内核覆盖该层 ≥88%，拒绝过窄弧形/窄颈。
- `CliffLayoutFits`：拒绝"两条正交正面直臂相交"的候选；只对候选自身改动 ±1 范围负责，不因远处既有边界误拒。`requireExit=true` 时额外要求每个新增高地分量有合法坡道出口。
- `CliffSubCellZ`：按 `kCliffFootprints` 的 mask/z 返回子格真实高度，替代旧的绝对 `Level >= 7` 判定。

## 6. 缺陷根因与修复

### 6.1 斜墙被降级成横向 `C39`
`C5/C6/C7` 是 2×2 墙脚片，西列幸存可保留 `C8` 竖条，东列幸存却被拆成 `C39` 加 `C12..14` 平帽，丢失斜向。三处清理路径（`RepairCliffPieces`、`TrimCliffPieceForRamp`、`RemoveCliffsOverRamps`）统一改为**按列成对保留 `C8`**：先看 `(h0,h2)`、再看 `(h1,h3)`，要求同属原片、高度差 4，且不再要求 `Level >= 7`。

### 6.2 坡道旁 `C22` 被改成 `C13`
`C22` 真实 footprint 是 **2×1、mask `0x3`**：`h0=(ax,ay), z=4`（墙）、`h1=(ax+1,ay), z=0`（脚）。`C13` 是 1×1、z=0。仅剩脚格时回落成 `C12..14` 本身就是既定策略，所以：
- 用 `CliffSubCellZ >= 4` 替代绝对 `Level >= 7`，修掉"高海拔墙脚被当墙"和"低海拔墙漏检"。
- **不能**把单独幸存的 `h1` 直接换成 `C26` 等墙片——那会凭空造高差。
- 完整 `C22` 若真被坡体压住，仍应拆除；保护只针对"旁边坡顶接平"的合法接缝。

### 6.3 墙面朝向点积未归一化
`face=(0,3)` 时 `SE` 先算得 dot=3、`S` 也是 3，原比较只认 `>`，于是永远选 `SE`（斜向）。改为归一化平方比较：

```cpp
if (dot > 0 && (bestDir < 0 || dot*dot*bestLen2 > bestDot*bestDot*dirLen2)) ...
```

`face` 为零向量直接返回 `false`（原实现会固定选 `N`）。

### 6.4 坡顶接缝保护 `HasRampTopSeam`
只检查 `bestDir` 单格不够：坡顶在斜侧接平的情况会被误判成"墙骑在坡体上"。新增守卫按**真实 TMP 属性**判断：`terrainType==13`、`rampType 1..18`、最高角高度 `15*Level+max(kSlopeCorners)` 等于 `15*wallLevel`，且该最高角与墙的前侧/侧边顶点共享；背侧无关坡顶不参与。命中时不拆。

### 6.5 同族墙脚交叠导致整片漏写尾格
`PlaceIsoTile` 遇到已铺好的同族悬崖格原来直接 `return`，后续子格不再铺，留下半截墙。改为**保留交叠格并继续铺剩余子格**（岸片仍然整体拒绝）。`RepairCliffPieces` 也相应改为"整片终态覆盖"校验，避免把合法交叠误拆。

### 6.6 撤销的方案：`BevelFrontCliffCorners`（重要教训）
先试过在高度场定稿后削 3 格倒角 + 保护表。结果：遮挡变成了碎片堆叠，用户明确否决。**结论：不合法连接必须在候选生成阶段拒绝，事后改局部格子只会产生新的碎片。** 因此该函数、`bevelLevelCaps_` 及其在填洼/拐角修正里的守卫全部删除，改为 `CliffLayoutFits` 预检。

### 6.7 凹直角的两格短臂
预检最初要求两条直臂都连续 3 格，漏掉了 2×3 / 3×2。改为统计水平/垂直臂长：都 ≥2 且至少一条 ≥3 才拒绝；2×2 的紧凑短弯保留（正常地形需要）。

## 7. 性能

计时夹具：`794160468 / 748800788`、`100×100`、水 20、悬崖 100、真实 TMP 属性（`CliffPerformance`）。

| 阶段 | 优化后 |
|---|---|
| water | 1843 ms |
| regions | 94 ms（含前移退岸） |
| plateaus | **453 ms**（优化前 4125 ms） |
| shape | 46 ms |
| ramps | 16 ms |
| cliffs / seams / hills | <1 ms |

台地阶段约 **9.1 倍**；整图提速没有 9 倍，**water 现在是最大头，本轮未优化**。

做了 5 件事：

1. `CoastalCliffLevelLimit` 的岸带扫描加 **Build 作用域 lazy 缓存**（`RAII` 挂载/还原指针，Build 返回即销毁）。Build 内若成功改到水/岸源 `Level` 则整表清空。Build 之外仍走实时扫描。
2. 资格 `7×7` 与当前高度 `11×11` 各用**按 base 的积分图**做 O(1) 窗口判定；动态高度图仅在候选成功提交后失效，失败回滚不失效。
3. 候选按 **(rank, y, x)** 全局序做 **4×4 桶、每桶留 1 个**，稳定原地压缩；`usable` 资格快照不压缩。
4. 每 pass 加 **256 次 `PlateauContour` 预算**，避免失败候选反复构形。
5. `RemoveCliffsOverRamps` 的片分组从线性查找改为 `std::map` 索引（悬崖越多收益越大）。`EnvFlagOff("RMG_SHAPE_WARP")` 提到循环外，避免内层反复调系统 API。

**副作用**：候选搜索集合与形状都变了，**旧种子的地形会变**；同版本同参数仍可复现。不要再用旧 `Fingerprint` 当等价基准。

## 8. 测试与排障

```powershell
# 三组专项（建议顺序）
$env:RMG_TEST_CASE='terrain-variety';    & MapGenerator/Tests/RunTerrainTests.ps1 -Platform Win32
$env:RMG_TEST_CASE='initial-integration';& MapGenerator/Tests/RunTerrainTests.ps1 -Platform Win32 -SkipBuild
$env:RMG_TEST_CASE='cliff-performance';  & MapGenerator/Tests/RunTerrainTests.ps1 -Platform Win32 -SkipBuild

# 其它过滤入口
# ramp-cliff-direction / coast-clearance / cliffs / initial-integration / 不设则跑默认全量

# 宿主单元测试（脚本会临时隔离并恢复 FA2sp.dll）
& Scripts/RunUnitTest.bat
```

本轮新增/重写的回归：

| 用例 | 覆盖 |
|---|---|
| `TerrainVariety` | 退岸 3..18 且连续、轮廓可复现、长条/凹形、生产端 network 与 basin 实际出现、盆地内庭降深 |
| `IndependentTerraces` | 底座内多峰/偏心/混合凹坑确实生成，且不耗 RNG |
| `BasinAccess` | 抬环+下挖两级，落崖后内庭有真实可走路线到外部平地 |
| `PlateauWidth` | 细颈/宽颈、厚半环保留、两格薄半环拒绝、预检无副作用 |
| `InitialCliffLayout` | 正面直臂相交被拒、直线放行、2×3/3×2 拒绝而 2×2 保留、无写图无 RNG |
| `CornerFootClassification` | `C22` 高海拔脚格不被误拆成 `C13` |
| `CornerRampTopSeams` | 三级高度下真/假坡顶接缝对照，坡艺术不被覆盖 |
| `SurvivingCliffColumns` | `C5..C7` 两列任一幸存保留 `C8`（三条清理路径） |
| `CliffFootOverlap` | 同族脚交叠继续铺尾格、岸片整体拒绝 |
| `CliffPerformance` | 分段计时 + 用户种子点位追踪 |

排障开关（免重编）：

- `RMG_DIAG=1` 写 `rmg_diag.log`
- `RMG_NOPLATEAU=1` 跳过台地/修剪/收敛/曲折整条链
- `RMG_SHAPE_WARP=0` 关距离场扭曲
- `RMG_NOSEAMROLLBACK=1` 关接缝整片回退
- `RMG_NOSTRAIGHTRAMP` / `RMG_NOREACH` / `RMG_NOCONNECT` / `RMG_NOMEANDER` 分别关对应 pass

## 9. 已知风险与下一步

1. **截图坐标未复现**：`(96,91)`、`(100,156)` 在夹具中已是基线，需在编辑器按同参数复核；若仍错片，应抓该点 `place/correct/repair/hills` 四阶段的 tile/Height/Level 和 `stamp ok,z`，不要再靠换编号猜。
2. **岸侧坡道尚未实证**：该种子 `riverbank placed=0`。宽度够的岸带能放（`CliffPerformance` 之外另有构造用例），但真实地图命中率需要更多种子统计。
3. **water 阶段是当前瓶颈**（~1.8 s），下一步应做水域/岸线阶段的计时拆分。
4. **旧种子地形会变**（候选集合与形状算法都改了），属于预期行为。
5. **完整 `C22` 仍可能被真骑坡拆除**：这是设计取舍，只保护坡顶接缝。
6. **缓存失效约束**：`coastalCliffLimitCache_` 只活在 `BuildCliffPlateaus` 内。若以后在 Build 内新增水/岸 `Level` 或 tile 写入、或把 `CoastalCliffLevelLimit` 挪到临时试写期间，必须显式清缓存。
7. **默认全量回归未重跑**，交接口径应为"专项 + 宿主单元测试通过"。

## 10. 变更文件速查

- 形状/多层/退岸/岸坡/缓存：`MapGenerator/MapGenerator/MapGenTerrainShape.cpp`
- 悬崖子格与接缝：`MapGenerator/MapGenerator/MapGenRiver.cpp`、`MapGenerator/MapGenerator/MapGenHills.cpp`
- 接口与状态：`MapGenerator/MapGenerator/MapGen.h`
- 流水线顺序：`MapGenerator/MapGenerator/MapGenMaking.cpp`
- 回归：`MapGenerator/Tests/TerrainTests.cpp`（仅此文件改动；`RunTerrainTests.ps1` 已是默认 `Win32`，本轮未改）
