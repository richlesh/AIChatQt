; NSIS installer for AIChatQt. Build with:
;   makensis /DVERSION=0.9.0 /DARCH=x64 /DSTAGE_DIR=<deployed dir> /DOUT_FILE=<setup.exe> installer.nsi
!include "MUI2.nsh"

!ifndef VERSION
  !error "pass /DVERSION=x.y.z"
!endif
!ifndef ARCH
  !define ARCH "x64"
!endif
!ifndef STAGE_DIR
  !error "pass /DSTAGE_DIR=<deployed app directory>"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "AIChatQt-${VERSION}-${ARCH}-Setup.exe"
!endif

Name "AIChatQt ${VERSION}"
OutFile "${OUT_FILE}"
InstallDir "$PROGRAMFILES64\AIChatQt"
InstallDirRegKey HKLM "Software\GlowingCat\AIChatQt" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

!define MUI_ICON "..\icons\AIChatQt.ico"
!define MUI_UNICON "..\icons\AIChatQt.ico"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "AIChatQt"
  SetOutPath "$INSTDIR"
  File /r "${STAGE_DIR}\*.*"
  WriteRegStr HKLM "Software\GlowingCat\AIChatQt" "InstallDir" "$INSTDIR"
  CreateShortcut "$DESKTOP\AIChatQt.lnk" "$INSTDIR\AIChatQt.exe"
  CreateDirectory "$SMPROGRAMS\AIChatQt"
  CreateShortcut "$SMPROGRAMS\AIChatQt\AIChatQt.lnk" "$INSTDIR\AIChatQt.exe"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AIChatQt" "DisplayName" "AIChatQt"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AIChatQt" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AIChatQt" "Publisher" "Glowing Cat Software"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AIChatQt" "DisplayIcon" "$INSTDIR\AIChatQt.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AIChatQt" "UninstallString" "$INSTDIR\uninstall.exe"
SectionEnd

Section "Uninstall"
  RMDir /r "$INSTDIR"
  Delete "$DESKTOP\AIChatQt.lnk"
  RMDir /r "$SMPROGRAMS\AIChatQt"
  DeleteRegKey HKLM "Software\GlowingCat\AIChatQt"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\AIChatQt"
SectionEnd
