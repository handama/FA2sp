# FA2 随机地图生成器 Phase A 交接文档

日期：2026-10-24

## 0. 一句话现状

Phase A（悬崖轮廓多样性 + 台地数量随面积缩放 + 水量/悬崖密度双滑块 + seed 2026 可达性修复）已全部实现并在分叉前通过全部验证；本轮工作区曾混入分叉后的后续改动，已按用户要求**全部清除并按会话记录逐字节重放**我的 Phase A 修改，文件清单与改动内容核对一致（用户确认无需重跑测试）。

## 1. 仓库状态

- 父仓库 HEAD：`5b206e9d`（middle1）；子模块 `MapGenerator` HEAD：`84be560`（middle 1）——**这是本轮的初始提交基线，当时两仓库工作区都是干净的**。
- 当前未提交改动 = 且仅 = Phase A 的 11 个文件：
  - 子模块（6 个）：`MapGenerator/MapGen.h`、`MapGenerator/MapGen.cpp`、`MapGenerator/MapGenMaking.cpp`、`MapGenerator/MapGenTerrainShape.cpp`、`Tests/TerrainTests.cpp`、`Tests/ContourStudy.py`
  - 父仓库（5 个）：`FA2sp/MapGen/CMapGenBridge.h`、`FA2sp/MapGen/CMapGenBridge.cpp`、`FA2sp/ExtraWindow/CTerrainGenerator/CTerrainGenerator.h/.cpp/.rc`
  - diff 规模（子模块）：约 +800/-145 行。
- **未做任何 commit，未 push**（遵守约束）。`.codebuddy` 未动。
- 分叉后出现过的后续改动（`MapGenLake.cpp`、`MapGenMakingSub.cpp`、`MapGenRiver.cpp`、`Tests/RunTerrainTests.ps1` 及对上述 11 文件的叠加编辑、`Tests/user_img*.png/bmp`）已全部清除；**清除前已备份**：
  - `C:\Users\hfx20\AppData\Local\Temp\postfork_mapgenerator_backup.patch`（子模块全量差异，2590 行）
  - `C:\Users\hfx20\AppData\Local\Temp\postfork_parent_backup.patch`（父仓库差异，234 行）
  - `C:\Users\hfx20\AppData\Local\Temp\user_img_backup\`（8 张截图）
  - 如需找回，`git apply` 补丁即可（在对应仓库根目录执行）。

## 2. Phase A 实现内容

### 2.1 Phase 0：可达性修复（seed 2026「82 格不可达」）

- 根因有两个：`ConnectRegions` 只给 ≥200 格的连通块切通道（82 格的小口袋无人处理）；`FixCliffLevels`（mask 131/56/224）会在坡道刻完之后就地抬高/降低边缘格，把本来有出口的高地封死。
- 新增 `RandomMapGenerator::EnsurePlateauReachability()`（MapGenTerrainShape.cpp，声明在 MapGen.h）：
  - 与终态测试 `UnreachablePlateauCells` 完全同款的角高判据从基准面泛洪；
  - 谓词 `passable` 带**砌墙预测**：占位平格只要有 4 邻恰好高 4 就视为不可通行（之后 `PlaceCliffs` 会在那里落崖面），坡道格（SlopeIndex 1..4）不受此限；
  - 对每个不可达同高平地连通块（大块优先）沿边尝试 `StraightRampAt`（span 8→12），刻通重算，最多 32 轮；无合法落点则标记放弃，防止死循环。
  - **调用位置是关键**：`MakeRegions` 中 `FixCliffLevels` 之后、`PlaceCliffs` 之前（高度场已定稿、墙只做预测、坡道走廊尚未落任何崖片）。
- 消除几何重复：出口预检与 `StraightRampAt` 的走廊/矩形判据提取为共享函数 `RampCorridorFits` / `RampBuilderBlockRect`（`requireRegionMarks=false` 供台地建造期只按高度判，`=true` 供坡道刻挖时连区域标记一起判）。**后续任何改动坡道几何的人只需改这一处。**

### 2.2 Phase 1.1：悬崖轮廓多样性（`BuildCliffPlateaus`）

- **外轮廓**：2..4 片哈希旋转椭圆叶（Q8 定点 24 步 / 15°）；卫星叶心偏移 ±min(rx,ry)/5，半径 rx-10..rx-6 / ry-11..ry-7；**旋转角避开 6 的倍数**（0/90/180/270°，否则侧翼轴对齐出超长直段，取到时偏转 45°）。
- **扰动**：双八度双线性噪声（尺度 6 幅度≤4 + 尺度 14 幅度 3）。
- **破同心圆**：距离场分层前加低频域扭曲 `dv = d + warp`（幅度 6..12、尺度 max(10,(rx+ry)/4)）；单一标量场保证层线嵌套不交叉但不再平行等距。
- **层距方差**：`threshold += 27 + spread(±5) + 12·tilt/extent`，台地面宽窄不一（测试实测层距同时存在 <8 与 >11）。
- **楼梯链指标**：`TerrainAuditStats.longestStairRun`（同角 2×2 turn-mask 沿对角连续链，FinalTerrainAudit 内滚动行 O(N) 计算），测试上界 ≤16；**实测所有 seed 只有 2**，说明「拐角连片」已被新轮廓自然消除，原计划的专门防楼梯 pass 无需实现。
- 排障开关（免重编）：`RMG_SHAPE_ROT=0` / `RMG_SHAPE_OCT2=0` / `RMG_SHAPE_WARP=0` 分别关叶旋转/第二八度/距离场扭曲；`RMG_NOREACH=1` 关可达性 pass。
- **重要教训（二分实测）**：卫星偏移 ±min/3 会让并集成「花生形」，平直侧翼把最长轴向直段拉到 24-35（比旧版还长）；收窄到 ±min/5 后回到 10-20（上界 24）。
- `Tests/ContourStudy.py` 已同步为最终算法常量（扫参工具与 C++ 实现保持一致）。

### 2.3 Phase 1.2：密度滑块 + 面积缩放（用户决策：密度 0 = 完全无悬崖）

- `GlobalMapOptions` 新增 port-only 字段 `cliffDensity = 50`（0..100，不消耗 RNG，由 UI 注入；`RollGlobalOptions` 不会覆盖它）。
- `BuildCliffPlateaus` 数量公式：`want = baseline × max(1, area/8100) × cliffDensity/50`，上限 24。90×90 为基准：更小的地图不缩水，180×180 约 4 倍（实测 5 → 15 块）。
- 层级阶梯泛化：全层块配额 max(1, want/4)、中间层各 max(1, want/6)、单层块补足 want；want 小时退化为旧行为（1 全层 + 1 次层 + 单层补足）。
- `cliffDensity == 0`：`MakeRegions` 直接跳过整个 3/4 悬崖链（含原版 `RebuildRegionBodies` 跨地图悬崖），产出纯平地 + 坡丘图。

### 2.4 Phase 1.3：水量滑块（用户决策：仅内陆/山地生效）

- `GenerateSpecialTerrain`（MapGen.cpp）由「最多 1 河 + 1 湖」改为配额制：
  - `riverQuota = water≤20 ? 0 : 1 + min(80, water-20)/26`（1..4 条）
  - `lakeQuota = min(100, max(0,water)+12)/25`（0..4 个）
  - 每条河/湖各保留原版 10 次尝试预算；`GenerateLake` 内部 `usedWaterCells_` 预算门仍兜底总量。
- 实测（seed 2026，Mountainous）：水量 0 → 0 格水；30 → 709 格；100 → 1109 格，可复现。
- 注意：3/4 且水量为 0 时桥接**不调用任何造水阶段**（`GenerateTerrain` 对 3/4 是全图洪水 + 无造陆分支，调它只会得到全是水的图——测试里踩过这个坑）。

### 2.5 Phase 1.4：UI 接线（Terrain Generator 第 6 页，资源 350）

- 新增两行滑块（照抄矿石/植被模式，压缩行距腾位）：`MgWaterSlider`(7037) / `MgCliffSlider`(7038) + 标签/数值 7039..7042；INI 键 `WaterAmount` / `CliffDensity`，默认 50/50。
- 地形类型非内陆/山地时水量滑块自动置灰（`UpdateWaterControls`，combo `CBN_SELCHANGE` 与加载时各调一次）。
- `MapGenRequest` 新增 `waterAmount` / `cliffDensity`；`CMapGenBridge::Run` 在 `RollGlobalOptions` **之后**覆盖 `cfg.waterAmount` / `cfg.global.cliffDensity`（全局 RNG 流与原版逐字节一致，不额外消耗抽取）。

### 2.6 测试（TerrainTests.cpp）

- `Config(seed, theater, cliffDensity=50, waterAmount=0)` 参数化。
- 新增 `CliffDensityAndScale()`（密度 0 → cliffCells=0/plateauBlocks=0/levelStepOver4=0；90×90 vs 180×180 至少两倍块数）与 `WaterQuota()`（0 严格无水、单调、可复现）。
- `Plateaus` 测试的 contour 打印加 stair 列并断言 `longestStairRun <= 16`。
- `wmain` 注册顺序：`Plateaus → CliffDensityAndScale → WaterQuota → OriginalCliffs → ...`。

## 3. 验证状态

**分叉前（重放前）的完整验证结果**（代表本代码的实际行为）：

- MapGenerator 地形回归 x64：**0 失败**；Win32：**0 失败**（两平台数值完全一致，跨平台确定性成立）。
- `FA2sp.sln` Release x86：0 错误，`Release/FA2sp.dll` 当时已更新（**注意：恢复+重放之后尚未重新构建宿主 DLL，下次使用前先重新构建**）。
- 宿主单元测试（`Scripts\RunUnitTest.bat`）：27/27 通过。
- 测试指纹（回归对照用）：`water none=0 low=709 high=1109`；`scale blocks(90x90)=5 blocks(180x180)=15`；contour longest 依次 18/14/12/20/13/10、stair 全部 2、turns-per100 46-52；六个 pipeline seed `unreachable=0`。

**恢复+重放之后**：文件清单与 diff 规模已核对一致（仅上述 11 文件、无外来改动）；按用户指示跳过了重跑回归（`RunTerrainTests.ps1` 曾启动后停止）。下次接手建议先跑一遍 `MapGenerator\Tests\RunTerrainTests.ps1`（x64 与 Win32）对照上述指纹。

## 4. 用户决策记录（勿推翻）

1. 水量滑块**仅内陆/山地生效**；大陆/群岛/团队大陆保持原版海陆格局，滑块置灰。
2. 悬崖密度滑到 **0 = 完全无悬崖**（含原版跨地图悬崖）。
3. Phase A 全绿后**暂停等画面验收**，通过后再启 Phase B。

## 5. Phase B 待办（计划已批准，等画面验收后开工）

1. **岛屿悬崖**：`MakeRegions` 门扩展到 LandType 0/1/2——不跑 `RebuildRegionBodies`，只跑 `BuildCliffPlateaus` + 下游链；数量按陆地占比缩放；依赖现有水岸拒绝/rim trim/出口预检/可达性 pass。新增 IslandPipeline 测试（cliffPartial=0、waterCliffCells=0、unreachable=0、plateauBlocks>0）。
2. **Worley 地表美化**：把 `FA2sp/Ext/CMapData/Body.RandomGround.cpp` 的分层 Worley + 域扭曲组选择移植进 `ScatterLATBlobs`（MapGenLAT.cpp），替代逐格均匀三抽；rough/sand/green 比例逐图 hash 随机化。保留 PlaceBlob/overlay 尾巴/rocks/trees；`SetupLAT` 继续兜接缝合法性；全地形类型生效。
3. **坡道接缝修复（参考 HeightGenerator）**：移植顶点角高区间传播（|Δ|≤1、BFS 收窄）为 `RepairSlopeSeams`，判据与测试中 matched corner-height endpoints 一致。
4. 最终回归：双平台地形测试 + `FA2sp.sln` Release x86 + `Scripts\RunUnitTest.bat`。

## 6. 画面验收清单（Phase B 前由用户执行）

用重新构建的 `Release/FA2sp.dll` 生成若干张图检查：
1. 内陆/山地多 seed：崖线走势丰富（无长同向连段、无连续拐角链）；多层结构无明显同心圆。
2. 水量滑块 0/中/高三档；非内陆/山地时滑块应置灰。
3. 悬崖密度 0（应完全无崖）与高值；大面积图（如 180×180）台地数量明显增多、分布自然。
4. 四向坡口无错位（上一轮撤回补墙后的遗留确认项）。

## 7. 接手须知（坑与约定）

- `MapGenTerrainShape.cpp` 是 **GBK 编码**（MapGen.h/MapGenMaking.cpp 是 UTF-8 BOM）；本会话的编辑工具能无损保持编码，但用其它工具写入 UTF-8 中文注释会乱码。GBK 文件用 grep 检索要加 `-a`。
- `RunTerrainTests.ps1`：`-Platform Win32` 映射到解决方案平台 `x86`；`-SkipBuild` 只跳过库构建，测试 exe 仍会重编。测试入口：`MapGenerator\Tests\RunTerrainTests.ps1`。
- `FixCliffLevels` 会改高度场（这是 `EnsurePlateauReachability` 必须放在它后面的原因）；`SmoothCliffShape`/`PlaceCliffs` 只改 tile 不改高度。
- `GenerateTerrain` 对 LandType 3/4 没有造陆分支（只有洪水 + 0/1/2 类型分发），3/4 的图靠 `GenerateSpecialTerrain` 或纯 `GenerateMapBody` 平地。
- 台地出口预检在建造期只按高度判（region 标记尚未生成），`StraightRampAt` 刻挖时按标记+高度严格判——两者共用 `RampCorridorFits`，改几何必须改这一处。
- `ContourStudy.py` 的形状常量与 C++ 实现一一对应，调整轮廓参数时先在 Python 扫参再移植。
- 悬崖几何形状的两个教训：卫星叶偏移过大约 ±min/5 会出「花生侧翼」超长直段；旋转角命中 90° 倍数会轴对齐。
- 排障开关：`RMG_SHAPE_ROT/OCT2/WARP`（轮廓特性）、`RMG_NOREACH`（可达性）、`RMG_NOPLATEAU/NOFLATRAMP/NOCONNECT`（既有）。
- 诊断日志：`rmg_diag.log`（生成器工作目录），关键行 `PLATEAU blocks=...`、`REACH ...`、`TERRAIN-AUDIT contour ... stair-run=...`（测试运行时 DiagLog 关闭，看测试自身的打印行）。

## 8. 联动文件速查

| 功能 | 文件 |
|---|---|
| 轮廓/分层/可达性/审计 | `MapGenerator\MapGenerator\MapGenTerrainShape.cpp` |
| 密度门与阶段顺序 | `MapGenerator\MapGenerator\MapGenMaking.cpp`（MakeRegions） |
| 水量配额 | `MapGenerator\MapGenerator\MapGen.cpp`（GenerateSpecialTerrain） |
| 参数结构 | `MapGenerator\MapGenerator\MapGen.h`（GlobalMapOptions.cliffDensity、TerrainAuditStats.longestStairRun、新函数声明） |
| UI | `FA2sp\ExtraWindow\CTerrainGenerator\CTerrainGenerator.{h,cpp,rc}`（资源 350） |
| 桥接 | `FA2sp\MapGen\CMapGenBridge.{h,cpp}`（MapGenRequest + Run 覆盖） |
| 测试/扫参 | `MapGenerator\Tests\TerrainTests.cpp`、`ContourStudy.py`、`RunTerrainTests.ps1` |
