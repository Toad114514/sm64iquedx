[English](LAYOUT.en.md) | **简体中文**

# 仓库布局

## 模块源码

本模块的 C/C++ 源码都在仓库的 `src/` 里（表格里的文件名相对 `src/`），
安装到目标源码树后的位置为：

```text
src/pc/sm64iquedx/src/
```

模块源码可以单独编辑和生成补丁，仓库里不保存修改后的完整上游文件。
上游 `Makefile` / `Android.mk` 的 `SRC_DIRS` 只做单层 wildcard，所以加的是
`src/pc/sm64iquedx/src` 而不是它的上一级 —— 写成上一级会一个源文件都收不到，
补丁照打、链接期模块符号全未定义。

目录职责：

| 路径 | 职责 |
| --- | --- |
| `sm64iquedx.c` | 初始化、ROM 状态、关卡载入和关闭 |
| `sm64iquedx.h` | 模块对外接口 |
| `sm64iquedx_config.c` | `sm64iquedx.cfg` 读写与启动校验 |
| `sm64iquedx_config.h` | 配置接口 |
| `sm64iquedx_font.c` | 中文和彩色 HUD 字形 |
| `sm64iquedx_unifont.c` | DJUI 中文字库，运行时读上游图集 |
| `sm64iquedx_unifont.h` | DJUI 中文字库接口 |
| `sm64iquedx_rom.c` | 神游 ROM 资源解析 |
| `sm64iquedx_rom_finder.cpp` | ROM 查找、MD5 校验和用户目录复制 |
| `sm64iquedx_unicode.c` | UTF-8 与引擎文本转换 |
| `sm64iquedx_textures.c` | 贴图与能量表几何覆盖 |
| `sm64iquedx_text.c` | 课程名装饰剥离 |
| `sm64iquedx_djui.c` | "杂项"面板里的设置入口按钮 |
| `sm64iquedx_settings.c` | 双栏设置界面（左列开关、右侧说明） |
| `sm64iquedx_lang.c` | 模块语言表查询 |
| `sm64iquedx_lang_data.h` | 语言表，由 `tools/make_lang_c.py` 从 `lang/*.ini` 生成 |
| `sm64iquedx_intro_data.c` | 标题画面显示列表 |
| `data/` | 编码映射、字库约束、固定标签与对话索引（编译期头文件，随源码一起） |
| `lang/` | 界面文本，每个语言一个 ini |
| `patches/` | 上游 hook 补丁与 `markers.txt`，详见 `patches/README.md` |
| `install.sh` | 一键安装器：问需求、补构建依赖、克隆上游、放模块，再按需调 `tools/patch.sh` 与 `tools/package.sh` |
| `tools/` | `patch.sh`（补丁分级应用、幂等判定、回滚）、`make_patches.py`（补丁生成，含真 `git apply` 自检）、`preflight.sh`（按 `upstream.txt` 的 pin 预检补丁）、`make_lang_c.py`（语言表）、`check_patch_integrity.py`（补丁静态检查）、`package.sh`（打包入口） |
| `platform/` | 各平台打包脚本，由 `tools/package.sh` 调用 |

## 字体与 ROM 的边界

两套字库解决的是"用哪张图集画字"，不是"字从哪来"。这个区分决定了没有神游
ROM 时会发生什么，改代码前必须先拎清：

| 开关 | 字形来源 | 需要 ROM |
| --- | --- | --- |
| 中文字库（神游） | ROM 里的字模 | 是 |
| 中文字库（DJUI） | 上游打包的 Unifont 图集（汉化版才有） | 否 |
| 中文文本（神游） | —— | **是** |
| 中文纹理（神游） | ROM 里的贴图 | 是 |
| 彩色中文标题（神游） | ROM 里的资源 | 是 |

三处实现事实：

1. `sm64iquedx_feature_available()` 里 `FEATURE_TEXT` 的条件是
   `sm64iquedx_load_rom() && sm64iquedx_font_wanted()` —— 文本内容本身来自 ROM
   的对话表，「文本」这个开关绕不开 ROM；没有 ROM 时设置面板把它显示为不可用，
   启动校验也会清掉它。`sm64iquedx_apply_features()` 里 `TextActive` 还要求
   当前有一套字库在生效。所以"开 DJUI 字库就能看中文剧情"是错的：那只是有了
   一套能画汉字的字体。
2. Unifont 图集只有汉化版上游带。`sm64iquedx_unifont.h` 用 `__has_include`
   探测 `pc/djui/cn_glyphs.h`，原版上游判为不可用，设置面板里该开关置灰，
   `sm64iquedx_config.c` 的启动校验也会把它关掉。
3. 两套字库的码段不同（Unifont 从 `SM64IQUEDX_UNIFONT_CODE_BASE` 起），
   `sm64iquedx_unicode_to_code()` 里**一处** `gSm64IqueDxDjuiFontActive` 分支
   决定全部字形来源，`sm64iquedx_features_commit()` 里两个字库开关互斥 ——
   因此不会出现"一句话里混两种字体"，代价是**整句互斥、不按字回退**。

## 上游补丁

补丁使用与 `djui_modern` 相同的命名：

```text
patches/01-Makefile.patch
patches/02-pc_main.c.patch
patches/25-Android.mk.android.patch
patches/markers.txt
```

文件名中的数字是应用顺序。`markers.txt` 第 4 个字段是平台，取 `any`、
`desktop` 或 `android`：两个分支的原版文件内容一致时只出一份通用补丁并标
`any`；不一致时通用版标 `desktop`，另出 `.android.patch` 标 `android`。

第 5 个字段是模式。`djui_modern` 与本模块都要改 `Makefile` / `Android.mk` 的
`SRC_DIRS` 那一行，两个模块的普通补丁都基于改动前的原文，djui_modern 先装之后
上下文就变了。因此被 djui_modern 改过的目标另出一份 `.djui_modern.patch` 变体，
基线是"上游 + djui_modern 的改动"，内容是"基线再装上本模块"。安装器带
`--djui_modern` 时用它们替代同名普通补丁。

补丁只包含构建接线、生命周期调用、文本渲染入口和 DJUI 入口，不包含模块实现
文件；配置项由模块自己的 `sm64iquedx.cfg` 管理，不写进上游的 `sm64config.txt`。

### 生成补丁

补丁由干净的上游基线与打完补丁的结果树对比生成：

```sh
python3 tools/make_patches.py \
  --upstream /path/to/sm64coopdx-Chinese-Unmodified \
  --upstream-android /path/to/sm64coopdx-Chinese-Android-Unmodified \
  --current /path/to/installed-tree \
  --djui-modern /path/to/djui_modern \
  --out patches
```

桌面补丁来自桌面基线；Android 变体不是重新 diff，而是把桌面补丁**移植**到
Android 基线上再 diff，因此两个平台的改动内容必然一致，只有上下文不同。

每个补丁生成后都自检两遍，任何一遍不过就中止：

1. **自家移植器复算**：把补丁重新落到原版上，结果必须逐字节等于结果树。
   它失败时能报出"第几个 hunk 丢了"，用于快速定位。
2. **真 `git apply` 落地**：在临时目录铺一份原版文件，跑
   `git apply -p1`，再逐字节比对。这一道不能省 —— 移植器为了跨分支移植允许
   锚点定位、允许丢弃尾部上下文，宽容度高于安装；补丁的 hunk 上下文与真实
   上游不符时（`Android.mk` 就出过：上游把那几行 `LOCAL_CFLAGS` 改成了单行，
   而该补丁只在 Android 目标应用，桌面目标无感），移植器照样成功，装机才炸。

`markers.txt` 里的已应用标记由生成器从补丁新增行里自动挑选，取一条原版中
不存在的行。

### 预检补丁

生成期的自检只能证明"补丁对不对得起生成它的那份基线"。补丁真正要装的是
`upstream.txt` 钉住的那个 commit，所以发布前还要再验一次：

```sh
sh tools/preflight.sh
```

它按 `upstream.txt` 浅取四个目标（原版 / 汉化版 / Android 原版 / Android
汉化版），把本模块拷进 `src/pc/sm64iquedx`，跑 `tools/patch.sh --dry-run --strict`，
再断言实际检查的补丁数等于 `markers.txt` 里该平台的条数（桌面 24、Android
25）。四条断言缺一不可：只看退出码的话，路径写错导致一个补丁都没跑也会绿；
不带 `--strict` 的话，`patch --fuzz=2` 会把 1~2 行的上下文漂移糊过去 —— 实测
把某条补丁的上下文行改成原文不存在的内容，宽松模式照样 25/25 全绿。

GitHub 默认不允许按 sha 浅取，脚本会退化为浅取默认分支再 `--deepen` 加深，
直到 pin 的 commit 落进历史；取不到就明确报错，不会"验默认分支最新"糊过去。

### 生成语言表

改完 `lang/*.ini` 后重新生成表头，结果会提交进仓库：

```sh
python3 tools/make_lang_c.py lang src/sm64iquedx_lang_data.h
```

段名固定为 `[SM64IQUEDX]`，没有该段的 ini 会被跳过；`English.ini` 必须存在，
它是运行期的回退语言。`lang/` 覆盖与 `djui_modern` 相同的 12 种语言：Chinese、
Czech、Dutch、English、French、German、Italian、Japanese、Polish、Portuguese、
Russian、Spanish。新增语言时补一份 ini 再重跑生成器即可。

带上 `--djui-modern` 时，生成器会额外为 djui_modern 改过的目标产出
`.djui_modern.patch` 变体。

## 安装

两件事分给两个脚本，边界很硬：

| 脚本 | 只负责 |
| --- | --- |
| `install.sh` | 问需求 → 检测/（确认后）代装构建依赖 → 克隆上游（默认 `./upstream`）→ 把模块放进 `src/pc/sm64iquedx` → 按需编译、出包 |
| `tools/patch.sh` | 把 `patches/` 打到已有源码树上：分级应用、幂等判定、事后校验回滚 |

分开的理由是预检：`tools/preflight.sh` 要在四个目标上只验补丁，若补丁逻辑长在
安装器里，它就不得不"为了验补丁先整套装一遍"。现在预检直接调 `patch.sh
--dry-run --strict`。

`tools/patch.sh` 的参数：

```text
--root DIR        源码树（默认从脚本位置向上探测）
--module DIR      模块目录（默认 <树>/src/pc/sm64iquedx，可指到本仓库）
--android         用 Android 平台补丁
--djui_modern     目标树已装 djui_modern，改用它的专用补丁
--dry-run         只检查，不写盘
--strict          关掉 patch 的 fuzz 兜底，只认 git apply 精确匹配
--revert          反向应用
```

`--djui_modern` 表示目标源码树里已经装了 djui_modern，这时改用它的专用
补丁（`Makefile` / `Android.mk` 的 `SRC_DIRS` 行两边都要改）。

`--strict` 关掉第二级 `patch` 兜底，只有 `git apply` 的精确匹配才算过。装机时
宽松是对的（能装上比装不上强），但预检和生成期校验必须严格：靠 fuzz 装上的
补丁，实质是上下文已经对不上原文、按邻近行猜着插进去的。`tools/preflight.sh`
固定用 `--strict`。

`install.sh` 的等价用法：

```sh
sh install.sh                                # 交互：问平台/上游/djui_modern/编译/打包
sh install.sh -y                             # 全默认（桌面 + 汉化上游 + 编译）
sh install.sh -a -d -y -p auto               # Android + djui_modern + 自动出包
sh install.sh --dir ~/sm64coopdx --no-build  # 只用已有源码树，不编译
sh install.sh --dry-run                      # 只打印计划；树已存在时顺带验补丁
```

`-y` 同 `--yes`：不询问，依赖也直接装。依赖装不上的关键项（`git` / `make` /
编译器）会直接终止 —— 补丁能打、编译必炸，拖到编译期才报错更难读。

模块随整个仓库放置到目标源码树（安装器复制，CI 里是 `cp -r`），补丁由
`tools/patch.sh` 从模块目录读取并应用。界面文本不需要安装步骤：`lang/*.ini` 由
`tools/make_lang_c.py` 编译成 `sm64iquedx_lang_data.h`，随模块一起构建；缺键的
语言在运行期回退到 English。

## 上游版本

安装器和 `tools/patch.sh` 都不检查上游版本，只确认目标目录是 sm64coopdx
源码树（`Makefile`、`src/pc/djui/`、`src/pc/pc_main.c`、`src/pc/djui/djui.c`）。
版本漂移由补丁
应用分级（`git apply` → `patch --fuzz=0` → `patch --fuzz=2`）、`markers.txt`
幂等判定和失败后的人工合并指引兜住。

`upstream.txt` 记录生成当前补丁时所用的基线 commit，供对照参考，不作为安装
时的版本约束。

## 打包

唯一出包入口是 `tools/package.sh`；`install.sh -p <格式>` 只是替你调它（并且
只在你要求编译时才先 `make`）。

1. 按上游发布包的文件清单把 `build/us_pc/` 收进 `<源码树>/dist/`：`dynos`
   `lang` `mods` `palettes`、主程序、`coopdx_updater`、`coop.map`，以及
   `*.so` / `*.dll` / `*.dylib`。不能整目录打包——`build/us_pc` 里还有大量
   `.o` 与资源中间产物。macOS 的 `.app` 会把 `Contents/MacOS` 与
   `Contents/Resources` 摊平合并；aarch64 上游的 `sm64coopdx.arm` 改名为
   `sm64coopdx`（启动器和打包脚本都按这个名字找）。
2. 按 `-f` 调 `platform/<平台>/mk*.sh`：`deb` / `rpm` / `arch` / `mac` /
   `setup`（仅 Windows，需要 `ISCC.exe`）/ `zip`。`all` 是「本机能打几种打
   几种」，缺工具只警告；`auto` 按发行版挑一种。`zip` 在 macOS 上不是摊平目录，
   而是「把 `.app` 打成 zip」（`mkmac.sh --zip`，用 `ditto --keepParent`，解压
   出来就是 `SM64CoopDeluxe.app` 这一层）；mac 上双击即开的单位是 bundle，摊平
   目录会丢掉 `Info.plist`、图标和签名，Gatekeeper 也不认。其它平台仍照旧是
   解压即玩的摊平 zip。

macOS 还多一道：`collect_dist` 收成品时补一次（`mkmac.sh` 会把摊平目录原样拷
进 `Contents/MacOS`，先补好，拷进 bundle 的就是干净的），`mkmac.sh` 建好 `.app`
之后再补一次（幂等，第二次报「新收进 0 个」）。两次都调
`platform/darwin/fix_dylibs.sh`，把主程序和随包 dylib 里仍指向 Homebrew
绝对路径的依赖（`/opt/homebrew/opt/<formula>/lib/...`）拷进同一目录并改写成
`@executable_path/...`，再统一重签。随包 dylib 自己的 install name（`LC_ID_DYLIB`）
也一并改成 `@executable_path/<它自己的文件名>`：`otool -L` 会把 ID 当成第一条
「依赖」印出来，但 `install_name_tool -change` 只动 `LC_LOAD_DYLIB`、碰不到 ID
（还照样退 0），漏了这一步就会一路报「改写后旧路径还在」。

理由：上游 `Makefile` 里那几条 `install_name_tool` 是按 **死版本号** 改写的
（`libGLEW.2.2.0`、`opt/sdl2`），而 brew 装出来的 dylib 记的是它自己的 opt
路径 —— glew 一升到 2.3、sdl2 换成 `sdl2-compat`，两条 `-change` 全落空，
产物就带着绝对路径出包，换台机器 dyld 直接找不到库。`fix_dylibs.sh` 不信任何
硬编码名字，按 `otool -L` 的实际结果逐个补（并递归处理随包 dylib 自己的依赖，
`sdl2-compat` 就依赖 `libSDL3.0.dylib`），补不齐就退出非 0，不把废包打出去。

签名那一步的判据是「最后能不能验签通过」，不是「每次 `codesign` 的返回码」：
先整包 `--deep` 签一次，再对 `codesign --verify` 不过的逐个补签（失败还会依次
清扩展属性、摘掉旧签名块再试）。全签不上时：`arm64` 上直接算失败（内核拒绝加载
无签名二进制），`x86_64` 上摘掉失效签名并打警告（dyld 不强制校验）—— 留着失效
的旧签名比没有更糟，Gatekeeper 会判成品已损坏。

```sh
sh tools/package.sh -f all
sh tools/package.sh -f deb                      # 只出 .deb
sh tools/package.sh -f no --apk                 # Android：收 Gradle 产物
sh tools/package.sh --root ~/sm64coopdx --build build-debug/us_pc
```

模块化之后 `platform/` 住在 `<源码树>/src/pc/sm64iquedx/platform/`，脚本自己
算出来的「仓库根」是模块目录，不是源码树。所以 `package.sh` 用环境变量
`IQDX_OUT_ROOT` 把输出根指到源码树；各 `mk*.sh` 的 `out_root=${IQDX_OUT_ROOT:-$repo}`
就是为此。单独跑脚本（脚本还在 `<树>/platform/` 那种布局）时不设，行为不变。

## 工作流

`.github/workflows/build-total.yml` 五个 job（linux x86_64 / linux aarch64 /
windows / macOS arm64+intel / android），每个都是同一个形状：

1. 检出上游（汉化版或原版，由 `upstream` 输入决定）。
2. `解析编译选项`：从 `upstream.txt` 读 `djmd_commit` 钉住 djui_modern 版本；
   选「原版」时把前端入口自动关掉（补丁以汉化版为基线，装不上）并打 `::warning::`。
3. 装 `djui_modern`：按 commit 克隆再拷进 `src/pc/djui_modern/`，然后跑它的
   `install.sh --no-submodule`。不走 `curl | bash`——那条路径靠
   `git submodule add -b <ref>`，而 `-b` 只认分支名，钉 commit 会失败。
4. 装本模块：`cp -r` 进 `src/pc/sm64iquedx`，再跑 `tools/patch.sh`（装了
   djui_modern 时加 `--djui_modern`）。不走 `install.sh`——CI 里上游和模块都是
   现成检出，安装器那套克隆/依赖逻辑用不上，只有补丁是需要的。
5. 编译。
6. 打包：要不要打由 `workflow_dispatch` 的 `package_linux` / `package_windows` /
   `package_macos` 三个开关决定（push / PR 时输入不存在，默认全开）。Linux 的
   Arch 包在 Arch 容器里跑，因为 `makepkg` 拒绝 root：x86_64 用官方的
   `archlinux:latest`，aarch64 用 `menci/archlinuxarm:base-devel` —— 官方镜像
   只有 amd64 manifest，arm runner 上 `docker run` 会直接报
   `no matching manifest for linux/arm64/v8`。
7. 上传 artifact：**一个包一件**，不是全部塞进一件。

打包是**按格式逐个跑**的：哪一种是缺工具或脚本报错，就发一条 `::warning::`
跳过它，其余格式照常出，job 不会因此变红（编译产物本身是好的，缺的只是安装包）。
上传那一步只看真实产出的文件，一个都没出来就整步跳过，同样留一条 warning。

artifact 名不带 `-cn-fe…-djui…` 后缀 —— 该信息在 job 名与矩阵里已经够用 ——
但**按格式分开**：`sm64iquedx-linux-x86_64-deb` / `-rpm` / `-arch` / `-portable`，
`-linux-aarch64-deb` / `-arch` / `-portable`，`-windows-x86_64-setup` /
`-portable`，`-macos-<arch>-dmg` / `-app`，`-android-apk`。GitHub 的 artifact
自己就是一个 zip，全部塞在一起会变成几百 MB 的大包，想只下 `.deb` 也得整包拖。

流水线里不放任何离线自测：那些脚本测的是仓库本身而不是产物，要跑就在本机跑。
保留在流水线里的断言只有产物级的几条：aarch64 的 `.deb` 架构必须是 `arm64`、
macOS 的 `.app` 不能链回 brew 的库（按包里**每个** Mach-O 文件扫，并且每条
`@executable_path` 引用都必须真的指向包内已有的文件）。

另有一条独立的 `.github/workflows/preflight.yml`：每周一（以及改了 `patches/`、
`install.sh`、`tools/patch.sh`、`upstream.txt`、`tools/preflight.sh` 时）跑
`tools/preflight.sh`，外加 `check_patch_integrity.py` 的静态检查。它不编译、
几十秒到几分钟结束，作用是上游漂移的哨兵 —— 五个平台的编译要跑很久，而上游
一改就红能省掉那段时间。

## 改动上游 hook

上游 hook 直接在**装好模块的源码树**里改，那棵树就是生成器的 `--current`
输入，不需要额外的目录：

```sh
git clone <上游> work && cd work
mkdir -p src/pc/sm64iquedx
cp -r <本仓库>/. src/pc/sm64iquedx/
sh src/pc/sm64iquedx/tools/patch.sh

# 在这里改 src/... 与 text/... 的 hook

python <本仓库>/tools/make_patches.py   --upstream <干净的上游基线>   --upstream-android <干净的 Android 上游基线>   --current .   --out <本仓库>/patches
```

`Android.mk` 只存在于 Android 分支，而补丁要同时覆盖两个平台，所以工作区里
要放一份改好的 `Android.mk`（Android 基线 + 模块源目录），生成器才能据此
产出 `25-Android.mk.android.patch`。

工作区不需要纳入版本控制，放哪都行；补丁发布后删掉即可，上游 hook 的最终
形态以 `patches/` 为准。
