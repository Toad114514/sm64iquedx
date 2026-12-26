; Windows 安装向导（Inno Setup 6）。
;
; 由 platform/windows/mkexe.sh 调用 ISCC 编译：
;   ISCC.exe /Qp /DMyAppVersion=1.5.1 /DMySourceDir=C:\...\dist
;                /DMyOutputDir=C:\...\sm64iquedx /DMyCnLang=C:\...\ChineseSimplified.isl
;                platform/windows/sm64coopdx-iquedx.iss
; （/DMyCnLang 只在找到简体中文语言文件时才传。）
;
; ⚠️ 本文件是 UTF-8 **带 BOM**，别去掉：Inno Setup 6 只在看到 BOM 时才把 .iss
;    当 UTF-8 解析，否则按系统 ANSI 代码页解释，下面所有中文会变成乱码。
;    改完可以用 `head -c 3 file | od -An -tx1` 确认是 ef bb bf（mkexe.sh 会查）。

#ifndef MyAppVersion
  #define MyAppVersion "1.5.1"
#endif

#ifndef MySourceDir
  #error 必须用 /DMySourceDir=<成品目录> 指定要打包的 dist
#endif

#ifndef MyOutputDir
  #define MyOutputDir "."
#endif

#define MyAppName "超级马力欧64CoopDX"
#define MyAppShortName "SM64 Coop Deluxe"
#define MyAppPublisher "sm64iquedx"
#define MyAppExeName "sm64coopdx.exe"

[Setup]
; AppId 决定「这是同一个程序」：升级时据此覆盖旧版而不是并存。生成一次就永远别改。
AppId={{6F1D2A9C-8B7E-4C31-9A5D-2E4F7B8C1D03}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppShortName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\sm64coopdx-iquedx
DefaultGroupName={#MyAppShortName}
DisableProgramGroupPage=yes
; 允许不提权装到当前用户目录（不写注册表全局项、不碰 Program Files 就不需要 UAC）
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
; 游戏只有 64 位构建
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputDir={#MyOutputDir}
OutputBaseFilename=sm64iquedx-{#MyAppVersion}-windows-x86_64-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppShortName}
SetupLogging=yes
; 装完不需要立刻重启
RestartIfNeededByRun=no

; 简体中文界面：**官方 Inno Setup 不带简体中文**（Languages\ 里只有 26 种官方
; 语言），所以仓库在 platform/windows/ChineseSimplified.isl 自带一份（取自
; jrsoftware/issrc 的 Files/Languages/）。由 mkexe.sh 找到后传
; /DMyCnLang=<绝对路径>；找不到就退回英文界面，而不是整个编译失败。
#ifdef MyCnLang
[Languages]
Name: "cn"; MessagesFile: "{#MyCnLang}"
Name: "en"; MessagesFile: "compiler:Default.isl"
#else
[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
#endif

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加任务："; Flags: unchecked

[Files]
; 成品目录是平铺的（主程序 + dynos/ lang/ mods/ palettes/ 各 dll），整目录递归装进去
Source: "{#MySourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; WorkingDir 必须写：从开始菜单/桌面启动时进程的工作目录不是游戏目录，
; 而 Windows 版部分资源是按相对路径找的。
Name: "{group}\{#MyAppShortName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"
Name: "{group}\卸载 {#MyAppShortName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppShortName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; Description: "启动游戏"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; 这两个目录里除了安装时放进去的内容，还会混进用户自己装的 mod 与运行时生成的
; 缓存；Inno 只清理自己登记过的文件，不删目录里后来多出来的东西，所以显式整目录删。
Type: filesandordirs; Name: "{app}\dynos"
Type: filesandordirs; Name: "{app}\mods"

[Code]
var
  RemoveModuleConfigs: Boolean;
  RemoveUserData: Boolean;

function InitializeUninstall(): Boolean;
begin
  Result := True;
  RemoveModuleConfigs := False;
  RemoveUserData := False;

  // 静默卸载不弹窗（/SILENT、/VERYSILENT），两项清理均不执行
  if UninstallSilent then
    Exit;

  if MsgBox(
    '是否同时删除模块配置文件？' + #13#10 + #13#10 +
    '将在游戏安装目录中删除以下运行时生成的文件：' + #13#10 +
    '  · djui_modern.cfg：djui_modern 界面模块的显示、字体与布局选项。' + #13#10 +
    '  · sm64iquedx.cfg：sm64iquedx 中文文本与文本索引模块的选项。' + #13#10 + #13#10 +
    '选「是」：卸载时一并删除，之后重装或重新运行模块会恢复默认设置。' + #13#10 +
    '选「否」：保留这两个配置文件（只影响当前安装目录，卸载后目录中可能残留）。' + #13#10 + #13#10 +
    '是否删除这两个配置文件？',
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
    RemoveModuleConfigs := True;

  if MsgBox(
    '是否删除游戏数据文件夹？' + #13#10 + #13#10 +
    '将删除当前 Windows 用户的 %APPDATA%\sm64coopdx 整个文件夹。' + #13#10 +
    '该文件夹由游戏运行时生成，通常包含：' + #13#10 +
    '  · 游戏配置文件与全局选项（如 sm64coopdx.cfg 等）；' + #13#10 +
    '  · 数据与资源文件、模组/缓存相关数据；' + #13#10 +
    '  · 所有存档槽的存档数据；' + #13#10 +
    '  · 导入的 ROM 及相关数据。' + #13#10 + #13#10 +
    '注意：它是当前用户在本机的公共数据目录，电脑上所有 sm64coopdx 实例都会共用。' + #13#10 +
    '选「是」：上述配置、存档、ROM 与数据会被永久删除，且所有实例都受影响。' + #13#10 +
    '选「否」：保留该文件夹及其中的全部内容。' + #13#10 + #13#10 +
    '是否删除 %APPDATA%\sm64coopdx？',
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
    RemoveUserData := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    if RemoveModuleConfigs then
    begin
      DeleteFile(ExpandConstant('{app}\djui_modern.cfg'));
      DeleteFile(ExpandConstant('{app}\sm64iquedx.cfg'));
    end;
  end;

  if CurUninstallStep = usPostUninstall then
  begin
    if RemoveUserData then
      DelTree(ExpandConstant('{userappdata}\sm64coopdx'), True, True, True);
  end;
end;
