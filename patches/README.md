[English](README.en.md) | **简体中文**

# 上游补丁

本目录是本模块对上游原版文件的 hook 补丁。模块实现不在这里，全部在仓库的
`src/` 下，随整个仓库挂载（或手动放置）到目标源码树的 `src/pc/sm64iquedx/`。

## 命名

```text
NN-原版文件名.patch              两个平台通用
NN-原版文件名.android.patch      仅 Android 使用
markers.txt                      补丁幂等校验表
```

`NN` 是应用顺序（两位数字，从 01 开始）。补丁内容按目标文件的原版路径组织，
例如 `02-pc_main.c.patch` 对应上游的 `src/pc/pc_main.c`。

## djui_modern 变体

`djui_modern` 与本模块都要改 `Makefile` / `Android.mk` 的 `SRC_DIRS` 那一行。
两个模块的普通补丁都基于改动前的原文，djui_modern 先装之后，上下文就变了，
补丁套不上。

所以每个被 djui_modern 改过的目标，另出一份 `.djui_modern.patch` 变体：

```text
NN-原版文件名.djui_modern.patch            桌面基线（已装 djui_modern）
NN-原版文件名.android.djui_modern.patch    Android 基线（已装 djui_modern）
```

变体的基线是"上游 + djui_modern 的改动"，内容是"基线再装上本模块"。
`tools/patch.sh --djui_modern` 时用它们替代同名普通补丁；没加时用普通补丁。

`markers.txt` 第 5 个字段是模式，取 `normal` 或 `djui_modern`。

## 平台三态

`markers.txt` 第 4 个字段是平台：

| 值 | 含义 |
| --- | --- |
| `any` | 该原版文件在两个分支上内容一致，两个平台都用这一份补丁 |
| `desktop` | 只用于桌面；同一文件另有 `.android.patch` 变体 |
| `android` | 只用于 Android；只有 Android 才有的目标（如 `Android.mk`）也归此类 |

第 5 个字段是模式：`normal` 常规，`djui_modern` 只用于装过 djui_modern 的目标树。

生成器按需产出：两个分支的原版文件内容一致时只出通用补丁并标 `any`；不一致
时通用版标 `desktop`，另出 `.android.patch` 标 `android`。

## 内容边界

补丁里只有四类内容：

| 类别 | 例子 |
| --- | --- |
| 构建接线 | `Makefile` / `Android.mk` 的 `SRC_DIRS` |
| 生命周期调用 | `sm64iquedx_init()`、`sm64iquedx_on_level_load()`、`sm64iquedx_on_rom_assets_loaded()` |
| 文本渲染入口 | 渲染器里的模块调用点 |
| 界面入口 | "其他"面板里的 DJUI 设置按钮 |

模块的字体、ROM 解析、编码转换、贴图覆盖等实现都不进补丁。

## 弱符号兜底

上游文件里对模块函数的调用点，各自带一份 `weak` 空实现：

```c
#if defined(__GNUC__)
__attribute__((weak))
#endif
bool sm64iquedx_is_cn_string(const u8 *str) {
    (void)str;
    return false;
}
```

模块在 `src/pc/sm64iquedx/` 提供同名强定义，链接时优先；模块缺席时原版文件
仍能编译和链接，上游源码树保持独立可构建。

`weak` 只写在定义上。加到声明上会把模块里的强定义也降级，链接后可能静默选中
空实现。

因为上游不能包含模块的任何头文件，钩子用到的类型定义放在上游
`src/game/segment2.h`（`Sm64IqueDxChar`、`Sm64IqueDxLabelId`、
`SM64IQUEDX_GLYPH_*`），模块的头文件从那里取。

## markers.txt

每行一条记录，五个字段：

```text
<补丁文件>|<目标文件>|<已应用标记>|<适用平台>|<模式>
01-Makefile.patch|Makefile|# iQue (Chinese) text pack module|desktop|normal
```

| 字段 | 取值 |
| --- | --- |
| 1 补丁文件 | 本目录下的文件名 |
| 2 目标文件 | 相对源码树根的路径，如 `src/pc/pc_main.c` |
| 3 已应用标记 | 该补丁引入、原版里不存在的一行文本 |
| 4 适用平台 | `any` / `desktop` / `android` |
| 5 模式 | `normal` / `djui_modern` |

已应用标记由生成器从补丁新增行里自动挑选：取一条原版中不存在、长度不小于 6、
且不含 `|` 的行。标记只由本补丁引入，因此不会与上游原有内容冲突。

`tools/patch.sh` 在应用前用它判断补丁是否已经打过，应用后再复核一次——复核不通过就立刻
反向回滚，不留半坏的源码树。

## 生成

补丁由干净的上游基线与打完补丁的结果树对比生成。结果树就是装好模块的源码树
本身：直接在那里改 hook，再把它作为 `--current` 传给生成器。

两个分支各自用自己的基线：桌面补丁来自桌面基线，Android 变体则把桌面补丁
**移植**到 Android 基线上再 diff，因此两个平台的改动内容必然一致，只有上下文
不同。

每个补丁生成后都要自检两遍：先用自己的 hunk 移植器复算（失败时能指出第几个
hunk 丢了），再用真正的 `git apply` 在临时目录里落地并逐字节比对。第二道不能
省——移植器为了跨分支移植允许锚点定位、允许丢弃尾部上下文，补丁的上下文与
真实上游不符时它照样成功，装机才炸（`Android.mk` 就出过这种）。

完整流程见 [docs/LAYOUT.md](../docs/LAYOUT.md)。

## 校验

生成后先跑静态检查，确认 hunk 行列数声明与 `markers.txt` 一致：

```sh
python3 tools/check_patch_integrity.py
```

它不读上游，查不出“上下文在上游里根本不存在”。那件事交给预检——按
`upstream.txt` 钉的 commit 取干净上游树，逐补丁 `git apply --check`（不带
fuzz），并断言检查到的补丁条数与 `markers.txt` 吻合：

```sh
sh tools/preflight.sh
```
