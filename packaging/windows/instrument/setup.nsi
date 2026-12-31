Unicode True
ManifestDPIAware true
RequestExecutionLevel admin
SetCompressor /SOLID zlib
!include "MUI2.nsh"
!include "x64.nsh"
!define PLUGIN "$COMMONFILES64\VST3\Morph 1.1.vst3"
!define DOCS "$PROGRAMFILES64\QenTerra\Morph 1.1"
!define APPKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\QenTerra.Morph.Instrument.VST3.x64"
!define UNINSTALLER "${DOCS}\Uninstall Morph.exe"
Name "Morph"
Caption "Morph Setup"
OutFile "${WORK}\morph-1.1.0-windows-x64-setup.exe"
; No directory page or /D-dependent payload: plug-in and uninstaller destinations are fixed.
InstallDir "${PLUGIN}"
BrandingText "QenTerra"
VIProductVersion "1.1.0.0"
VIAddVersionKey /LANG=1033 "ProductName" "Morph"
VIAddVersionKey /LANG=1033 "ProductVersion" "1.1.0"
VIAddVersionKey /LANG=1033 "FileVersion" "1.1.0"
VIAddVersionKey /LANG=1033 "FileDescription" "Morph VST3 instrument installer for Windows x64"
VIAddVersionKey /LANG=1033 "CompanyName" "QenTerra"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Copyright © 2026 Nikita Melnychenko (QenTerra)."
!define MUI_ICON "${PRODUCT_ICON}"
!define MUI_UNICON "${PRODUCT_ICON}"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${WORK}\plate.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${WORK}\plate.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP_STRETCH FitControl
!define MUI_UNWELCOMEFINISHPAGE_BITMAP_STRETCH FitControl
!define MUI_BGCOLOR F2EFE8
!define MUI_TEXTCOLOR 292B27
!define MUI_WELCOMEPAGE_TITLE "Install Morph"
!define MUI_WELCOMEPAGE_TEXT "Morph 1.1.0 is a VST3 MIDI instrument for Windows x64. Close your DAW before installing.$\r$\n$\r$\nPlug-in location:$\r$\n${PLUGIN}$\r$\n$\r$\nThe original Morph 1.0 plug-in and your presets stay in place."
!define MUI_FINISHPAGE_TITLE "Morph is installed"
!define MUI_FINISHPAGE_TEXT "Open Morph on an instrument track. Load two sounds, then play the result with MIDI.$\r$\n$\r$\nIf Morph does not appear, rescan VST3 plug-ins in your DAW."
!define MUI_FINISHPAGE_NOREBOOTSUPPORT
!define MUI_UNFINISHPAGE_NOREBOOTSUPPORT
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"

!macro RefusePreview parent
  StrCpy $0 "${parent}\Morph Instrument.vst3"
  System::Call 'kernel32::GetFileAttributesW(w r0) i.r1'
  ${If} $1 != -1
    MessageBox MB_OK|MB_ICONSTOP "An earlier Morph instrument was found at:$\r$\n$0$\r$\n$\r$\nClose your DAW, move that preview outside all VST3 scan folders, then run Setup again. Keep the original Morph.vst3. No files have been changed." /SD IDOK
    SetErrorLevel 12
    Abort
  ${EndIf}
!macroend

; Do not follow redirected destinations, even when repairing or uninstalling a registered copy.
!macro CheckDestination location
  StrCpy $0 "${location}"
  System::Call 'kernel32::GetFileAttributesW(w r0) i.r1'
  ${If} $1 != -1
    IntOp $1 $1 & 0x400
    ${If} $1 != 0
      MessageBox MB_OK|MB_ICONSTOP "Morph cannot modify a redirected path:$\r$\n$0$\r$\nUse the standard installation folders. Nothing was changed." /SD IDOK
      SetErrorLevel 16
      Abort
    ${EndIf}
  ${EndIf}
!macroend

!macro DeleteOwned path
  ${If} ${FileExists} "${path}"
    ClearErrors
    Delete "${path}"
    ${If} ${Errors}
      SetErrorLevel 17
      Abort "A Morph file could not be removed. Close your DAW and retry Uninstall."
    ${EndIf}
  ${EndIf}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "Morph requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  !include "${WORK}\guard.nsh"
  SetShellVarContext current
  !insertmacro RefusePreview "$LOCALAPPDATA\Programs\Common\VST3"
  !insertmacro RefusePreview "$COMMONFILES64\VST3"
  ReadRegStr $0 HKLM "${APPKEY}" "InstallLocation"
  ${If} $0 != "${PLUGIN}"
    StrCpy $0 "${PLUGIN}"
    System::Call 'kernel32::GetFileAttributesW(w r0) i.r1'
    StrCpy $0 "${DOCS}"
    System::Call 'kernel32::GetFileAttributesW(w r0) i.r2'
    ${If} $1 != -1
    ${OrIf} $2 != -1
      MessageBox MB_OK|MB_ICONSTOP "A Morph 1.1 folder already exists without the matching installer registration. Back up or move the existing Morph 1.1 folder before continuing. Nothing has been changed." /SD IDOK
      SetErrorLevel 13
      Abort
    ${EndIf}
  ${EndIf}
FunctionEnd

Function un.onInit
  SetRegView 64
  !include "${WORK}\guard.nsh"
  ReadRegStr $0 HKLM "${APPKEY}" "InstallLocation"
  ${If} $0 != "${PLUGIN}"
    MessageBox MB_OK|MB_ICONSTOP "Morph 1.1 is not registered at its standard location. Nothing was removed." /SD IDOK
    SetErrorLevel 14
    Abort
  ${EndIf}
FunctionEnd

Section
  SetShellVarContext all
  SetOverwrite on
  ClearErrors
  !include "${WORK}\install.nsh"
  SetOutPath "${DOCS}"
  WriteUninstaller "${UNINSTALLER}"
  IfErrors failed
  WriteRegStr HKLM "${APPKEY}" "DisplayName" "Morph 1.1 (VST3 x64)"
  WriteRegStr HKLM "${APPKEY}" "DisplayVersion" "1.1.0"
  WriteRegStr HKLM "${APPKEY}" "Publisher" "QenTerra"
  WriteRegStr HKLM "${APPKEY}" "InstallLocation" "${PLUGIN}"
  WriteRegStr HKLM "${APPKEY}" "DisplayIcon" "${UNINSTALLER}"
  WriteRegStr HKLM "${APPKEY}" "UninstallString" '"${UNINSTALLER}"'
  WriteRegDWORD HKLM "${APPKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${APPKEY}" "NoRepair" 1
  IfErrors failed done
  failed:
    SetErrorLevel 15
    Abort "Installation did not complete. Close your DAW, check permissions and run Setup again."
  done:
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  ; The include names every owned file. No recursive deletion, even on an upgrade.
  !include "${WORK}\uninstall.nsh"
  Delete "${UNINSTALLER}"
  RMDir "${DOCS}"
  DeleteRegKey HKLM "${APPKEY}"
SectionEnd
