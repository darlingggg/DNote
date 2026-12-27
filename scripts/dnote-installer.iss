#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\DNote-windows-x64"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif
#ifndef OutputBaseFilename
  #define OutputBaseFilename "DNote-windows-x64-setup"
#endif

[Setup]
AppId={{B4F3F6D7-2E61-4A8B-9C0D-7E5B1A2F3C4D}
AppName=DNote
AppVersion={#AppVersion}
AppVerName=DNote {#AppVersion}
AppPublisher=DNote
AppPublisherURL=https://github.com/xyhez/DNote
DefaultDirName={localappdata}\Programs\DNote
DefaultGroupName=DNote
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseFilename}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
SetupLogging=yes
UninstallDisplayName=DNote
UninstallDisplayIcon={app}\DNote.exe
SetupIconFile={#SourcePath}..\resources\icons\app\dnote.ico

[Languages]
Name: "chinesesimplified"; MessagesFile: "{#SourcePath}ChineseSimplified.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加任务："; Flags: checkedonce

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\DNote"; Filename: "{app}\DNote.exe"
Name: "{autodesktop}\DNote"; Filename: "{app}\DNote.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\DNote.exe"; Description: "启动 DNote"; Flags: nowait postinstall skipifsilent

[Code]
procedure CurStepChanged(CurStep: TSetupStep);
var
  AppDir: String;
  UninstallKey: String;
begin
  if CurStep = ssPostInstall then
  begin
    AppDir := ExpandConstant('{app}');
    if FileExists(AppDir + '\uninstall.exe') then
      DeleteFile(AppDir + '\uninstall.exe');
    if FileExists(AppDir + '\uninstall.dat') then
      DeleteFile(AppDir + '\uninstall.dat');
    if FileExists(AppDir + '\unins000.exe') then
      RenameFile(AppDir + '\unins000.exe', AppDir + '\uninstall.exe');
    if FileExists(AppDir + '\unins000.dat') then
      RenameFile(AppDir + '\unins000.dat', AppDir + '\uninstall.dat');
    UninstallKey := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{B4F3F6D7-2E61-4A8B-9C0D-7E5B1A2F3C4D}_is1';
    RegWriteStringValue(HKCU, UninstallKey, 'UninstallString', '"' + AppDir + '\uninstall.exe"');
    RegWriteStringValue(HKCU, UninstallKey, 'QuietUninstallString', '"' + AppDir + '\uninstall.exe" /SILENT');
  end;
end;
