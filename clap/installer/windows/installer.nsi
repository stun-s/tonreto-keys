; The installer for Windows, of the CLAP and the VST3 that a build for Windows leaves in <plugins>, made by NSIS on any system:
;   makensis -DVERSION=<version> -DPLUGINS=<plugins> -DOUT=<file> installer.nsi
; They go where every host looks, which is for all users, so Windows asks to allow it. It isn't signed, so SmartScreen has to be told to run it.
Unicode true
!include MUI2.nsh
!include x64.nsh
!define NAME "Tonreto Keys"
!define LISTED "Software\Microsoft\Windows\CurrentVersion\Uninstall\${NAME}"
Name "${NAME}"
OutFile "${OUT}"
SetCompressor /SOLID lzma
RequestExecutionLevel admin
InstallDir "$PROGRAMFILES64\${NAME}"   ; only the license, the notices and what uninstalls it
BrandingText "${NAME} ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey ProductName "${NAME}"
VIAddVersionKey FileDescription "${NAME} installer"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey LegalCopyright "GNU GPLv3"

!define MUI_COMPONENTSPAGE_NODESC
!define MUI_COMPONENTSPAGE_TEXT_TOP "This installs ${NAME} ${VERSION}. Updating? Quit your DAW first, or Windows won't let the old version be replaced."
!define MUI_FINISHPAGE_TITLE "${NAME} is installed"
!define MUI_FINISHPAGE_TEXT "Open your DAW and look for it among your instruments, under Tonreto. If it isn't there, rescan your plugins."
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "VST3, for most hosts" VST3
  SetOutPath "$COMMONFILES64\VST3"
  RMDir /r "$COMMONFILES64\VST3\${NAME}.vst3"
  File /r "${PLUGINS}/VST3/${NAME}.vst3"
SectionEnd

Section "CLAP, for Bitwig, REAPER and others" CLAP
  SetOutPath "$COMMONFILES64\CLAP"
  File "${PLUGINS}/CLAP/${NAME}.clap"
SectionEnd

Section "-papers"
  SetOutPath "$INSTDIR"
  File "${PLUGINS}/LICENSE"
  File "${PLUGINS}/NOTICES.txt"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${LISTED}" DisplayName "${NAME}"
  WriteRegStr HKLM "${LISTED}" DisplayVersion "${VERSION}"
  WriteRegStr HKLM "${LISTED}" Publisher "Tonreto"
  WriteRegStr HKLM "${LISTED}" URLInfoAbout "https://tonreto.com/"
  WriteRegStr HKLM "${LISTED}" UninstallString '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${LISTED}" QuietUninstallString '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKLM "${LISTED}" NoModify 1
  WriteRegDWORD HKLM "${LISTED}" NoRepair 1
  SectionGetSize ${VST3} $0
  SectionGetSize ${CLAP} $1
  IntOp $0 $0 + $1
  WriteRegDWORD HKLM "${LISTED}" EstimatedSize $0
SectionEnd

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${NAME} needs a 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

; The panel is drawn by Microsoft's WebView2, which Windows 11 has and Windows 10 is given by its updates
Function .onInstSuccess
  ReadRegStr $0 HKLM "SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" pv
  ${If} $0 == ""
    ReadRegStr $0 HKCU "Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" pv
  ${EndIf}
  ${If} $0 == ""
    MessageBox MB_ICONINFORMATION "${NAME} is installed, but its panel needs Microsoft Edge WebView2, which this PC doesn't seem to have. It's a free download from Microsoft." /SD IDOK
  ${EndIf}
FunctionEnd

Section "Uninstall"
  SetRegView 64
  RMDir /r "$COMMONFILES64\VST3\${NAME}.vst3"
  Delete "$COMMONFILES64\CLAP\${NAME}.clap"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\NOTICES.txt"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${LISTED}"
SectionEnd
