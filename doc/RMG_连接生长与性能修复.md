# 连接生长、刻坡落地与重复生成修复

## 用户反馈样本

- 862116687：80×80，水60、悬崖100，104,86 的坡口悬在两块悬崖之间。
- 862388203：100×150，水60、悬崖100，长直墙、同向阶梯与转角串过度重复。
- 连续生成后，水面残留旧树和矿柱；小岛、高地、坑缺少自由变化；生成变慢。

## 实现

微观生成改为直接扩展编辑器连接点。每一步按位置、相反方向及 Front/Back 匹配选择真实片型，在固定预算内形成单个闭环；检查完整占地、自交和内外侧后才填平地。高地和坑分别保留正确的高低侧，沙岸同时检查每个单位边界顶点。生产入口不再先造高度掩码再反解整圈。旧高度掩码入口只用于保留 seed 3、11 的参考回归。坑优先使用更紧凑的随机生长范围，在面积较小的高地上也能放下。

小岛保留 4–16 格实际干地、沙地、树和石头；7/8/14 号礁石受保护；被新岸线或沙地触及的旧多格水面整片处理。大高地保留普通坡和地表装饰。独立微观地形的完整矩形及外侧缓冲必须平坦、无其他悬崖、坡道、对象或海岸，避免两片独立悬崖紧贴冲突。

刻坡通过事务模拟完整 builder，验证实际坡带的落地边，同时保护写入区域外一圈已有坡口。预览与提交使用同一验收，失败时恢复格子、工作标记和随机数。不能再仅凭中心走廊的高低两级就认定坡道可用。

大轮廓识别长直边及同向阶梯串，做不同宽深的局部凹入变化；保留原有高地连通和预留坡口，并通过原有合法崖面检查。避免整体扰动距离场导致狭窄通道被崖片占地封住。

对象清理由持久化 [Terrain] 节开始，选区按 x*1000+y 解码，整图清空全节；放新对象之前重建宿主对象数组和多对象缓存。修正 CTerrainData / CSmudgeData 的 Y/X 字段顺序造成的非对称选区错误。保留选区外数据和清理前的撤销记录。

## 框架模式

预览按 Hooks.INI.cpp 的顺序，叠加 MIX 内 fa2extra_temperatmd.ini 后解析 NewMarbleMadness 命名节，继承 CustomPalette，并使用 HeightBase 画普通平地、MMRampBase 画普通坡面。不是只读原始 MarbleMadness。资源按 MIX 文件索引只读提取到 QA 缓存，不修改 fa2extra.mix。

可复用工具：MapGenerator/Tests/RenderFramework.py。从仓库根目录运行，参数为 dump、输出 PNG、--center x y、--radius n。缺失任何实际使用的框架图像时报告失败。已读取24个 NewMarbleMadness 命名节；两个反馈样本的新旧 dump 加微观样例共1487种瓦片/子块/高度/坡型组合已逐一加载，缺图数为0。缓存会校验 MIX 当前内容；缺少 TMP 或调色板直接报错，不使用替代图像。

历史坡口使用独立保存的地形片段，分别验证 838294875 的 C18 墙脚配对与 838361234 的 C26→C22 连接；新生成轮廓变化后不再把旧坐标硬套到新的地形上。四个旧反馈种子仍运行完整流水线，检查完整崖片归属、微观地形数量和岛屿面积。

## 验证记录

- 微观专项：两剧场共192个样本全部成功，逐片通过独立读取编辑器 INI 的端口检查；高地32种、坑32种、小岛24种轮廓；小岛9种面积，包含4格和16格。
- Release x86 构建：0 errors。
- 宿主单测：29项通过，包括非对称选区、重复清理、树/矿柱及选区外保留。
- 完整地形回归：39/39组用例全部通过；4/4个独立批次均为0失败，覆盖历史截图、坡道落地、桥梁寻路收益、微观连接、礁石与多格水面保护、海岸间距和高地可达性。合并日志为 MapGenerator/Release/RMGNextCompleteRegressionFinal.log；逐项完成记录为 MapGenerator/Release/NextQA/regression-summary.json。

基线两个样本的微观阶段约3.7秒和18.5秒；当前约0.14秒和0.30秒。实际机器计时会波动，最终数据见 MapGenerator/Release/RMGNextComplete-3.log。上述数值是 CreateHills 阶段（含微观生成）的核心计时，不含编辑器图像加载和界面重绘。

已于2026-10-25 22:24更新正式 Release/FA2sp.dll。已打开的编辑器继续使用其加载的旧模块，重启编辑器后使用新版本。

- 新DLL SHA256：324CEF90D235241A24BE42DB912F6BA65E0427D82DAAC2E54191D750EECA8562。
- 原DLL备份：Release/RMGNextBackup-20261025-222420/FA2sp.dll。
- 安装与源文件校验：Release/RMGNextVerified/install.json 和 source-sha256.json。
- 完整框架对照：MapGenerator/Release/NextQA/complete-framework-comparison.png。
- 12种微观连接生长样例：MapGenerator/Release/NextQA/connected-growth-framework.png。
- 框架配置与缺图检查：MapGenerator/Release/NextQA/framework-coverage.json。

FA2pp 子模块保持干净，fa2extra.mix 未修改。
