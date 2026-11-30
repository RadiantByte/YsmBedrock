# LeviLamina 26.60.10 客户端适配

2026-11-29 开发包面向 Windows x64、Minecraft 1.26.60.05。构建使用 LeviLamina 客户端标签 `v26.60.10`（`5ae3445e`）和 `26.60.5-client.18` 符号数据。已发布的 0.29.45 使用 26.60.9。上游对比涉及 94 个文件，其中 36 个位于客户端专用源码目录。[官方版本](https://github.com/LiteLDev/LeviLamina/releases/tag/v26.60.10) · [两个标签的差异](https://github.com/LiteLDev/LeviLamina/compare/v26.60.9...v26.60.10) · [客户端运行时数据](https://github.com/LiteLDev/bedrock-runtime-data/releases/tag/v26.60.5-client.18)

| 模组功能和源码入口 | 新版提供的内容 | 对当前实现的影响 |
| --- | --- | --- |
| 装备挂点及双持，`src/Mod.cpp`、`src/NativeRenderBindings.cpp` | `DataDrivenModel::setupAttachableNoChecks` 提供本次准备的视角和 `runParentSetup` | 现已用实际视角选择手部骨骼，并让游戏继续决定是否准备父模型。旧符号数据使用外层准备入口。普通物品只有一个可见编号挂点时，将该挂点保留到当前玩家绘制结束。 |
| 望远镜动作，`src/AnimationRuntime.cpp` | `Player::isScoping()` 可读取玩家的瞄准状态 | 当使用中的物品栈缺失、只有一只手持望远镜时，可恢复正在使用的那只手，供手部动作和 `query.is_using_item` 使用。两手都有望远镜时由原版使用槽位决定。 |
| 第一人称换物，`ItemInHandRenderer::HandAnimationState` | 可读屏幕当前绘制的物品、槽位和前后两帧举起高度 | 适合下一步修复快速换槽时模型动作与手里上一件物品错一拍的问题。应只在第一人称手部表现中使用，本轮未接入。 |
| 第一人称与 Arke 阴影，`src/Mod.cpp` | `InGamePlayScreen::$_shouldRenderFirstPersonObjects` 可定位 | 屏幕级判断适合检查这一帧是否允许画手。是否对当前网格使用第一人称处理，仍取决于实际绘制阶段。保留世界、手部及 UI 的现有判断 |
| 发光与法线，`src/NativeBoneVisual.cpp`、`src/NativeTextureUpload.cpp` | RenderDragon 补充了材质 pass、采样器和资源管理器声明，部分方法仍标为 `MCNAPI` | 继续复用已加载的实体材质和纹理。新增字段可以用于定位当前 pass，单凭头文件无法证明能为 Arke 注册自定义材质或替换最终光照 |
| 菜单与输入，`src/NativeYsmUi.cpp`、`src/Mod.cpp` | HUD tick、生存 HUD 可见性以及渐变渲染有更多可定位入口 | 这些入口处理 HUD 生命周期或绘制。菜单仍需现有鼠标捕获、触摸命中和预览绘制 |
| 作者音效，`src/NativeModelAudio.cpp` | `SoundEngine::$play`、`$playUI` 等入口可定位 | 原生已注册音效可从播放入口观察。作者包内音频仍需要解码、实例管理和空间位置更新 |
| 房间同步，`src/NativeRoomTransport.cpp` | 原版登录、初始化和属性包补充了声明。本次标签差异未改动 `ll/api/network` | 保留业务包注册、按连接校验对端能力和分别向房主、客人发送的逻辑。收到原版初始化包不能证明对方支持 YSM 协议 |
| 天气及露天查询，`src/NativeBlockQueries.cpp` | 可取得列顶部降雨位置 | 原有查询结合能否看见天空、固体及流体遮挡高度，供作者脚本使用。不能直接用降雨高度代替这两个条件 |

安装器现在接受 26.60.10。打包回归从 `lip.toml` 读取客户端版本，与 `xmake.lua` 比较，再用该版本实际运行安装脚本，另测旧版本升级和未支持版本拒绝。

## 2026-11-29 依赖升级验证

首轮回归日志中的 0.29.46 是当时的临时标识。开发包已恢复 0.29.45 清单并改用日期命名。

- Windows x64 客户端 Release 构建成功。使用本次构建的 `ysm-inspect.exe` 跑过 973 项自动回归。
- 同一份模组 DLL 在 BeDD 的平坦世界分别用 26.60.10 和 26.60.9 实机加载了临战爱丽丝。26.60.10 下可见机甲、烟尘及动作转盘，能通过转盘解除机甲。第三人称木矛、第一人称重锤均有画面。
- 解除机甲后静止持重锤，两个加载器上都记录到了 `minecraft:mace` 和第 3 个右手挂点（掩码 4），第三人称画面仍难以辨认独立锤头。这是依赖升级时留下的现象。下节记录了继续追踪普通物品绘制后的结果。
- 生成的 DLL 从 LeviLamina 直接导入 80 个符号，26.60.7、.8、.9、.10 的加载器 DLL 均提供这些符号。26.60.7、.8 的游戏内行为未复测。多人跨网同步、Arke 高频阴影及 RTX 材质也未在本轮验收。

## 新接口实机实验

在独立 BeDD 实例开启 Arke 和 Photon，解除临战爱丽丝的机甲，依次手持木矛、重锤、弓、盾牌和三叉戟。第三人称和第一人称各测一遍，在第一人称额外按两次 F1。测试模组观察原始调用并原样传递参数和返回值。

| 入口 | 观察结果 |
| --- | --- |
| `DataDrivenModel::setupAttachableNoChecks` | 五件物品均在两种视角触发，主手槽均为 5。第三人称的 `firstPerson` 为 false，第一人称为 true。这些样本的 `runParentSetup` 均为 true。爱丽丝的重锤确实进入了附件准备阶段。 |
| `InGamePlayScreen::$_shouldRenderFirstPersonObjects` | F5 切入第一人称时观察到 true，切回第三人称时观察到 false。F1 隐藏再显示 HUD 期间，画面中的手持物随之隐藏和恢复，日志没有记录到该函数返回值切换。仅用该返回值无法识别这次 F1 操作。 |

可用 `xmake YsmAttachableProbe` 构建独立测试 DLL。将其放入 26.60.10 **测试实例**的 `mods/YsmAttachableProbe/`，使用客户端模组清单，`name` 填 `YsmAttachableProbe`，`entry` 填 `YsmAttachableProbe.dll`。在 `logs/latest.log` 按模组名筛选，可见注册结果、参数和绘制记录。附件准备按参数组合去重。普通物品绘制另采集有上限的矩阵样本。玩家安装包只包含常规模组。

## 第三人称重锤和望远镜

2026-11-29，BeDD 平坦测试世界，Minecraft 1.26.60.05，LeviLamina 26.60.10，临战爱丽丝原包。通过动作转盘解除机甲，静止切到 `minecraft:mace`。原包右手挂点为 `RightHandLocator3`，父骨骼为 `RightHand3`。导入后的同一挂点为 `__ysm_rightitem3`。游戏主手装备槽为 5，YSM 的右手可见挂点掩码为 4。这两个数分别表示槽位和挂点。

装备准备结束时，原版 `rightitem` 和第 3 挂点的矩阵相同。重锤最终由 `ItemInHandRenderer::renderItem` 在附件绘制之外提交，较早还原的 `rightitem` 使普通物品层使用了隐藏挂点。修复在当前玩家本次世界绘制期间保留唯一可见的编号挂点，绘制结束时还原。望远镜换回重锤时，主手附件槽可能保留前一件物品的子组件，因此子组件是否存在不能决定普通物品层用哪个挂点。

定位记录和同机位对照在 `build/verification/2026-11-29-equipment/`。`baseline-grip.txt` 包含原始准备和绘制记录，`mace-side.jpg` 是仅接通准备接口时的画面，`retained/mace-side.jpg` 是将挂点保留到玩家绘制结束后的画面。`retained/grip.txt` 含中间版本成功的非零缩放和切换装备后归零的样本。

本地玩家右键使用和松开望远镜时，使用手依次为未使用、主手、未使用，动作在使用期间进入 `use_mainhand:spyglass`。当原版没有提供使用栈时，公共状态采集器可读取 `Player::isScoping()` 并从双手物品判断使用手。尚缺观察端只收到瞄准标记时的双人复验。

最终测试包在同一平坦世界再次通过转盘解除机甲。直接取重锤、改持望远镜并使用、松开后切回重锤，两次持锤均实测为右手第 3 挂点。切回时第三人称普通物品绘制的三个缩放轴均为 0.410，近景中可见锤头。最终记录为 `accepted/third-grip/{mace-state.json,after-spyglass.json,grip.log}`，画面为同目录的 `mace-side.jpg` 和 `close-after-spyglass.jpg`。973 项离线回归通过，日志为 `accepted/regression.txt`。本轮仅对本机视角进行了画面验收。
