Unicode True
ManifestDPIAware true
RequestExecutionLevel admin
SetCompressor /SOLID zlib
!include "MUI2.nsh"
!include "x64.nsh"
Name "Morph"
Caption "Morph Setup"
OutFile "${OUTPUT}\morph-1.0.0-windows-x64-setup.exe"
InstallDir "$COMMONFILES64\VST3\Morph.vst3"
BrandingText "QenTerra"
VIProductVersion "1.0.0.0"
VIAddVersionKey /LANG=1033 "ProductName" "Morph"
VIAddVersionKey /LANG=1033 "ProductVersion" "1.0.0"
VIAddVersionKey /LANG=1033 "FileVersion" "1.0.0"
VIAddVersionKey /LANG=1033 "FileDescription" "Morph VST3 setup for Windows x64"
VIAddVersionKey /LANG=1033 "CompanyName" "QenTerra"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Copyright © 2026 Nikita Melnychenko (QenTerra)."
!define APPKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\QenTerra.Morph.VST3.x64"
!define MUI_ICON "${OUTPUT}\installer-art\qenterra.ico"
!define MUI_UNICON "${OUTPUT}\installer-art\qenterra.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${OUTPUT}\installer-art\morph-plate.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${OUTPUT}\installer-art\morph-plate.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP_STRETCH FitControl
!define MUI_UNWELCOMEFINISHPAGE_BITMAP_STRETCH FitControl
!define MUI_BGCOLOR F2EFE8
!define MUI_TEXTCOLOR 292B27
!define MUI_WELCOMEPAGE_TITLE "Install Morph"
!define MUI_WELCOMEPAGE_TEXT "Morph is a VST3 plug-in for 64-bit Windows. Close your DAW before installing or updating it.$\r$\n$\r$\nPlug-in location:$\r$\n$COMMONFILES64\VST3\Morph.vst3$\r$\n$\r$\nOnly the plug-in, license notices and uninstaller are installed."
!define MUI_FINISHPAGE_TITLE "Morph is installed"
!define MUI_FINISHPAGE_TEXT "Open your DAW and rescan VST3 plug-ins if Morph is not listed.$\r$\n$\r$\nLoad one local audio file into A and another into B. Preview either direction, then drag or save its WAV."
!define MUI_FINISHPAGE_NOREBOOTSUPPORT
!define MUI_UNFINISHPAGE_NOREBOOTSUPPORT
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "Morph requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section
  SetShellVarContext all
  ; Paths are deliberately fixed; never accept arbitrary uninstall or plug-in roots.
  !include "${OUTPUT}\install-files.nsh"
  SetOutPath "$PROGRAMFILES64\QenTerra\Morph"
  WriteUninstaller "$PROGRAMFILES64\QenTerra\Morph\Uninstall Morph.exe"
  WriteRegStr HKLM "${APPKEY}" "DisplayName" "Morph (VST3 x64)"
  WriteRegStr HKLM "${APPKEY}" "DisplayVersion" "1.0.0"
  WriteRegStr HKLM "${APPKEY}" "Publisher" "QenTerra"
  WriteRegStr HKLM "${APPKEY}" "DisplayIcon" "$PROGRAMFILES64\QenTerra\Morph\Uninstall Morph.exe"
  WriteRegStr HKLM "${APPKEY}" "UninstallString" '"$PROGRAMFILES64\QenTerra\Morph\Uninstall Morph.exe"'
  WriteRegDWORD HKLM "${APPKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${APPKEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  !include "${OUTPUT}\uninstall-files.nsh"
  Delete "$PROGRAMFILES64\QenTerra\Morph\Uninstall Morph.exe"
  RMDir "$PROGRAMFILES64\QenTerra\Morph"
  DeleteRegKey HKLM "${APPKEY}"
SectionEnd
