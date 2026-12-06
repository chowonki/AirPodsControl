# AirPods Control (C++/WinUI 3) 빌드. 결과: build\<구성>\AirPodsControl.exe (폴더 전체가 배포 단위)
#   ./build.ps1               릴리스 빌드
#   ./build.ps1 -Installer    릴리스 빌드 후 설치 프로그램까지 (build\installer\AirPodsControl-Setup.exe)
param([string]$Configuration = 'Release', [switch]$Installer)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -prerelease -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'Visual Studio(C++ 데스크톱 개발)의 MSBuild를 찾지 못했습니다.' }
& $msbuild AirPodsControl.vcxproj -restore -p:Configuration=$Configuration -p:Platform=x64 -m -v:m -nologo
if ($LASTEXITCODE -ne 0) { throw '빌드에 실패했습니다.' }
"빌드 완료: build\$Configuration\AirPodsControl.exe"

if ($Installer) {
    if ($Configuration -ne 'Release') { throw '설치 프로그램은 Release 빌드로만 만듭니다.' }
    # Inno Setup 6의 명령줄 컴파일러. 모든 사용자용/현재 사용자용 설치 위치를 차례로 본다.
    $iscc = @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
    ) | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $iscc) { throw 'Inno Setup 6을 찾지 못했습니다. 설치: winget install JRSoftware.InnoSetup' }
    & $iscc /Qp installer.iss
    if ($LASTEXITCODE -ne 0) { throw '설치 프로그램 만들기에 실패했습니다.' }
    "설치 프로그램: build\installer\AirPodsControl-Setup.exe"
}
