# AirPods Control (C++/WinUI 3) 빌드. 결과: build\<구성>\AirPodsControl.exe (폴더 전체가 배포 단위)
#   ./build.ps1            릴리스 빌드
param([string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -prerelease -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'Visual Studio(C++ 데스크톱 개발)의 MSBuild를 찾지 못했습니다.' }
& $msbuild AirPodsControl.vcxproj -restore -p:Configuration=$Configuration -p:Platform=x64 -m -v:m -nologo
if ($LASTEXITCODE -ne 0) { throw '빌드에 실패했습니다.' }
"빌드 완료: build\$Configuration\AirPodsControl.exe"
