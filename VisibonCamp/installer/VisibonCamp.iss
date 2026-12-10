; Visibon Camp 설치 파일 (Inno Setup 6)
; 직접 컴파일하지 말고 installer\make_dist.ps1 을 실행하세요: Release 빌드 → Dist 폴더 → ZIP → 이 스크립트 순서로 만든다.
; 설치 내용 = x64\Dist\VisibonCamp 폴더 그대로 (exe · DLL · assets · 조작법). 기획서 같은 .md 는 넣지 않는다.

#define AppName "Visibon Camp"
#define AppExe "VisibonCamp.exe"
#ifndef AppVersion
  #define AppVersion "0.1"
#endif
#define DistDir "..\x64\Dist\VisibonCamp"

[Setup]
; AppId는 바꾸지 말 것: 같은 값이어야 다음 버전이 덮어쓰기 설치(업데이트)가 된다
AppId={{48EAE950-419E-4123-B390-A26FE6D130A0}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} v{#AppVersion}
AppPublisher=Visibon
VersionInfoVersion={#AppVersion}
; 관리자 권한 없이 내 사용자 폴더에 설치 (%LOCALAPPDATA%\Programs\Visibon Camp)
PrivilegesRequired=lowest
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; 게임이 켜져 있으면 설치 · 삭제 전에 끄라고 알린다 (src/Platform/SingleInstance.cpp 와 같은 이름)
AppMutex=Local\Visibon.VisibonCamp.SingleInstance
SetupIconFile=..\assets\logo\visibon.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
OutputDir=..\x64\Dist
OutputBaseFilename=VisibonCamp_Setup_v{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "korean"; MessagesFile: "compiler:Languages\Korean.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "Windows를 시작할 때 Visibon Camp 자동 실행"; GroupDescription: "시작:"; Flags: unchecked

[InstallDelete]
; 업데이트할 때 옛 버전의 에셋이 남지 않게 assets 는 비우고 새로 넣는다 (세이브는 %APPDATA% 라서 상관없음)
Type: filesandordirs; Name: "{app}\assets"

[Files]
Source: "{#DistDir}\*"; DestDir: "{app}"; Excludes: "*.md,*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{group}\Visibon Camp 조작법"; Filename: "{app}\VisibonCamp 조작법.txt"
Name: "{group}\{cm:UninstallProgram,{#AppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
; 자동 실행: 고르면 등록, 안 고르고 다시 설치하면 지운다. 삭제할 때도 지운다
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "VisibonCamp"; ValueData: """{app}\{#AppExe}"""; Flags: uninsdeletevalue; Tasks: autostart
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "VisibonCamp"; Flags: deletevalue; Tasks: not autostart

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\VisibonCamp 조작법.txt"; Description: "조작법 보기"; Flags: shellexec nowait postinstall skipifsilent unchecked

[Code]
// 세이브(%APPDATA%\Visibon\VisibonCamp)는 기본으로 남긴다 (다시 설치하면 이어서 하게).
// 화면이 있는 제거일 때만 마지막에 물어보고, [예]를 고르면 지운다. 기본 버튼은 [아니요] (실수로 지우지 않게)
// 화면 없는 자동 제거(/SILENT, /VERYSILENT)는 묻지 않고 남긴다.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  SaveDir, CompanyDir: String;
begin
  if (CurUninstallStep <> usPostUninstall) or UninstallSilent() then Exit;

  SaveDir := ExpandConstant('{userappdata}\Visibon\VisibonCamp');
  if not DirExists(SaveDir) then Exit;

  if MsgBox('게임 진행(세이브)과 설정도 지울까요?' + #13#10#13#10 +
            '[예]   모두 지워요. 되돌릴 수 없어요.' + #13#10 +
            '[아니요]   남겨 둬요. 다시 설치하면 이어서 할 수 있어요.' + #13#10#13#10 +
            SaveDir,
            mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
  begin
    DelTree(SaveDir, True, True, True);
    CompanyDir := ExpandConstant('{userappdata}\Visibon');
    RemoveDir(CompanyDir);   // 비어 있을 때만 지워진다 (다른 Visibon 게임 폴더가 있으면 그대로)
  end;
end;
