# FA2 随机地图生成器 Phase C 交接文档

日期：2026-10-25  
项目：`e:/YURI/源码/FA2spHDM`  
范围：悬崖密度与多层恢复、岸崖变距、坡道接缝、单种子 UI、微型装饰地形。

## 0. 先读结论

**当前是“上一轮悬崖修复已有回归基础，最新四项需求已落代码但验证未收尾”的状态，不是全部完成。**

- 用户已确认上一版“两段内凹岸崖＋合法斜坡”有明显改善，但要求整段岸崖都有更灵动的远近变化，而非只加两个凹口。
- 已新增整段岸崖变距 `VaryRiverbankCliffs()`，并给局部坡口修整增加旧坡道邻域保护。
- 最新坡道种子 `836124812 / 4290301132` 已加入夹具；调整后专项返回 0。但目前缺少针对该点的强接缝断言，不能把“专项无失败”直接等同于截图问题完全修好。
- UI 已改为一个种子，确定性派生两个内部种子；历史双种子接口保留。
- 已新增微型高地、微型坑和 16 格沙岸小岛；两剧场模板专项通过，但真实地图晚期自动投放率、视觉闭合与对象避让仍需验证。
- 最后一次宿主构建日志记录两个 DLL 的 `LNK1104` 占用错误；现场 DLL 后来有更新时间和单种子运行日志，但本次没有取得对应的完整成功构建记录。
- 最新完整悬崖回归日志没有最终汇总，**不能宣布最新全悬崖或全量通过**。

**本次交接只核对源码、Git 状态与日志并写文档，没有继续修改实现、启动构建或重跑测试。**

## 1. 用户需求与不可偏离的验收方向

### 1.1 悬崖和多层

- 不能用“错误位置没有悬崖了”当作修复成功。
- 尽量在高程生成时形成合法构型；失败先补形、移坡口、缩形重试，整块取消应作为最后兜底。
- 恢复悬崖密度和多层数量；不要全圈统一拉大层间距离。
- 无坡道的一侧可以较近，有坡道处局部预留所需空间，减少同心圆观感。

### 1.2 最新四项需求

1. 岸崖应沿整段产生连续、随机的远近变化，不能大部分仍与湖河等距平行。
2. 修复 `836124812 / 4290301132`、80×80、水 60、悬崖 100，在 `(67,100)` 附近的坡道黑洞／错接。
3. UI 两个种子合并一个，由一个用户种子确定性派生内部双种子，方便反馈问题。
4. 增加装饰性微型高地、凹坑、小岛；不要求这些结构接入主地形连通，不应为它们强行补坡或削平。

## 2. 仓库与产物状态

### 2.1 Git

核对时：

- 父仓库 HEAD：`c786cb34`，提交说明 `3`。
- `MapGenerator` 子模块 HEAD：`359c8ca`，提交说明 `3`。
- 改动均尚未提交、尚未推送。
- `FA2pp` 子模块状态为空，未修改。
- `.codebuddy/` 是项目数据，必须保留，不得当缓存删除。
- 原有 `doc/RMG_PhaseA交接文档.md`、`doc/RMG_PhaseB交接文档.md`、`doc/RMG_差异分析与多样化设计.md` 仍在；它们部分结论已被后续实验纠正，不能直接当当前状态。

父仓库实现改动：

| 文件 | 作用 |
|---|---|
| `FA2sp/ExtraWindow/CTerrainGenerator/CTerrainGenerator.cpp` | 单种子读写、随机按钮、参数派生及日志 |
| `FA2sp/ExtraWindow/CTerrainGenerator/CTerrainGenerator.h` | 单种子控件枚举 |
| `FA2sp/ExtraWindow/CTerrainGenerator/CTerrainGenerator.rc` | 删除第二种子行 |
| `FA2sp/MapGen/CMapGenBridge.h` | `MapGenSeedPair`、`DeriveMapGenSeeds()`，保留双种子请求 |
| `FA2sp/MapGen/CMapGenBridge.cpp` | 更新派生种子注释，内部双种子消费不变 |
| `FA2sp.UnitTest/MapGenDataFeedTest.cpp` | 新增单种子固定向量测试 |

`MapGenerator` 累积修改了 9 个文件：

- `MapGenerator/MapGen.cpp`
- `MapGenerator/MapGen.h`
- `MapGenerator/MapGenHills.cpp`
- `MapGenerator/MapGenLAT.cpp`
- `MapGenerator/MapGenMaking.cpp`
- `MapGenerator/MapGenMakingSub.cpp`
- `MapGenerator/MapGenRiver.cpp`
- `MapGenerator/MapGenTerrainShape.cpp`
- `Tests/TerrainTests.cpp`

注意：上述子模块 diff 包含前几轮累计改动，不全是最新四项需求。不要整文件回退，以免丢掉已有修复。

### 2.2 DLL 版本边界

核对到 `Release/FA2sp.dll`：

- 修改时间：2026-10-25 13:45:49。
- 大小：9,481,728 字节。

但 `Release/SingleSeedDecorBuild.log` 最后记录：

- `FA2sp.UnitTest.dll` 链接失败：`LNK1104`。
- `FA2sp.dll` 链接失败：`LNK1104`。

随后现场 DLL 时间更新，且 `Release/FA2sp.log` 已出现 `[MapGen/UI] seed=... derivation=1 globalSeed=... mapSeed=...`，说明现场确实运行过单种子路径；**不能据此补写“本次工具构建成功”或断言产物覆盖全部最新源码**。下一位应关闭占用后重新构建并保存成功退出码。

不得未经用户同意终止其编辑器进程。

## 3. 必须记住的根因与此前已实现修复

### 3.1 旧悬崖与河流的交互

旧河流存在河谷分支：保留河谷标记区、抬高外围地面，再由区域和落崖阶段处理高差。当前内陆／山地不走该旧分支。不能简单恢复它并声称平行岸线问题自然解决，因为旧版也有固定扩张参数。

当前默认直坡流程替代了旧的 `CarveRegionRamps()` 主路径；旧函数仍存在不代表实际使用。

### 3.2 多层和密度减少的处理

此前已做：

- `CoastalCliffClearance()` 回到必要的 3 格落崖保护，不再用 3..18 格随机削岸当多样性。
- 放宽台地完整占地隔离，候选缩形重试。
- 上层轮廓按局部支撑裁剪，而非单格失败取消整层。
- `RepairCliffLayout()` 在候选期补凹角，`RepairCliffHeightfield()` 在落片前修构型。
- `CliffFootprintFits()` 及修片逻辑检查同族交叠的高程与墙／脚角色，不能仅凭“都是崖片”允许覆盖。
- 候选期保存 `plannedCliffExits_`，重分区后先兑现预检出口，再安排一般坡道。

### 3.3 两层重叠的真实根因

种子 `831099203 / 3576371795` 的 `(117,71)`、`(118,70)`：

- 初始高程存在中间台阶。
- 坡道 Builder 不只写坡体，还重刷周围整平矩形。
- 原预检没检查矩形外紧邻的第三层，导致中间层被削坏，后续两层墙紧贴。
- 修复为共享 `RampBuilderBorderFits()`，检查实际矩形外围紧邻一圈；正式落坡及候选预检共用。
- 试过两格大范围守卫，导致 `987654` 的高地出口回归失败，已收窄；**不要再改回两格统一缓冲**。
- 曾试验 `CliffLevelAdjustmentFits()` 修角守卫，未命中根因，已撤回，不应当作现行接口。

### 3.4 连通性角高判定

`EnsurePlateauReachability()` 与 `UnreachablePlateauCells()` 已由仅 1..4 类坡面扩充到完整 18 类坡面，仍要求共享边两端点角高一致。这是支持真实坡道端部，不是直接放宽为“邻接即连通”。

## 4. 最新岸崖整体变距实现及边界

入口：`MapGenMakingSub.cpp` 的 `ReseedRegions()`。

顺序：`CliffPass()` → 条件调用 `VaryRiverbankCliffs()` → `ShapeRiverbankCliffs()` → 清区域标记 → 重建区域 → 计划出口与普通坡道。

`VaryRiverbankCliffs()` 位于 `MapGenTerrainShape.cpp`：

- 从水／岸格进行 8 邻 BFS，建立距离场。
- 按同高、占位陆地的四邻分量处理，不再只选最多几个局部凹口。
- 使用尺度 18 与 37 的连续噪声组合，计算局部退让阈值。
- 对进入阈值的高地降一级，邻近上层、已有坡面和计划出口附近避让。
- 原始候选限制最多改变分量约 40%；失败按 3 档幅度重试。
- 调用 `RepairCliffLayout()`，试提交后检查剩余高地仍连通，失败恢复。
- 不额外消耗主 RNG；诊断为 `BANK-VARY changed=...`。

局部 `ShapeRiverbankCliffs()` 仍保留，作用变为在整体轮廓上进一步预留能实际放坡的局部入口。`BANK-EXITS planned=... placed=...` 用于核对计划是否兑现。

**未完成的质量检查：**

- 现有 `RiverbankShapePlanning()` 合成测试仍主要验证旧的局部内凹规划，未直接强约束 `VaryRiverbankCliffs()` 对长岸段的覆盖率、北侧是否仍长距离等距。
- 整体变距仍以距水场筛选，并非彻底独立于河岸的形状生成；不能承诺用户视觉要求已满足。
- 40% 限制在调用补形之前判断；需确认补形新增格是否影响修改比例、空间约束。
- 若没有规划出岸坡，当前重分区入口仍可能再次调用整体变距；需验证重复调用是否会逐轮侵蚀高地。
- 大地图多个分量建立全图数组，最新性能尚未复测。

## 5. 最新坡道黑洞修复进度

复现：`836124812 / 4290301132`，80×80，水 60，悬崖 100，`(67,100)` 附近。

阶段日志 `Ramp836Baseline.log` 显示：

- 重分区后该处已落坡道端件，低侧为 0 级。
- 后续 `PlaceRiverbankRamps()`／可达性修复之后，西侧原本 0 级地面出现 4 级抬升，紧贴旧坡道低侧，最终形成错误接缝。

当前修改：`RepairRampApproach()` 检查候选整平矩形周围两格内的既有坡道美术，发现就拒绝该修整候选，避免改坏旧坡道侧边。

结果边界：

- `WholeBankRampCheck.log` 的 `reported-cliffs` 返回 `Terrain tests: 0 failure(s)`。
- 该日志中旧坡道仍存在，附近低侧未再整块抬成 4 级；后续仍有墙脚落成，不是简单删除整片。
- **还没有专门锁定该种子两侧共享边角高、端件完整度的强断言，也未完成最终编辑器视觉复核。**
- 这项修改和整体岸崖变距同时测试；需要独立合成用例避免未来形状变动掩盖原缺陷。

## 6. 单种子 UI

### 6.1 实现

- UI 只留 `MgSeed=7004`、`MgSeedRoll=7005`，标签 `MgLabelSeed=7024`。
- 删除第二组 7006／7007／7025 控件，不重排其它控件编号。
- 复用 `CTerrainGenerator.MgSeed` 中英文翻译。
- 自动随机只取一次 `GetTickCount()`，回显用户 seed，再保存配置与派生。
- `GetDlgItemInt(..., FALSE)` 读取无符号值并检查成功标志，非法输入停止生成。
- 保存 `[MapGen] Seed`，使用 `%u`；加载新键走字符串，避免有符号高位截断。
- 新键缺失或为空时回退旧 `GlobalSeed` 作为初始用户种子；旧 `MapSeed` 不参与。
- 新错误文案使用 `CTerrainGenerator.MgInvalidSeed`，当前代码有英文 fallback；中文翻译需检查是否补齐。

### 6.2 派生协议必须稳定

`CMapGenBridge.h` 的 `DeriveMapGenSeeds()`：

- 对用户 32 位种子分别异或 `0x243F6A88u`、`0xB7E15162u`。
- 每个值执行右移 16 异或、乘 `0x85EBCA6Bu`、右移 13 异或、乘 `0xC2B2AE35u`、最后右移 16 异或。
- 全程 32 位无符号运算；日志标识 `derivation=1`。

固定向量：

| 用户种子 | globalSeed | mapSeed |
|---:|---:|---:|
| 0 | 327721211 | 2968492035 |
| 1 | 4153841264 | 192991645 |
| 2147483648 | 433047320 | 456459365 |
| 4294967295 | 3523281722 | 3145470008 |

`MapGenRequest` 保留 `globalSeed/mapSeed`，直接调用桥接仍原样使用双种子。任意历史 64 位双种子组合不能无损映射回一个 32 位种子，**旧 bug 必须继续按历史双种子夹具复现，不能拿其中一个数字填新 UI 来复现旧图**。

### 6.3 未收尾

- `MapGenSeedTest.StableUnsignedSeedVectors` 已写入现有 `MapGenDataFeedTest.cpp`，但最后单测 DLL 链接失败，尚无新增用例运行成功记录。
- `Supplementary/UnitTest.log` 仍是旧版 27 项通过，不包含新增种子用例。
- 尚需 UI 手工检查：0、最大无符号值、超范围、空串、保存重启、自动随机后切固定重现。
- 当前用空字符串判断新键缺失，空键也会回退旧值；不等于严格的“存在但非法就拒绝”。
- `SaveMapGenSettings()` 自身未对转换失败做检查，需要确认除点击生成外是否存在保存调用，以免非法文本被保存为 0。

## 7. 微型装饰地形

### 7.1 接入时机

`MapGenLAT.cpp` 的 `CreateLATs()` 最后调用 `AddDecorativeTerrain()`，在坡丘、地表散布与岩石之后，最终属性重算之前。

这是刻意选择的晚期接入：主区域连通、补坡、落崖与修片都已结束；不为装饰登记 `plannedCliffExits_`，不调用连通修复。

### 7.2 当前模板

`PlaceDecorativeTerrain(x,y,kind,seed)`：

- `kind=0`：中心 3×3 抬高 4 的微型高地。
- `kind=1`：中心 3×3 降低 4 的微型坑；当地基底不足 4 时拒绝，不为装饰抬全图。
- `kind=2`：4×4、共 16 格的沙岸小岛，四块 2×2 岸角拼合；基础槽位为 23、15、31、7，各有二选一变体。
- 陆地模板沿局部高差调用 `PlaceCliffPiece()`；当前接受 4..16 片，不是严格只有五六片。
- 小岛 16 格是含岸片的总占地，不是“16 格纯绿地另加岸线”；尚未实现更小的数格岛或多种尺寸。

共同行为：

- 候选区要求同高、无坡面、无覆盖物、无建筑标志，陆地要求占位族，水中要求普通水族。
- 保存局部 `MapCell`、`WorkCell`、主 RNG、预览及选择状态；失败回滚并截回崖片记录。
- 成功后保存 `decorativeTerrain_` 核心标记，并计数 `decorativeHighlands_ / decorativePits_ / decorativeIslands_`。
- 以坐标哈希排序候选，不改变主 RNG；`GenerateMapBody()` 清空装饰状态。
- 自动目标为每类 `max(2, mapWidth*mapHeight/2400)`，实际空间不足可少于目标。

### 7.3 当前测试与风险

`RMG_TEST_CASE=decorations`：温和／雪地 × 三类模板，共六种组合，`DecorTemplateChecks.log` 明确汇总 0 失败。

已检查：实际 TMP 子格存在、结构尺寸、中心高差、最终属性重算保留、RNG 不变、重复重叠拒绝且地形指纹不变、崖片无残缺。

尚未验证或需改进：

1. `DecorativeTerrain()` 尚未接入默认全量测试，仅 `decorations` 过滤器调用。
2. 专项直接调用落模板函数，**没有覆盖 `CreateLATs()` 晚期自动扫描在真实地图上能否命中**。陆地需较大同高平地，坡丘后可能极难找到。
3. 未精确验证岸角拼合的视觉朝向、内外水陆边缘闭合及所有变体组合；真实 TMP 存在、含陆地不等于视觉合法。
4. 仅以 `AltFlags_ContainsBuilding` 和覆盖物避让，未确认出生点、树木、科技建筑集合等所有对象的独立记录都被保护。
5. 掩码只用于装饰重复覆盖拒绝；现有主连通函数和审计测试没有统一装饰豁免。当前依赖“生成在连通之后”，若未来再跑连通，必须显式排除装饰而非削掉它们。
6. 当前核心变化判断只比较 tile 和 level，没有比较 `Height/SlopeIndex`；模板事务是否还需恢复计数器等其它状态，需要复核。
7. `PlaceCliffPiece()` 的现有宽松返回语义及记录检查不等于整模板每个期望墙面都覆盖，应补严格闭合和完整覆盖检查。
8. 重复 `CreateLATs()`、极端高度 0/12、不同地图类型、默认无真实 TMP 时的行为尚需覆盖。

## 8. 复现种子与夹具注意事项

以下均是历史内部双种子，不是新 UI 单种子：

| globalSeed / mapSeed | 大小 | 水 / 崖 | 问题点 |
|---|---|---|---|
| 794160468 / 748800788 | 100×100 | 20 / 100 | `(96,91)`、`(100,156)`；不能用原点悬崖消失当修复 |
| 794160468 / 748800788 | 100×100 | 60 / 100 | `(94,94)` 错接 |
| 826467046 / 1609012998 | 100×100 | 60 / 100 | `(114,70)` 重叠 |
| 831099203 / 3576371795 | 80×80 | 60 / 100 | `(117,71)`、`(118,70)` 两层重叠 |
| 831346640 / 1324025552 | 80×80 夹具 | 60 / 100 夹具 | 湖河夹地岸崖等距；用户第二次未重复给全参数，夹具沿用该值 |
| 836124812 / 4290301132 | 80×80 | 60 / 100 | `(67,100)` 坡道黑洞／侧边错误抬高 |

复现关键陷阱：

- 宿主在 `RollGlobalOptions()` 前将植被最小／最大都固定为滑块值；旧夹具默认 60..100 会额外消耗随机数，改变 `seed04C`，进一步改变台地 salt。当前真实种子夹具先将两组植被设成固定 50 再 Roll。
- 固定植被的具体值不影响这次随机消耗差异，但最终截图包含树木、矿物等阶段，仍需完整宿主流程对齐。
- 桥接涉及 XY 转置，历史曾查错坐标。当前日志写 `reported=(x,y) transposed=(y,x)`，不要不经验证只查转置点。两层重叠已在直接坐标命中。
- `ReportedCliffSeeds()` 是手动阶段链，最后到 `CreateHills()`；不含完整出生点、科技、矿物、LAT 和装饰流程。专项通过不能证明最终宿主地图全流程一致。
- 水量测试的 host 模式有真实 INI 索引，但不自动加载全部水 TMP；真实素材集成与水量配额应分开分析。

## 9. 验证台账：不要混用历史与最新结果

所有地形日志在 `MapGenerator/Release/`，宿主构建日志在父目录 `Release/`。

| 日志／检查 | 真实结论 |
|---|---|
| `BankCliffRegressionFinal.log` | 上一轮完整悬崖组 0 失败；早于最新四项改动 |
| `BankCliffFullFinal.log` | 上一轮默认全量 22 失败，全部水覆盖率／单调性断言；不是全量通过 |
| `Ramp836Baseline.log` | 最新坡道旧状态专项 0 失败，说明旧断言不能捕获该视觉缺陷 |
| `WholeBankRampCheck.log` | 最新整体变距＋旧坡道邻域保护专项 0 失败；不含后续装饰集成 |
| `DecorCompileCheck.log` | 初次装饰编译因误用 stamp 的 ax/ay 失败；已改为真实字段 ox/oy |
| `DecorTemplateChecks.log` | 修正后装饰专项明确 0 失败；有 C4244 警告 |
| `WholeBankCliffsAll.log` | 已生成，但核对时停在区域流水线 seed=2026 附近，没有 `Terrain tests:` 汇总；运行是否中断／仍进行需确认，不能当成功 |
| `SingleSeedDecorBuild.log` | 源码编译后两个 DLL 均因占用 LNK1104 链接失败 |
| `Supplementary/UnitTest.log` | 仍为旧版 27 项通过，不包含新单种子测试 |

最后一批并行工具调用曾返回 `No result found`，但部分命令实际产生了日志。**以日志最终汇总和实际退出码为准，工具没有结果不能推断未执行，也不能推断成功。**

先前水量 22 失败属于测试硬要求与有限次数尽力生成的契约不一致：生成目标约为总格数×滑块/400，测试下限约为总格数×滑块/500，并额外要求同种子水量逐档严格单调。两边水格统计口径一致，不能靠改除数或把岸线算水消红。没有做干净历史版本实跑对比，不应声称已证明改动前必然如此。

## 10. 下一位建议执行顺序

### P0：验证和根因收尾

1. 检查是否有仍在运行的 `TerrainTests.exe` 或占用 DLL 的编辑器／测试进程；未经许可不要结束用户进程。
2. 对最新源码重建独立生成器，跑 `reported-cliffs`、`decorations`，保留退出码和末尾汇总。
3. 针对 `836124812 / 4290301132` 补旧坡道低侧共享边角高、侧接墙覆盖的独立断言，排除形状变化掩盖问题。
4. 补整段岸崖指标：长岸段分窗统计崖到岸距离变化和最长近似等距段，确认北侧也有变化，并约束高地保留及出口可达。
5. 最新完整 `cliffs` 回归必须拿到最终 0 退出码；默认全量则独立报告水量失败，不改断言掩盖。

### P1：装饰真正集成

1. 在真实最终流水线调用 `CreateHills → CreateLATs → RecalculateCellAttributes`，统计各类实际生成数，不仅测试强制落模板。
2. 验证小岛全部四角的水陆方向、接缝、与外水闭合；必要时收集合法模板，不能只凭槽号猜测。
3. 加严格的微型高地／坑完整覆盖检查，收敛至用户期望的五六片级别；保留明确装饰身份。
4. 验证不覆盖对象、出生点与建筑，且不影响主陆地连通。
5. 将装饰专项纳入默认回归，并为主可达性测试新增“只排除明确装饰核心”的规则，而不是取消普通高地断言。

### P2：单种子与最终交付

1. 关闭占用后构建宿主 `Release x86`，运行新增单种子用例；应比原 27 项多 1 项，不能用旧日志证明。
2. UI 手工测试高位输入、持久化、随机后固定重现；补中文非法种子文案。
3. 再检查 `git diff --check`、IDE 诊断和构建警告，记录最终 DLL 时间、测试边界。
4. 邀请用户复查整段岸崖灵动度和坡道截图；未视觉复核就明确说明。

## 11. 可直接使用的命令入口

在项目根目录 PowerShell 下：

- 专项并构建：`$env:RMG_TEST_CASE='reported-cliffs'; & './MapGenerator/Tests/RunTerrainTests.ps1' -Platform Win32`
- 装饰专项：`$env:RMG_TEST_CASE='decorations'; & './MapGenerator/Tests/RunTerrainTests.ps1' -Platform Win32 -SkipBuild`
- 完整悬崖组：`$env:RMG_TEST_CASE='cliffs'; & './MapGenerator/Tests/RunTerrainTests.ps1' -Platform Win32 -SkipBuild`
- 默认全量：`$env:RMG_TEST_CASE=''; & './MapGenerator/Tests/RunTerrainTests.ps1' -Platform Win32 -SkipBuild`
- 诊断开关：测试前设置 `$env:RMG_DIAG='1'`，查看 `MapGenerator/Release/rmg_diag.log`；确认当前进程环境，避免诊断跨次混淆。
- 宿主构建：`& 'C:/Program Files/Microsoft Visual Studio/18/Community/MSBuild/Current/Bin/MSBuild.exe' './FA2sp.sln' /m /p:Configuration=Release /p:Platform=x86 /v:minimal /nologo`
- 宿主单测：`& './Scripts/RunUnitTest.bat'`
- 格式检查：`git diff --check` 与 `git -C './MapGenerator' diff --check`。

说明：`-SkipBuild` 仅跳过生成器工程构建，脚本仍编译测试夹具并链接已有对象；**源实现改了就不能盲目 SkipBuild 使用旧对象**。`RunUnitTest.bat` 会隔离和恢复 DLL，运行前确认没有用户编辑器占用。

## 12. 交接底线

- 不删除 `.codebuddy`，不修改 `FA2pp`，不覆盖用户已有未提交改动。
- 不把位置变平、峰顶被削、岸崖被整片取消视作修复成功。
- 不把稀疏凹口或统计有一条坡道等同于整段岸崖距离变化。
- 不把模板测试等同于真实自动投放成功，不把旧 27 项单测等同于新用例通过。
- 不把不完整日志、DLL 时间更新或工具调用失败后的无输出当成完整验证。
- 下一步以补验证和定点修复为主，不再无依据扩大退岸、层间距和清理范围。
