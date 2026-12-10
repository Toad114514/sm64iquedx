[English](README.en.md) | **简体中文**

<div align="center">

# sm64-iQueDeluxe

**适用于 Super Mario 64 Co-op Deluxe 的《神游马力欧64》ROM 汉化资源兼容补丁**

<img src="./screenshot/title.png" width="800"/>   

<br>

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

**注意：项目并不是将神游版的所有特性直接一比一复刻！非汉化的部分例如特性、纹理、模型和地图等都需要美版 SM64 Rom！**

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
- 标题画面汉化支持，使用 [Vanilla SM64 Title Screen](https://mods.sm64coopdx.com/mods/vanilla-sm64-title-screen.1287/) 显示标题画面（**注意你可能会遇到纹理花屏渲染问题，详见 [#1](https://github.com/toad114514/sm64iquedx/issues/1)**）
- 可与 [djui\_modern](https://github.com/Shangshanruo666/djui_modern) 模块共存（**必须搭配汉化上游**，目前 djui_modern 还没有支持原版 Coopdx）
- 热切换，切换神游资源无需重启
- 桌面 / 安卓 多平台支持
- 支持生成特定系统的软件包

## 编译

细节一键全自动

```bash
git clone https://github.com/toad114514/sm64iquedx && cd sm64iquedx
sh install.sh
# 根据你的需要脚本会补全依赖，克隆上游，然后打补丁编译，最后出包
```

默认会先询问一下你的需求，也可加入参数来快速编译

```bash
sh install.sh -y                             # 桌面 + 汉化上游 + 编译，不出包
sh install.sh -a -y                          # Android（额外要求 SDK + NDK）
sh install.sh -d -y -p auto                  # 再加 djui_modern，并按本机自动出包
sh install.sh --dir ~/sm64coopdx --no-build  # 只往已有源码树里装模块和补丁
sh install.sh --dry-run                      # 只打印计划 + 验补丁，不写盘

sh install.sh --help                         # 更多参数欢迎 help 查询 eee
```

## 从 Arch User Repo 构建（目前不可用）

**（对不起最近AUR还是不给开放注册加上作者没账户所以不可用，我目前也没打算向 aur-general 提交发布请求）**

```bash
yay -S sm64iquedx-git
```

仅适用于 Arch 系 Linux（Arch/Manjaro/CachyOS），默认构建 **汉化上游+djui_modern+UI Patch** 的变体  

## 从已有源码树编译

也可以自己准备源码树，只叠补丁（重复执行安全）：

```bash
git clone https://github.com/Shangshanruo666/sm64coopdx-Chinese --depth 1
cd sm64coopdx-Chinese
git clone https://github.com/toad114514/sm64iquedx --depth 1 src/pc/sm64iquedx

sh src/pc/sm64iquedx/tools/patch.sh --root .   # 打补丁
make -j"$(nproc)"                              # 编译
```

给 Android 树打补丁用 `--android`  
装过 [djui\_modern](https://github.com/Shangshanruo666/djui_modern) 的树加 `--djui_modern`，（**必须**用汉化上游）  
补丁脚本还有 `--dry-run`（只检查不写盘）、`--revert`（回滚），完整列表见 `sh src/pc/sm64iquedx/tools/patch.sh --help`

最后可以选择是否打包（或者 `install.sh -p`）：

```bash
sh src/pc/sm64iquedx/tools/package.sh -f all    # 本机装了几种打包工具就出几种
sh src/pc/sm64iquedx/tools/package.sh -f deb    # 只要 .deb
```

成品在源码树根的 `dist/`。缺工具只会警告跳过，不会中断。

## 其他途径

可 fork 后使用用 GitHub Actions 自己编译，已添加几个有意思的开关可构建不同变体

或到上善若的汉化群 <https://qm.qq.com/q/twjhRVjgWs> 获取成品，同时那里也有热心的管理员和一群沙雕的sm64网友会帮助你解决问题  
*（为控制国内马里奥圈小鬼数量不会在本仓库发布 Releases）*。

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
- `install.sh` —— 一键安装器：问需求、补依赖、克隆上游、放模块，再按需调 `patch.sh` 与 `package.sh`
- `tools/` —— 补丁生成、语言表生成、预检（`preflight.sh`）、补丁应用（`patch.sh`）与打包入口（`package.sh`）
- `platform/` —— 各平台打包脚本
- `upstream.txt` —— 补丁基线与发布版本

只想手动叠补丁、不编译时，把模块放进 `src/pc/sm64iquedx` 后跑  
`sh tools/patch.sh --root <上游目录>`，重复执行安全。

细节见 [patches/README.md](patches/README.md) 与 [docs/LAYOUT.md](docs/LAYOUT.md)。  
文档均提供中英双语：本页（[English](README.en.md)）、[patches/README](patches/README.en.md)、[docs/LAYOUT](docs/LAYOUT.en.md)。两份内容必须同步改。
