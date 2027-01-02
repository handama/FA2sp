# GameRules 离线读取与实机差分

核心位于 FA2sp/GameRules，已加入 FA2sp.vcxproj。触发与脚本编辑器共用的 NewParamTypes 严格下标列表已接入。地图 INI 读取、类型列表、覆盖物索引和部分素材查询也复用这些规则。独立工具直接编译同一份 C++20 源码，运行时无需 gamemd、Ares、Phobos 或 FA2。

## FA2SP 触发参数

FAData_TriggerAndScript.ini 中，行为 41 经参数 25 使用 515，行为 42 经参数 41 使用 539。标准版与 RevengeNow 的 515、527、539 均为来源 2。只有 StrictOrder=1 且 UseValue 不为 1 才计算注册表下标。下拉文本以零基下标开头，按显示名称排序不改变写入值。UseValue=1 继续保存 ID。FAData 自定义列表、未识别的节或缺失文件使用编辑器原有列表。

| LoadFrom | 计算范围 |
| --- | --- |
| 1 或 rules | 规则层。按游戏对象字段读取必要的 art 引用，不应用地图、模式或 AI |
| 2 或 rules+map | 规则层后应用当前地图 |
| 3 或 map | 只读取当前地图 |
| 7 或 ai+map | AI 和地图按场景阶段合并 |
| 10 或 ai | 只读取 AI |
| 4、5、6、8 | 分别读取 art、sound、theme、eva。对应名称可加 +map |
| 0 或 fadata、9 或 theater | 沿用对应编辑器数据源 |

### 共用加载路径

完整游戏 INI 在 CINIExt::LoadINIExt 中使用 GameRules::Ini。FAData 的 [Include]、原始粘贴和单节导入保留单独的编辑器行为。原始注册表重放使用 AssetLookup 按 [Filenames] 的 RulesYR、ArtYR、AIYR、SoundYR、EVAYR、ThemeYR 读取散装文件及 MIX。外部文件修改后需要重新加载。

- 现有 [ExtConfigs] 的 AllowIncludes 控制包含。IncludeType=false 读 #include，true 读 $Include。
- AllowInherits 控制继承。InheritType=false 处理 Ares 的 [子节]:[父节]，true 处理 Phobos 的 $Inherits。AllowPlusEqual 单独控制加号键。语法选项与下列读取、注册及挂载选项互相独立。
- AresIniCompatibility 合并重复节键查找、整值首尾字节裁剪和原 ExtendedValidationAres 长度检查。开启时中文引用可能被截断，键名保留。校验上限不改变具体读取函数的缓冲区。
- PhobosNumberParsing 控制数值解析。AresRegistryOrder 选择类型预注册与隐式引用顺序。PhobosDefaultProjectile 在基础规则完成后初始化 B48 默认投射物，先于模式及地图。
- AresMixOrder 控制语言包和 ares.mix 的挂载位置。UseStrictNewTheater 限制地图类型和素材回退。NewTheaterType 控制第二字母替换范围。
- 随附标准版与 RevengeNow 默认只开启上述五个兼容选项中的 AresRegistryOrder。选择 Ares 3.0 对照环境时还需启用 AresIniCompatibility 和 AresMixOrder。Phobos B44 对照使用 PhobosNumberParsing，B48 另启用 PhobosDefaultProjectile。独立工具的预设与用户偏好分离。
- CINI 每个节名和键名只能保留一个值。加载时将查询命中值写入编辑器字典，并展开可见的 Phobos 继承值。加载地图时记录包含文件内容、地图原值和合并后的值。保存地图和生成注册表快照时保留地图自身的包含指令及 $Inherits，未修改的外部键不写入地图，被覆盖的本地键保留原值。编辑器内修改过的值写入地图。保存时不再读取或改写外部文件。重新加载时仍按游戏的包含规则处理同名键。编辑器保留空值、长行、无末尾换行的地图行与原始注释。编辑器内存中已合并的重复项无法无损还原。
- 地图快照使用手动保存顺序，不写文件或改动键队列。编辑器不自动附加多人模式文件。完整实机回放仍可显式传入模式文件。

### 覆盖物

OverlayPack 的数字直接索引 OverlayTypes。MultimapHelper 对游戏规则和规则加地图两种来源分别缓存注册 ID 和原始键，保留首次注册位置。放置、墙体连接、网格浏览器、额外桥梁、渲染、缩略图、搜索和 Lua 通过同一顺序读取。地图重载或修改覆盖物列表会使按下标缓存的属性、图片与帧数失效。编辑器不会自动重写地图单元中已有的覆盖物编号。

## 已接入的 42 个节

| 来源或阶段 | 节名 |
| --- | --- |
| 原实机探针覆盖的 18 张表 | Countries、OverlayTypes、SuperWeaponTypes、Warheads、SmudgeTypes、TerrainTypes、BuildingTypes、VehicleTypes、AircraftTypes、InfantryTypes、Animations、VoxelAnims、Particles、ParticleSystems、Sides、WeaponTypes、Projectiles、Tiberiums |
| 颜色 | Colors、ColorAdd |
| ArtYR、SoundYR、EVAYR、ThemeYR | Movies、SoundList、DialogList、Themes |
| 地图及 AIYR | Houses、TeamTypes、ScriptTypes、TaskForces、Triggers、Tags、AITriggerTypes |
| 扩展列表 | AITargetTypes、AIScriptsList、DigitalDisplayTypes、SelectBoxTypes、RadiationTypes、ShieldTypes、LaserTrailTypes、AttachEffectTypes、BannerTypes、InsigniaTypes、TeamTargetTechnoTypes |

场景顺序依据 scenario.cpp 的 Read_All 调用顺序。TeamTypes 先读全局和局部，再读 ScriptTypes 和 TaskForces。Triggers、Tags、AITriggerTypes 按键注册。单人地图 Houses 使用地图值，缺失时回退到国家表。多人玩家依赖开局房间数据，未预测动态 Houses。Colors 每个名字按两种强度建立两个位置。AITargetTypes 和 AIScriptsList 允许多个内容相同的列表占据不同下标。

新增节的实机覆盖范围见文末。扩展隐式分配仍有待验证，RevengeNow 的 TeamTargetTechnoTypes 暂按显式列表首次出现顺序处理。Diff.py 会扫描随仓库发布的参数配置，核对所有游戏来源的 StrictOrder 节名均已登记。这项检查只验证参数覆盖，独立于实机下标差分。

## 独立运行

在仓库根目录用 PowerShell 执行，需要 MSVC 的 x86 工具链。

    .\Tools\GameRules\Build.cmd
    .\build\GameRules\Replay.exe test
    $exe = (Resolve-Path build\GameRules\Replay.exe).Path
    Push-Location build\GameRules\stock
    & $exe V tables rulesmd.ini artmd.ini > ..\vanilla.tsv
    Pop-Location

V、A、P 分别选择原版、Ares、Phobos 读取路径。当前按互斥方式建模，按实际启用的功能选模式。Bluehaze 实测时 Phobos 的包含与继承开关都关闭，使用 A。

    Push-Location E:\YURI\模组\Bluehaze_dev
    & $exe A tables rulesmd.ini artmd.ini mpmeatmd.ini spawnmap.ini aimd.ini > ..\bluehaze-tables.tsv
    Pop-Location

source 子命令把第五个命令行字段（原模式文件位置）解释为 LoadFrom。例如 Replay.exe V source rulesmd.ini artmd.ini rules+map probe.ini。trigger 子命令复用编辑器的 TriggerRegistry::Tables，可用原始地图替代内存快照，输出初始化与地图应用后的表。差分脚本另行核对这条路径的 18 张实机表。

tables 接受 rules、art、模式、地图、AI 五个相对路径，后三项可省略或用 - 占位。工具按工作目录读取散装文件及包含文件。输出以制表符分隔，stage 为阶段，table 为表名及长度，id 依次给出零基下标、ID、首次注册层、节、键。查看最终顺序时选 ScenarioEnd。AfterAnimList 和 AfterObjects 会在多个层中出现。

在探针样本目录执行 Replay.exe A inspect 0 map 可查看文件顺序、物理条目、Animations 枚举、查询和显式注册。0 为初始加号计数，非地图去掉 map。默认读取 probe.ini，有 rules.flag 则读取 rulesmd.ini，有 second.flag 则向同一对象继续载入 second.ini。queries.tsv 每行依次为节、键、默认值。

## 接入示例

    using namespace GameRules;
    Session session{Engine::Ares, readFile};
    Ini rules(session), art(session), mode(session), map(session), ai(session);
    Registry reg;
    if (!rules.load("rulesmd.ini") || !art.load("artmd.ini")) return false;
    reg.apply(rules, art, "rules");
    if (!mode.load("mpbattlemd.ini")) return false;
    reg.apply(mode, art, "mode");
    if (!map.load("spawnmap.ini", true)) return false;
    reg.apply(map, art, "map");
    if (!ai.load("aimd.ini")) return false;
    reg.scenario(map, &ai, map.getBool("Basic", "MultiplayerOnly"));
    auto index = reg.indexOf(Type::Animations, "SMOKEY2");
    const auto& weapons = reg.entries(Type::WeaponTypes);

readFile 接收 std::string_view，按游戏搜索优先级返回原始字节 std::optional<std::string>，缺失返回 std::nullopt。接入时需要编辑器提供 MIX 和未保存地图的内容。每个游戏加载会话共享 Session，包括 Ares 的加号计数。每个 CCINI 对象单独建立 Ini，查询会更新索引缓存。不要在多个线程间共享这些可变状态。模式和 AI 文件按实际场景选择。可以在模式层后复制 Registry 作为地图加载起点，同时保留会话计数和 art 的查询状态。

physical() 保留重复项及顺序，enumerate() 按物理键逐次查值，get() 查询单项。复用读缓冲区用 readInto()。注册表按加载阶段处理显式项与对象字段的隐式引用，不能仅对节中的数字键排序。调用 apply 时可传观察回调定位首次顺序分歧。

## 复跑本机实机记录

    python Tools/GameRules/Diff.py ..\ra2_decomp E:\YURI\模组\INI_TEST

可追加 --only ini 或 --only tables。完整运行写入 build/GameRules/all-summary.tsv 和 all-diff.tsv。后者按样本、阶段、字段给出差异数和第一个不同位置。差异导致非零退出。请保持 Python 断言开启。

- 315 项独立检查不需要本机游戏数据。完整差分需保留 ra2_decomp/build 中的 vanilla、maptest2、ini-matrix、ini-paired、yr-registry-results，以及 INI_TEST/INI-Cross 索引指向的记录和同级 Bluehaze_dev 目录。
- 将原版实际读取的 rulesmd.ini、artmd.ini、mpbattlemd.ini、aimd.ini 放在 build/GameRules/stock。本机已准备，未随源码提交。原版场景采用 MPBattleMD。Bluehaze 地图变体在临时目录重建并校验哈希。
- 本次 576 份加载记录含三种模式各 141 份地图批读及 153 份 Ares 路径样本。核对了 715696 条物理键值、101695 次字符串查询，以及文件、节、枚举等，差异为零。地图 load 返回 2 归一为成功。
- 原版 RulesOnly、45 个场景（三种模式各 15 个）及 Bluehaze 原图和变体核对了 18 张表。对照初始化、地图加载、场景结束及已有的第 150 帧快照，另在动画列表与对象加载后单独核对动画和武器。跨阶段累计 295669 个动画位置和 88436 个武器位置，差异均为零。原版纯规则为 621 个动画和 204 个武器，Bluehaze 原图为 927 和 333，变体为 930 和 333。

覆盖范围限于已记录路径。尚未逐项实测所有扩展字段的隐式注册、类型化读取和不同版本的排序差异。地图 Digest 只模拟读取时对节的处理，不验证摘要。循环引用采用有限保护，未模拟悬空指针、崩溃等未定义行为。

### 新增实机回放

P48 启用 Phobos B48 默认投射物，P 保留 B44。使用 Replay.exe animations results.tsv 验证动画文件名，测试输入为 artverify0 下的实机记录。该测试按已知文件集合选图，不验证宿主进程实际挂载或逐帧绘制。

补充样本包括 39 局，每局 24 张表，合计 100550 个条目，另有 1128 次字符串查询和 1929 条动画文件名对照。已知的 B48 额外投射物和 Ares 中文裁剪差异已修复。

### 宿主和新增注册表验证

原版、Ares 3.0、Phobos B44 分开运行。六种地图类型各跑到第 150 帧。FA2SP 测试副本依次打开温带、雪地、城市、新城市、沙漠和月球，调用正式的参数加载、整图渲染、地形历史和地图保存路径。测试代码只存在于独立副本中。复测见相邻 ra2_decomp 仓库的 tools/yr_registry/complete_check.py。

- 18 次地图加载各验证 515、527、539 和临时的覆盖物、纯 rules 动画参数，共 32412 个列表位置。四个 rules+map 列表用实机数组对照，另在编辑器中追加一个动画并核对其新下标。纯 rules 用离线基准核对，不得出现该动画。
- 三种配置均保存并重开了编号 256 的覆盖物。历史记录撤销恢复为空，重做恢复为 256。当时的包含与继承测试针对旧版展开保存行为，不覆盖当前的包含指令保留逻辑。
- 18 张整图使用编辑器导出。每次对照五个动画的文件名和 SHP 宽度，含 GAPOWR_A。雪地使用 GAPOWR_A.SHP，其他五种地图类型在此样本中使用 GGPOWR_A.SHP。文件来源和渲染画面分开验证，没有进行游戏逐帧像素比对。
- 21 局媒体及颜色样本对照 SoundList、DialogList、Themes、Movies、Colors 和 ColorAdd。ColorAdd 只有 16 个物理位置，未命名尾部按零值校验，列表仅展示已命名项。多人 Houses 的真人和电脑位置由开局参数产生。
- 另外 3 局使用本地 Phobos 3b8dcc1eb 测试构建对照十个扩展列表。RadiationTypes 在显式规则条目之后补 Radiation，地图条目继续追加。AITargetTypes 和 AIScriptsList 仅按逗号拆分。无效目标被跳过，空列表仍占一个位置。以上两组总计 156 张表、25964 个位置。
- RevengeNow 配置 568 指向 [TeamTargetTechnoTypes]。本机样本的 37 项与该小节一致。[General] 的同名键只列了前 34 项。尚无该版本运行时数组的独立证据，不能据此确定最后三项在该模组内是否可用。

### 手动核对触发参数

组合开关按各项功能中最晚引入的版本标注，并在版本号后加 `+`。无法确认起始版本的 Ares 功能只标 `Ares`。实际差分基准为 Ares 3.0，未逐版运行旧版 DLL。

| 功能 | 版本依据 |
|---|---|
| 包含和 MIX 加载 | 0.1 已有 [#include](https://github.com/Ares-Developers/Ares/blob/0.1/Misc/Includes.cpp)、[提前加载扩展包](https://github.com/Ares-Developers/Ares/blob/0.1/Misc/Bugfixes.cpp#L47-L63)和 [ares.mix](https://github.com/Ares-Developers/Ares/blob/0.1/Ares.cpp#L43-L46)。 |
| 小节继承 | 0.1 和 0.1p1 没有该实现。[0.2 的 IniSectionIncludes](https://github.com/Ares-Developers/Ares/blob/0.2/src/Misc/IniSectionIncludes.cpp) 在解析小节头时查找并复制父节。 |
| NewTheater | [0.2 的素材读取](https://github.com/Ares-Developers/Ares/blob/0.2/src/Ext/TechnoType/Hooks.Art.cpp#L65-L107) 对首字母放宽到 A-Z，第二位仍须为 A 或 T，动画查找失败再尝试 G。严格查找也适用于原版尤复。 |
| 类型注册顺序 | [0.1 预注册 WeaponTypes](https://github.com/Ares-Developers/Ares/blob/0.1/Ext/Rules/Body.cpp#L55-L65)，[0.2 注册 NukePayload](https://github.com/Ares-Developers/Ares/blob/0.2/src/Misc/SWTypes/Nuke.cpp#L24-L32)。[0.9 的武器 Anim](https://github.com/Ares-Developers/Ares/blob/e88e09e3fc2e29370b74047fd8656dbddb207101/src/Misc/Bugfixes.Buffer.cpp#L272-L283) 经 [Parser 查找已有类型](https://github.com/Ares-Developers/Ares/blob/e88e09e3fc2e29370b74047fd8656dbddb207101/src/Utilities/Parser.h#L139)，不再因该字段追加动画。0.8 发布提交 23da0b22 尚无这个钩子。 |
| Ares INI 兼容 | 早期的[列表缓冲区扩展](https://github.com/Ares-Developers/Ares/blob/0.1/Misc/Bugfixes.Buffer.cpp#L24-L40)只覆盖部分字段。公开主线截至 [0.A](https://github.com/Ares-Developers/Ares/commit/f642263ec12dd393bdc02ba122e63d87cd09faaa)，未找到 Antares 的 IniIndex.cpp 中的查找和字节裁剪钩子。起始版本不确定，因此只标 `Ares`。 |

Phobos 数值读取、包含和继承标注 B34+。为兼容已有配置，“使用 Phobos 的类型注册顺序”继续读取 PhobosDefaultProjectile。当前该开关控制 B48 新增的默认投射物位置，不会切换 AresRegistryOrder，也不会改变 42 号行为使用的武器表。

使用原版 rulesmd.ini、artmd.ini 和没有额外注册项的地图，切换设置后重启。以下为从 0 开始的下标，匹配的是 ID，不含界面翻译。

| 入口 | 原版或单独使用 Phobos | 开启 Ares 注册顺序 |
|---|---|---|
| 事件 20，车辆 527 | 80 VISC_LRG，81 VISC_SML | 相同 |
| 行为 41，动画 515 | 608 WCLBOLT2，620 xxxx | 608 SMOKEY2，615 xxxx |
| 行为 42，武器 539 | 2 Vulcan，3 RedEye2 | 2 NukePayload，3 Vulcan |
| 行为 88，粒子系统 534 | 末项 13 SmallGreySmokeSys | 末项 12 PsychCloudSys |

可在测试地图的 [MTNK] 写 Primary=FA2CheckGun，在 [FA2CheckGun] 写 Anim=FA2CheckFlash，无须将这两个名字写到注册表。原版底包下 42 号会多出 204 FA2CheckGun。原版顺序下 41 号还会多出 621 FA2CheckFlash，Ares 顺序下不会从武器 Anim 追加该动画。测试仅核对序号，不要求提供同名素材。
