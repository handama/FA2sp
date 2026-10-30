# 植被密度与树种分布

本页记录第一版五倍密度的实现与验证。后续增加最大密度50%、Rough固定1.6倍及温带TREE28的内陆限制，见 `RMG_水岸陆地侧与植被加强.md`。

水密度和悬崖密度的翻译键分别为 `CTerrainGenerator.MgWater`、`CTerrainGenerator.MgCliffDensity`，中文、英文源语言文件及本地 Release 语言文件均已补齐。

## 地表密度

树木在 LAT、水岸沙地和结构接缝定稿后统一按最终地表分布；矿柱、岩石保留，重复占据同一格的地形对象合并。植被滑块为 0 时不生成树。

最大值以原有两次种树预算的五倍为目标。对同一张 100×100 纯默认地表样本，旧流程实际生成 980 棵，新流程生成 4804 棵，为 4.90 倍。平滑噪声形成疏密不同的树林，平均密度经过归一化；每格至多一个对象，避开覆盖物、建筑地基、出生点净场、水面、悬崖和悬崖斜坡图块。

| 最终地表（含相应 LAT） | 相对默认地表的种树概率 |
| --- | ---: |
| 默认地表 | 1.0 |
| RoughTile | 1.3–1.5 |
| SandTile | 0.3 |
| 温带内陆 GreenTile | 0.1，仅 TREE19、TREE28 |
| 雪地内陆 GreenTile | 0 |
| 紧邻实际水岸有效格的 GreenTile | 0.3，使用沿岸树种 |
| 水岸图块本身的完全干燥子格 | 0.3，使用沿岸树种 |

沿岸 GreenTile 是“不在 GreenTile 上放普通树”的特例，按沿岸沙地的稀疏程度处理。距离从实际存在的水岸 TMP 子格计算，不能把稀疏水岸图块的整个矩形视为水岸。GreenTile 使用相邻一格，沿岸 RoughTile 包括其后的一格地表。

定向样本中，默认地表 4804 棵、RoughTile 6725 棵、SandTile 1420 棵、内陆 GreenTile 459 棵；各自的 LAT 与本体使用同一规则。

## 树种

- TREE09、TREE16、TREE17、TREE18 在所有生成路径中禁用。
- TREE13、TREE14 使用沿岸 RoughTile、沿岸 GreenTile 和水岸的干燥子格；温带沿岸另加入 TREE20–TREE24。
- 温带内陆 GreenTile 只允许 TREE19、TREE28，其余普通地表使用普通树种池。
- 当高度达到 8 时，温带提高 TREE25–TREE27 的权重；雪地提高 TREE20–TREE28 的权重。地表的禁放或专用树种限制优先。

普通种树、微型地形装饰及最终批量分布共用选择函数。树和岩石名称使用永久存储，避免把临时字符缓冲区的地址保存到地图对象列表。

## 验证

```powershell
./MapGenerator/Tools/RunTerrainQuality.ps1 -Case vegetation
./MapGenerator/Tools/RunTerrainQuality.ps1 -Case micro-freedom
./MapGenerator/Tools/RunTerrainQuality.ps1
```

新增回归验证最大密度、各地表与 LAT 的比例、禁止树种、沿岸专用树种、两种气候的高度权重及批量分布的确定性。雪地只检查树种选择函数，实际整图样本仍使用温带。

32241671、37684046 两张 100×150、水60、悬崖100、植被100的完整地图，分别生成 1959、2154 棵树；检查每个对象的位置与树种，并检查整图结构约束。输出、树木坐标及回归日志位于 `MapGenerator/Release/VegetationQA/`。

最终 Release x86 编译 0 错误，29 项宿主单元测试、85 个注册地形组全部通过。20 张整图种子样本及新增的两张最大植被样本均无地形硬错误；4 项地图导入测试和 7 项独立 CLI 检查通过。
