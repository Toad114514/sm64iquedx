[English](README.en.md) | **简体中文**

# sm64-iquedx

用于 Super Mario 64 Co-op Deluxe 的《神游马力欧64》汉化资源模块。

本项目以 sm64coopdx-Chinese 为上游，借鉴 `djui_modern` 的模块结构：仓库根目录
保存全部模块实现，安装到目标源码树时挂载为 `src/pc/sm64iquedx/`，对原版文件
只应用少量 hook 补丁。

## 功能

- 设置 → 其他 → "sm64iquedx设置"打开二级菜单，左侧列表、右侧说明。
- 五个开关：中文字库（神游）、中文字库（DJUI）、中文文本（神游）、
  中文纹理（神游）、彩色中文标题（神游）。带（神游）的几项读取神游 ROM，
  中文字库（DJUI）直接用上游打包的 Unifont 图集（6791 字），不需要 ROM。
- 两套中文字库互斥，打开一套会关掉另一套；中文文本任意一套字库都能配。
- 开关状态保存在可执行文件旁的 `sm64iquedx.cfg`（Android 与 `dynos/`、`mods/`
  同级），手工编辑同样生效。启动时若 ROM 缺失却开了神游那几项，这几项还原为
  关；ROM 存在但只开文本、两套字库都关着时，神游那几项还原为全开。
- 支持桌面端及 Android 构建，可叠加 `djui_modern`。
- 模块缺席时上游源码树仍可独立编译：原版文件里的调用点带 `weak` 空实现。
- 界面文本编译在模块内，`lang/` 每个语言一个 ini，覆盖与 `djui_modern` 相同的
  12 种语言；缺键在运行期回退到英文。

## 使用

需要合法的神游 ROM。MD5 为：

```text
29047fba820695bd14c5bd7aa1aa4400
```

将 ROM 放到游戏目录、其一级子目录或用户目录，文件名任意；模块识别后会复制成
用户目录下的 `baserom.cn.z64`。模块只读取该文件，不包含 ROM 或任何神游资源。

## 安装到上游源码树

安装脚本沿用 `djui_modern` 的参数和行为：

```sh
sh install.sh --root /path/to/sm64coopdx
sh install.sh --android --root /path/to/sm64coopdx
sh install.sh --root /path/to/sm64coopdx --no-submodule --dry-run
sh install.sh --root /path/to/sm64coopdx --revert
```

目标源码树里已经装了 djui_modern 时，加 `--djui_modern`：两个模块都要改
`Makefile` / `Android.mk` 的 `SRC_DIRS` 那一行，普通补丁的上下文会因为
djui_modern 先改过而对不上，这时改用 djui_modern 专用补丁。

```sh
sh install.sh --root /path/to/sm64coopdx --djui_modern
```

安装器要求目标是 sm64coopdx 源码树，并至少包含 `Makefile`、`src/pc/djui/`、
`src/pc/djui/djui.c`、`src/pc/pc_main.c`。

默认把本仓库作为子模块挂载到目标源码树的 `src/pc/sm64iquedx/`，补丁从模块目录
读取并应用。模块目录已存在时跳过挂载。

`--no-submodule` 不操作 git，此时模块目录必须已经存在：把本仓库整个复制到
目标源码树的 `src/pc/sm64iquedx/`，然后在该目录里执行：

```sh
sh src/pc/sm64iquedx/install.sh --no-submodule
```

也可以直接把脚本管道给 bash，位置参数为模块分支：

```sh
curl -LSs https://raw.githubusercontent.com/Shangshanruo666/sm64iquedx/main/install.sh   | bash -s main --root /path/to/sm64coopdx
```

## 打包

编译完成后（`build/us_pc/` 里有产物），用 `tools/package.sh` 出包。它先按上游
发布包的文件清单收集成 `dist/`，再调 `platform/<平台>/mk*.sh`：

```sh
# 本机能打几种就打几种（Linux 是 deb/rpm/arch/zip，Windows 是 setup.exe/zip，
# macOS 是 dmg/zip），缺工具只警告不中断
sh tools/package.sh -f all

# 只出某一种
sh tools/package.sh -f deb
sh tools/package.sh -f zip

# Android：先把 Gradle 产物收进 dist/
sh tools/package.sh -f no --apk
```

常用选项：`--root`（源码树）、`--build`（默认 `build/us_pc`，会兜底找
`build-*/us_pc`）、`--dist`、`--version`（默认读 `upstream.txt` 的 `version`）。
包与 `dist/` 一起落在**源码树根**，不会掉进模块目录。

## 仓库结构

```text
sm64iquedx.c                 模块生命周期与状态
sm64iquedx.h                 模块对外接口
sm64iquedx_config.c          配置读写与启动校验
sm64iquedx_config.h          配置接口
sm64iquedx_djui.c            设置入口
sm64iquedx_settings.c        二级菜单
sm64iquedx_lang.c            语言表查询
sm64iquedx_lang_data.h       语言表，由 tools/make_lang_c.py 生成
sm64iquedx_font.c            字形绘制
sm64iquedx_unifont.c         DJUI 字库，读上游图集
sm64iquedx_unifont.h         DJUI 字库接口
sm64iquedx_rom.c             ROM 资源解析
sm64iquedx_rom_finder.cpp    ROM 查找
sm64iquedx_textures.c        神游贴图覆盖
sm64iquedx_unicode.c         文本编码转换
sm64iquedx_text.c            课程名装饰剥离
sm64iquedx_intro_data.c      标题画面几何
data/                        字体编码、贴图约束、固定标签与对话索引
lang/                        界面文本，每个语言一个 ini
patches/NN-文件.patch        上游 hook 补丁
patches/markers.txt          补丁幂等校验
platform/                    发布包脚本（deb / rpm / pacman / dmg / setup.exe / zip）
tools/package.sh             打包入口：收集 dist/ 并调 platform/ 脚本
tools/preflight.sh           补丁预检：把 patches/ 装到上游 pin 的 commit 上
tools/                       补丁生成、语言表生成与静态校验脚本
```

补丁列表见 [patches/README.md](patches/README.md)，开发约定见
[docs/LAYOUT.md](docs/LAYOUT.md)。

## 构建工作流

工作流先安装 `djui_modern`，再在同一个上游树中安装本项目，最后执行游戏构建。
两个模块各自维护补丁和 markers，不在 workflow 中重复拼接上游源码。

## 补丁预检

补丁的敌人是上游漂移：hunk 上下文一对不上，装机当场失败，而生成补丁的机器
可能毫无感觉（某些补丁只在 Android 目标应用，桌面目标压根不走它）。

```sh
sh tools/preflight.sh                        # 原版 / 汉化版 / Android 版 / Android 汉化版
sh tools/preflight.sh --targets cn           # 只验一个
sh tools/preflight.sh --tree ~/sm64coopdx    # 改验一棵现成的树
```

它按 `upstream.txt` 钉的 commit 浅取干净上游树，把本模块拷进去，跑
`install.sh --dry-run --strict`（逐补丁 `git apply --check`），再断言"实际检查
的补丁数"等于 `markers.txt` 里该平台应检的条数 —— 否则路径写错、补丁被静默
跳过也会绿。

为什么加 `--strict`：装机时 `install.sh` 会退到 `patch --fuzz=2` 兜底（能装上
比装不上强），但 fuzz 意味着上下文已经对不上原文、补丁是靠邻近行猜着插进去
的。发布前必须让这种"只是还没崩"的补丁现形，所以预检不允许 fuzz。
不编译，几分钟出结果。

`.github/workflows/preflight.yml` 每周一自动跑一次，改补丁时也会跑。它是一道
独立于编译的哨兵：上游一漂移就红，不用等五个平台的编译都跑完。

## 说明

本仓库使用 MIT License。`platform/windows/ChineseSimplified.isl` 来自
[kira-96/Inno-Setup-Chinese-Simplified-Translation](https://github.com/kira-96/Inno-Setup-Chinese-Simplified-Translation)，
使用 MIT License。游戏与汉化资源版权归原权利人所有。
