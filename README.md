[English](README.en.md) | **简体中文**

<div align="center">

# sm64-iQueDeluxe

**适用于 Super Mario 64 Co-op Deluxe 的《神游马力欧64》ROM 汉化资源兼容补丁**

<img src="./screenshot/title.png" width="800"/>   


<img alt="sm64coopdx" src="https://img.shields.io/badge/sm64coopdx-v1.5.1-1f6febe">
<img alt="ique" src="https://img.shields.io/badge/iQue_Rom-Support-yellow">
<img alt="Desktop" src="https://img.shields.io/badge/desktop-Windows%20%7C%20macOS%20%7C%20Linux-0078d4">
<img alt="Static Badge" src="https://img.shields.io/badge/Support-Android-blue">
<img alt="GitHub Repo stars" src="https://img.shields.io/github/stars/toad114514/sm64iquedx">
<img alt="GitHub forks" src="https://img.shields.io/github/forks/toad114514/sm64iquedx">

</div>

## 简介

这是一个用于在 Super Mario 64 Co-op Deluxe 下使用《神游马力欧64》汉化资源的补丁，  
旨在将《神游马力欧64》的汉化一比一搬进 sm64coopdx。  
彻底解决妈妈再也不怕我看不懂原版的马力欧64剧情啦aaa

**注意：项目并不是将神游版的所有特性直接一比一复刻！非汉化的部分例如特性、纹理、模型和地图等都与美版 SM64 Rom 相同！**

## 使用

你必须拥有一个合法的《神游马力欧64》Z64 ROM，本仓库不包含 ROM 和任何纹理。

```
29047fba820695bd14c5bd7aa1aa4400  ./Super Mario 64 (Ch) (iQue) [!].z64
```

确认无误后，把 ROM 放到已装好本模块的 sm64coopdx 程序根目录/用户目录

如果操作无误，你可以在 设置 → 杂项 里发现「sm64iquedx 设置」，
默认是神游配置（神游字库 + 神游纹理）

## 特性

- 简易但也拥有自定义的 djui 前端开关
- 接近一比一复刻《神游马力欧64》的对话、字幕、菜单、贴图
- 内置独立字体系统，代码层面完全支持中文
- DJUI 中文字库支持，可复用汉化上游的 Unifont 图集（共 6791 字，可解决一些缺字问题）
- 支持汉化 Romhacks 模组的对话框（因上）
- 标题画面汉化支持，使用 [Vanilla SM64 Title Screen](https://mods.sm64coopdx.com/mods/vanilla-sm64-title-screen.1287/) 显示标题画面（**注意你可能会遇到纹理花屏渲染问题，详见 #1**）
- 可与 [djui\_modern](https://github.com/Shangshanruo666/djui_modern) 模块共存（**必须搭配汉化上游**，目前 djui_modern 还没有支持原版 Coopdx）
- 热切换，切换神游资源无需重启
- 桌面 / 安卓 多平台支持
- 支持生成特定系统的软件包

## 编译

编译前需要先安装 `gcc` / `git` / `patch` / 一些 OpenGL 库，根据各自发行版不同选择对应的包安装

```bash
# 桌面版（汉化上游；换成 coop-deluxe/sm64coopdx 就是原版上游）
git clone https://github.com/Shangshanruo666/sm64coopdx-Chinese --depth 1
cd sm64coopdx-Chinese
git clone https://github.com/toad114514/sm64iquedx --depth 1 src/pc/sm64iquedx

sh src/pc/sm64iquedx/install.sh --root . --no-submodule   # 打补丁
make -j"$(nproc)"                                         # 编译
```

Android 用 `--android` 走另一套补丁：

```bash
sh src/pc/sm64iquedx/install.sh --root . --no-submodule --android
```

装过 [djui\_modern](https://github.com/Shangshanruo666/djui_modern) 的树，多加一个  
`--djui_modern`，并且**必须**用汉化上游。除此之外还有 `--dry-run`（只检查不写盘）、  
`--revert`（回滚）、`--url`（换模块源），完整列表见 `sh src/pc/sm64iquedx/install.sh --help`。

想直接出安装包（`.deb` / `.rpm` / `PKGBUILD` / `.dmg` / `setup.exe` / 便携 zip），  
编译完再跑：

```bash
sh src/pc/sm64iquedx/tools/package.sh -f all    # 本机装了几种打包工具就出几种
sh src/pc/sm64iquedx/tools/package.sh -f deb    # 只要 .deb
```

成品在源码树根的 `dist/`。缺工具只会警告跳过，不会中断。

也可以 fork 后用 GitHub Actions 自己编译，或到上善若的汉化群 <https://qm.qq.com/q/twjhRVjgWs> 找我要成品  
*（为控制国内马里奥圈小鬼数量不直接发布）*。

## 提交 Issue

请使用 Github 的模板表单！否则任何 Bug Issue 一律忽略！

## 声明

本仓库使用 MIT License 协议开源  
`platform/windows/ChineseSimplified.isl` 来自 [kira-96/Inno-Setup-Chinese-Simplified-Translation](https://github.com/kira-96/Inno-Setup-Chinese-Simplified-Translation) 使用 `MIT License` 许可证开源  
所有出现《神游马力欧 64》的资源、纹理、文本，版权归任天堂、神游所有，不在本仓库许可范围内，仅作研究与个人用途。

## 仓库结构

本仓库只存「改动」不存上游全量源码：

- `src/` —— 模块自身的 C/C++ 源码，安装后落在上游的 `src/pc/sm64iquedx/src/`
- `patches/` —— 补丁与已应用标记，按平台分成桌面 / Android / djui_modern 三套
- `install.sh` —— 挂模块、打补丁（`--dry-run` 只检查，`--revert` 回滚）
- `tools/` —— 补丁生成、语言表生成、预检（`preflight.sh`）与打包入口（`package.sh`）
- `platform/` —— 各平台打包脚本
- `upstream.txt` —— 补丁基线与发布版本

只想手动叠补丁、不编译时，把模块放进 `src/pc/sm64iquedx` 后跑  
`sh install.sh --root <上游目录> --no-submodule`，重复执行安全。

细节见 [patches/README.md](patches/README.md) 与 [docs/LAYOUT.md](docs/LAYOUT.md)。  
文档均提供中英双语：本页（[English](README.en.md)）、[patches/README](patches/README.en.md)、[docs/LAYOUT](docs/LAYOUT.en.md)。两份内容必须同步改。
