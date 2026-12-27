Unicode true
Target amd64-unicode
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 8

!include "MUI2.nsh"
!include "LogicLib.nsh"

!ifndef PAYLOAD
    !define PAYLOAD "..\build\windows"
!endif
!ifndef OUTPUT
    !define OUTPUT "..\build\ZoneEngine-Setup-x64.exe"
!endif
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ZoneEngine"
!define VERSION "1.0.1"

Name "ZoneEngine"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\ZoneEngine"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "ZoneEngine"
VIAddVersionKey "FileDescription" "ZoneEngine — Битва за деревню"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "CompanyName" "quarymen"
VIAddVersionKey "LegalCopyright" "ZoneEngine"

!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Установка ZoneEngine"
!define MUI_WELCOMEPAGE_TEXT "Игра «Битва за деревню» будет установлена для текущего пользователя в папку $LOCALAPPDATA\Programs\ZoneEngine.$\r$\n$\r$\nДля запуска нужен видеодрайвер с поддержкой OpenGL 2.1."
!define MUI_FINISHPAGE_RUN "$INSTDIR\zone-engine.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Запустить игру"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"

; Install and remove the same files. Keep screenshots and other user files.
!macro AddFile dir name
    SetOutPath "$INSTDIR${dir}"
    File "${PAYLOAD}${dir}\${name}"
!macroend

!macro RemoveFile dir name
    Delete "$INSTDIR${dir}\${name}"
!macroend

!macro GameFiles operation
    !insertmacro ${operation} "" "zone-engine.exe"
    !insertmacro ${operation} "" "SDL2.dll"
    !insertmacro ${operation} "" "SDL2_ttf.dll"
    !insertmacro ${operation} "" "README.md"
    !insertmacro ${operation} "" "CREDITS.md"
    !insertmacro ${operation} "" "SDL2-LICENSE.txt"
    !insertmacro ${operation} "" "SDL2_ttf-LICENSE.txt"
    !insertmacro ${operation} "" "FreeType-LICENSE.txt"
    !insertmacro ${operation} "" "HarfBuzz-LICENSE.txt"
    !insertmacro ${operation} "\levels" "village.lua"
    !insertmacro ${operation} "\scripts" "selftest.lua"
    !insertmacro ${operation} "\scripts" "smoke_level.lua"
    !insertmacro ${operation} "\plugins\hello" "plugin.lua"
    !insertmacro ${operation} "\plugins\score_board" "plugin.lua"
    !insertmacro ${operation} "\assets\fonts" "DejaVuSans-Bold.ttf"
    !insertmacro ${operation} "\assets\fonts" "DejaVu-LICENSE.txt"
    !insertmacro ${operation} "\assets\models" "ak47.obj"
    !insertmacro ${operation} "\assets\models" "pistol.obj"
    !insertmacro ${operation} "\assets\models\tree" "bark.tga"
    !insertmacro ${operation} "\assets\models\tree" "leaf.tga"
    !insertmacro ${operation} "\assets\models\tree" "trunk_a.obj"
    !insertmacro ${operation} "\assets\models\tree" "trunk_b.obj"
    !insertmacro ${operation} "\assets\models\tree" "trunk_c.obj"
    !insertmacro ${operation} "\assets\models\tree" "canopy_a.obj"
    !insertmacro ${operation} "\assets\models\tree" "canopy_b.obj"
    !insertmacro ${operation} "\assets\models\tree" "canopy_c.obj"
    !insertmacro ${operation} "\assets\skins" "blue_wood.tga"
    !insertmacro ${operation} "\assets\skins" "brick.tga"
    !insertmacro ${operation} "\assets\skins" "concrete.tga"
    !insertmacro ${operation} "\assets\skins" "damaged_plaster.tga"
    !insertmacro ${operation} "\assets\skins" "dirt.tga"
    !insertmacro ${operation} "\assets\skins" "metal.tga"
    !insertmacro ${operation} "\assets\skins" "plaster.tga"
    !insertmacro ${operation} "\assets\skins" "roof_sheet.tga"
    !insertmacro ${operation} "\assets\skins" "rust.tga"
    !insertmacro ${operation} "\assets\skins" "sky.tga"
    !insertmacro ${operation} "\assets\skins" "terrain.tga"
    !insertmacro ${operation} "\assets\skins" "wood.tga"
    !insertmacro ${operation} "\assets\skins" "blue_wood_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "brick_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "concrete_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "damaged_plaster_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "dirt_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "metal_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "plaster_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "roof_sheet_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "rust_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "terrain_pbr.tga"
    !insertmacro ${operation} "\assets\skins" "wood_pbr.tga"
    !insertmacro ${operation} "\assets\sounds" "cannon.wav"
    !insertmacro ${operation} "\assets\sounds" "click.wav"
    !insertmacro ${operation} "\assets\sounds" "dig.wav"
    !insertmacro ${operation} "\assets\sounds" "explosion.wav"
    !insertmacro ${operation} "\assets\sounds" "reload.wav"
    !insertmacro ${operation} "\assets\sounds" "rocket.wav"
    !insertmacro ${operation} "\assets\sounds" "shot.wav"
!macroend

Section "ZoneEngine" Game
    SectionIn RO
    SetShellVarContext current
    SetRegView 64
    SetOverwrite on
    !insertmacro GameFiles AddFile
    SetOutPath "$INSTDIR"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateDirectory "$SMPROGRAMS\ZoneEngine"
    CreateShortcut "$SMPROGRAMS\ZoneEngine\Битва за деревню.lnk" "$INSTDIR\zone-engine.exe"
    CreateShortcut "$SMPROGRAMS\ZoneEngine\Удалить ZoneEngine.lnk" "$INSTDIR\Uninstall.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "ZoneEngine — Битва за деревню"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "quarymen"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Ярлык на рабочем столе" Desktop
    CreateShortcut "$DESKTOP\ZoneEngine.lnk" "$INSTDIR\zone-engine.exe"
SectionEnd

Section "Uninstall"
    SetShellVarContext current
    SetRegView 64
    Delete "$INSTDIR\zone-engine.exe"
    ${If} ${FileExists} "$INSTDIR\zone-engine.exe"
        MessageBox MB_OK|MB_ICONEXCLAMATION "Закройте игру и повторите удаление." /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}
    !insertmacro GameFiles RemoveFile
    RMDir "$INSTDIR\plugins\hello"
    RMDir "$INSTDIR\plugins\score_board"
    RMDir "$INSTDIR\plugins"
    RMDir "$INSTDIR\levels"
    RMDir "$INSTDIR\scripts"
    RMDir "$INSTDIR\assets\models\tree"
    RMDir "$INSTDIR\assets\models"
    RMDir "$INSTDIR\assets\skins"
    RMDir "$INSTDIR\assets\sounds"
    RMDir "$INSTDIR\assets\fonts"
    RMDir "$INSTDIR\assets"
    Delete "$SMPROGRAMS\ZoneEngine\Битва за деревню.lnk"
    Delete "$SMPROGRAMS\ZoneEngine\Удалить ZoneEngine.lnk"
    RMDir "$SMPROGRAMS\ZoneEngine"
    Delete "$DESKTOP\ZoneEngine.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
