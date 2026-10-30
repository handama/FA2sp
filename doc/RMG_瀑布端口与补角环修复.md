# 瀑布端口、补角环与首段自由连接（2026-10-26）

## 两个原始案例

设置均按温和、内陆、100×150、水60、悬崖100、植被50重现，使用编辑器UI种子的实际映射。

- 44359937，(195,160)：固定首段之外的两段悬崖没有接通。开放端点分别位于(194,160)与(197,160)，第二个端点超出了上一版四格搜索范围，所以未成为修补目标。错误的前侧墙脚把本应为高侧平地的位置降到了0。
- 44466421，(99,112)：C34、C39、C40、C33形成四块补角组成的独立环。每个端点都能找到方向、侧面和高程正确的相邻端点，原来的“开放端点数为0”检查会放过它；实际上四块全是高侧补角，没有低侧崖面或坑内地面。

修改前已在水体与水面装饰完成、区域划分之前保存了两张图的全部地图格、80字节工作格、完整R250状态（含高斯缓存）、基准高程、生成标记、瀑布开关和保护标记：

- `MapGenerator/Tests/Fixtures/44359937-waterfall-regions.bin`
- `MapGenerator/Tests/Fixtures/44466421-waterfall-regions.bin`

格式为Win32本地测试格式，magic为0x57545232，显式验证RNG对象尺寸和工作区边长，不序列化指针。重放加载同一输入和原始RNG状态后，继续实际区域、出生点、对象、丘陵、LAT和清理流水线。没有重新生成一张不同的地图来替代旧问题位置。

## 连接与拓扑修复

瀑布的两个悬崖端口现在直接加入连接约束。它们与普通崖片一样携带坐标、方向、Front/Back及基准高程，成为后续崖线必须连接的端点。

`BuildWaterfallMouth`不再预先放两块固定两格宽斜崖。区域地形形成后，连接器从实际瀑布端口选择合法崖片。搜索包含全部40种普通崖片，检查实际有效子格、占地、高程、地形对象及其他图块，整条接合路径验证后才写入。端点检查把瀑布本身也计入，因此新增一条真正连接到瀑布的路径才能满足“开放端点减少”的条件。

局部普通崖线的开放端点筛选由四格统一为六格，与终态检查范围一致，也不再把落在旧保护标记以外的真实端点筛掉。44359937的两个旧崖口得以进入同一次搜索，错用的前侧墙脚被移除，原位置恢复到周围平台的4级地面。取消固定首段后的全新生成同样覆盖这个边界情况。

闭合环额外检查组件的实际高程角色：靠近瀑布、每块都只有高侧子格、又独立闭合的组件没有任何低侧崖面，不能构成四级悬崖边界。现有这类补角环恢复为同高平地，新候选也会在写入前拒绝产生这种环。正常包含高低崖面和坑内地面的微观悬崖继续沿用原逻辑。

## 验证

`WaterfallTopologyFeedback`分别重放两个完整旧状态，并用当前生成器从头生成同样两个种子，四张完整地图均检查图块完整和瀑布附近无开放崖口。固定旧输入另检查(195,160)恢复平台高度、原四块补角环恢复平地。

`WaterfallFlexibleCliffStarts`使用真实TMP，在两剧场、四方向中分别构造直接连接单格直段与转角的输入，共16种情况。直接首段包括C18、C38、C8、C26，以及C22、C29、C2、C40，证明端部并不依赖固定两格宽首段。检查完整图块与主RNG不变。

`MapGenerator/Release/WaterfallTopologyQA/CheckConnections.py`独立读取编辑器的 `ConnectedTileDrawer.ini` 和真实TMP，验证九个终态样本的全部瀑布端口、近旁普通崖口、闭合高侧补角环和图块完整性。其历史输入验证必须重现44359937的两个开放端点以及44466421的一处补角环；本轮九个样本上述错误数均为0，记录在 `ConnectionAudit.json`。

自然样本已出现瀑布直接连接C30、C34等转角，另外两份此前的冻结岸线输入也继续验证。搜索不消耗主随机流。

## 图像与产物

目录为 `MapGenerator/Release/WaterfallTopologyQA/`：

- `Before-*-final.txt`、`After-*-final.txt`：同一真实旧输入的完整终态重放。
- `FrameworkComparison.png`、`NormalComparison.png`：完整框架素材与普通素材对照。
- `Capture.log`：修改前捕获和问题复现。
- `First.log`、`FlexibleFirst.log`、`NaturalSecond.log`：问题修复与首段自由连接的专项记录。
- `ConnectionAudit.json`：独立资产与接口检查。
- `Verified-0.log`至`Verified-3.log`：最终完整地形回归。

Release x86构建0错误，29项宿主单测及57组地形回归全部通过。四个最终分片退出码均为0，逐一核对源码中的测试注册名与日志开始/结束记录，无遗漏或重复。日志为 `Release/RMGWaterfallTopologyBuild.log`、`Release/RMGWaterfallTopologyUnitTests.log`，完整汇总为 `MapGenerator/Release/WaterfallTopologyQA/regression-summary.json`。

2026-10-26 12:48已安装到 `Release/FA2sp.dll`。原DLL备份至 `Release/RMGWaterfallTopologyBackup-20261026-124752/FA2sp.dll`。当时编辑器占用了旧DLL，因此另将旧模块移至同目录的 `FA2sp.loaded.dll` 后写入新版，未关闭编辑器；当前进程仍运行旧模块，需要重启编辑器生效。安装及哈希记录见 `Release/RMGWaterfallTopologyVerified/install.json`。

已确认FA2pp干净，用户的 `FA2sp/Ext/CMapData/Hooks.cpp` 与 `Release/fa2extra.mix` 保持原哈希。本轮未提交或推送。
