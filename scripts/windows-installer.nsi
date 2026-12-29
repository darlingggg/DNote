Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 64
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"

!define ARP "Software\Microsoft\Windows\CurrentVersion\Uninstall\DNotePure"
Name "DNote"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\DNotePure"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "DNote"
VIAddVersionKey "FileDescription" "DNote Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "DNote"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

Section "DNote"
  ${IfNot} ${RunningX64}
    Abort "DNote requires Windows x64."
  ${EndIf}
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File /r "${PACKAGE}\*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  ; Test installs use an isolated directory without touching desktop integration.
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NoIntegration" $1
  ${If} ${Errors}
    ClearErrors
    CreateShortcut "$SMPROGRAMS\DNote (note-pure).lnk" "$INSTDIR\DNote.exe"
    WriteRegStr HKCU "${ARP}" "DisplayName" "DNote (note-pure)"
    WriteRegStr HKCU "${ARP}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${ARP}" "DisplayIcon" "$INSTDIR\DNote.exe"
    WriteRegStr HKCU "${ARP}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${ARP}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "${ARP}" "EstimatedSize" ${SIZE_KB}
    WriteRegDWORD HKCU "${ARP}" "NoModify" 1
    WriteRegDWORD HKCU "${ARP}" "NoRepair" 1
  ${EndIf}
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  ReadRegStr $0 HKCU "${ARP}" "InstallLocation"
  ${If} $0 == "$INSTDIR"
    Delete "$SMPROGRAMS\DNote (note-pure).lnk"
    DeleteRegKey HKCU "${ARP}"
  ${EndIf}
  ; Only remove files listed by the packager. Never recurse into user files.
  !include "${CLEANUP}"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
