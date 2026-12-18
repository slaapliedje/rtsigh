; RTSigh's Windows setup program (NSIS; built by `make dist-win-setup`, which passes VERSION, SRC and OUT).
; It installs for the current user only, so it asks for no administrator rights, and holds no game
; data: the games come from the player's own Steam or GOG install, which RTSigh finds by itself.
Unicode true
!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "dev"
!endif
!define UNINST "Software\Microsoft\Windows\CurrentVersion\Uninstall\RTSigh"

Name "RTSigh ${VERSION}"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\RTSigh"
InstallDirRegKey HKCU "Software\RTSigh" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_WELCOMEPAGE_TITLE "RTSigh ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "RTSigh plays War Wind and War Wind II: Human Onslaught on a new engine.$\r$\n$\r$\nIt contains no game files. Install your own copy of the games from Steam or GOG first (before or after this setup); RTSigh finds them by itself, or asks you where they are.$\r$\n$\r$\nThis setup puts RTSigh in your own user folder and adds it to the Start menu. It needs no administrator rights."
!define MUI_FINISHPAGE_TEXT "RTSigh is installed.$\r$\n$\r$\nStart War Wind or War Wind II from the Start menu (folder RTSigh)."
!define MUI_FINISHPAGE_RUN "$INSTDIR\War Wind.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start War Wind now"
!define MUI_FINISHPAGE_RUN_NOTCHECKED

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "RTSigh" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "${SRC}\rtsigh.exe"
  File "${SRC}\SDL2.dll"
  File "${SRC}\War Wind.exe"
  File "${SRC}\War Wind II.exe"
  File "${SRC}\README.txt"
  File "${SRC}\COPYING.txt"
  SetOutPath "$INSTDIR\manifests"
  File /r "${SRC}\manifests\*.*"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\RTSigh" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNINST}" "DisplayName" "RTSigh"
  WriteRegStr HKCU "${UNINST}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST}" "Publisher" "RTSigh"
  WriteRegStr HKCU "${UNINST}" "URLInfoAbout" "https://github.com/slaapliedje/rtsigh"
  WriteRegStr HKCU "${UNINST}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINST}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST}" "NoRepair" 1
SectionEnd

Section "Start menu" SecMenu
  CreateDirectory "$SMPROGRAMS\RTSigh"
  CreateShortcut "$SMPROGRAMS\RTSigh\War Wind.lnk" "$INSTDIR\War Wind.exe"
  CreateShortcut "$SMPROGRAMS\RTSigh\War Wind II.lnk" "$INSTDIR\War Wind II.exe"
  CreateShortcut "$SMPROGRAMS\RTSigh\War Wind Editor.lnk" "$INSTDIR\rtsigh.exe" "--game 1 --editor"
  CreateShortcut "$SMPROGRAMS\RTSigh\War Wind II Editor.lnk" "$INSTDIR\rtsigh.exe" "--game 2 --editor"
  CreateShortcut "$SMPROGRAMS\RTSigh\Read me.lnk" "$INSTDIR\README.txt"
  CreateShortcut "$SMPROGRAMS\RTSigh\Uninstall RTSigh.lnk" "$INSTDIR\Uninstall.exe"
SectionEnd

Section "Desktop shortcuts" SecDesk
  CreateShortcut "$DESKTOP\War Wind (RTSigh).lnk" "$INSTDIR\War Wind.exe"
  CreateShortcut "$DESKTOP\War Wind II (RTSigh).lnk" "$INSTDIR\War Wind II.exe"
SectionEnd

; Saved games, options and the editor's maps are the player's: they stay (in %APPDATA%\RTSigh).
Section "Uninstall"
  Delete "$INSTDIR\rtsigh.exe"
  Delete "$INSTDIR\SDL2.dll"
  Delete "$INSTDIR\War Wind.exe"
  Delete "$INSTDIR\War Wind II.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\COPYING.txt"
  RMDir /r "$INSTDIR\manifests"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\RTSigh\War Wind.lnk"
  Delete "$SMPROGRAMS\RTSigh\War Wind II.lnk"
  Delete "$SMPROGRAMS\RTSigh\War Wind Editor.lnk"
  Delete "$SMPROGRAMS\RTSigh\War Wind II Editor.lnk"
  Delete "$SMPROGRAMS\RTSigh\Read me.lnk"
  Delete "$SMPROGRAMS\RTSigh\Uninstall RTSigh.lnk"
  RMDir "$SMPROGRAMS\RTSigh"
  Delete "$DESKTOP\War Wind (RTSigh).lnk"
  Delete "$DESKTOP\War Wind II (RTSigh).lnk"
  DeleteRegKey HKCU "${UNINST}"
  DeleteRegKey HKCU "Software\RTSigh"
SectionEnd
