; GunRoute - instalador Windows (sem admin, sem UAC, bilingue PT/EN)
Unicode true
!include "MUI2.nsh"

!define APPNAME "GunRoute"
!define APPEXE "GunRoute.exe"
!define APPVERSION "1.0.0"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\GunRoute"

Name "${APPNAME}"
OutFile "..\dist\GunRoute-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\GunRoute"
InstallDirRegKey HKCU "Software\GunRoute" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

VIProductVersion "1.0.0.0"
VIAddVersionKey /LANG=1033 "ProductName" "${APPNAME}"
VIAddVersionKey /LANG=1033 "FileDescription" "GunRoute setup"
VIAddVersionKey /LANG=1033 "FileVersion" "${APPVERSION}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${APPVERSION}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "GunRoute"

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APPEXE}"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Portuguese"
!insertmacro MUI_LANGUAGE "English"

LangString DESC_App ${LANG_PORTUGUESE} "GunRoute: Tunel anime/anonimo (Tor) com escolha de VPN e proxy."
LangString DESC_App ${LANG_ENGLISH} "GunRoute: anonymous routing tunnel (Tor) with your own VPN and proxy choices."
LangString DESC_Tor ${LANG_PORTUGUESE} "Tor Expert Bundle (cliente Tor, necessario para o anonimato)."
LangString DESC_Tor ${LANG_ENGLISH} "Tor Expert Bundle (Tor client, required for anonymity)."
LangString UNINST_START ${LANG_PORTUGUESE} "Desinstalar GunRoute"
LangString UNINST_START ${LANG_ENGLISH} "Uninstall GunRoute"

Section "GunRoute" SecApp
    SectionIn RO
    SetOutPath "$INSTDIR"
    File "..\dist\GunRoute.exe"
    File "..\dist\SDL2.dll"
    SetOutPath "$INSTDIR\fonts"
    File "..\dist\fonts\Inter-Regular.ttf"
    File "..\dist\fonts\Inter-SemiBold.ttf"
    File "..\dist\fonts\Inter-Bold.ttf"
    File "..\dist\fonts\Inter-LICENSE.txt"
    SetOutPath "$INSTDIR"

    ; Registos HKCU (nunca HKLM)
    WriteRegStr HKCU "Software\GunRoute" "InstallDir" "$INSTDIR"
    WriteUninstaller "$INSTDIR\uninstall.exe"
    WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APPNAME}"
    WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${APPVERSION}"
    WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "GunRoute"
    WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\${APPEXE}"
    WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
    WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1

    ; Atalhos
    CreateDirectory "$SMPROGRAMS\GunRoute"
    CreateShortCut "$SMPROGRAMS\GunRoute\GunRoute.lnk" "$INSTDIR\${APPEXE}"
    CreateShortCut "$SMPROGRAMS\GunRoute\$(UNINST_START).lnk" "$INSTDIR\uninstall.exe"
    CreateShortCut "$DESKTOP\GunRoute.lnk" "$INSTDIR\${APPEXE}"
SectionEnd

Section "Tor" SecTor
    SectionIn RO
    SetOutPath "$INSTDIR\tor"
    File "..\dist\tor\tor.exe"
    SetOutPath "$INSTDIR\data"
    File "..\dist\data\geoip"
    File "..\dist\data\geoip6"
    SetOutPath "$INSTDIR"
SectionEnd

Section "Uninstall"
    Delete "$INSTDIR\GunRoute.exe"
    Delete "$INSTDIR\SDL2.dll"
    Delete "$INSTDIR\uninstall.exe"
    Delete "$INSTDIR\fonts\Inter-Regular.ttf"
    Delete "$INSTDIR\fonts\Inter-SemiBold.ttf"
    Delete "$INSTDIR\fonts\Inter-Bold.ttf"
    Delete "$INSTDIR\fonts\Inter-LICENSE.txt"
    RMDir "$INSTDIR\fonts"
    Delete "$INSTDIR\tor\tor.exe"
    RMDir "$INSTDIR\tor"
    Delete "$INSTDIR\data\geoip"
    Delete "$INSTDIR\data\geoip6"
    RMDir "$INSTDIR\data"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\GunRoute\GunRoute.lnk"
    Delete "$SMPROGRAMS\GunRoute\Desinstalar GunRoute.lnk"
    Delete "$SMPROGRAMS\GunRoute\Uninstall GunRoute.lnk"
    RMDir "$SMPROGRAMS\GunRoute"
    Delete "$DESKTOP\GunRoute.lnk"
    DeleteRegKey HKCU "${UNINSTKEY}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "GunRoute"
    DeleteRegKey HKCU "Software\GunRoute"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
!insertmacro MUI_DESCRIPTION_TEXT ${SecApp} $(DESC_App)
!insertmacro MUI_DESCRIPTION_TEXT ${SecTor} $(DESC_Tor)
!insertmacro MUI_FUNCTION_DESCRIPTION_END
