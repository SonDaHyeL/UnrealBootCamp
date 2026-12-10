# Visibon Camp 배포 파일 만들기 (release 브랜치에서 실행)
#   1) Release x64 빌드
#   2) x64\Dist\VisibonCamp 폴더를 새로 만든다: exe + DLL + VC 런타임 + assets + 조작법
#   3) x64\Dist\VisibonCamp_v<버전>_win64.zip
#   4) x64\Dist\VisibonCamp_Setup_v<버전>.exe (Inno Setup)
#
# 사용:  powershell -ExecutionPolicy Bypass -File installer\make_dist.ps1
#        -NoBuild  : 빌드는 건너뛰고 지금 x64\Release 로 만든다
#        -NoSetup  : 설치 파일은 만들지 않는다
param(
    [string]$Version = "0.1",
    [switch]$NoBuild,
    [switch]$NoSetup
)

$ErrorActionPreference = 'Stop'
$root    = Split-Path $PSScriptRoot -Parent          # VisibonCamp 프로젝트 폴더
$release = Join-Path $root 'x64\Release'
$distDir = Join-Path $root 'x64\Dist'
$out     = Join-Path $distDir 'VisibonCamp'
$manual  = Join-Path $PSScriptRoot 'VisibonCamp 조작법.txt'

# Visual Studio (Insiders 포함) 위치
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath  = & $vswhere -latest -prerelease -property installationPath
if (-not $vsPath) { throw "Visual Studio를 찾지 못했어요." }

# 1) Release 빌드
if (-not $NoBuild) {
    if (Get-Process VisibonCamp -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$release*" }) {
        throw "x64\Release\VisibonCamp.exe 가 실행 중이에요. 끄고 다시 실행하세요."
    }
    $msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\amd64\MSBuild.exe'
    & $msbuild (Join-Path $root 'VisibonCamp.vcxproj') /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
    if ($LASTEXITCODE -ne 0) { throw "Release 빌드 실패" }
}

# 2) Dist 폴더 (매번 새로: 옛 파일이 남지 않게)
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory $out | Out-Null

Copy-Item (Join-Path $release 'VisibonCamp.exe') $out
Copy-Item (Join-Path $release '*.dll') $out      # vcpkg가 복사해 둔 DLL 전부 (SDL3 · mixer · mpg123 · vorbis ...)

# VC++ 런타임은 exe 옆에 (받는 사람이 재배포 패키지를 깔지 않아도 되게)
$crt = Get-ChildItem (Join-Path $vsPath 'VC\Redist\MSVC') -Directory |
    Where-Object { $_.Name -match '^\d' } | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
$crtDir = Get-ChildItem (Join-Path $crt.FullName 'x64') -Directory -Filter 'Microsoft.VC*.CRT' | Select-Object -First 1
foreach ($dll in 'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
    Copy-Item (Join-Path $crtDir.FullName $dll) $out
}

# assets: 게임이 읽는 것만 (.md 문서 · 로고 원본은 뺀다. 로고는 exe 안에 들어 있다)
robocopy (Join-Path $root 'assets') (Join-Path $out 'assets') /E /XF *.md /XD logo /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "assets 복사 실패 (robocopy $LASTEXITCODE)" }

Copy-Item $manual $out

# 빠지면 안 되는 것 확인
foreach ($need in 'VisibonCamp.exe', 'SDL3.dll', 'SDL3_mixer.dll', 'mpg123.dll', 'assets\data\regions.json') {
    if (-not (Test-Path (Join-Path $out $need))) { throw "Dist에 $need 가 없어요." }
}

# 3) ZIP
$zip = Join-Path $distDir "VisibonCamp_v${Version}_win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $out -DestinationPath $zip -CompressionLevel Optimal
Write-Host ("ZIP   : {0} ({1:N1} MB)" -f $zip, ((Get-Item $zip).Length / 1MB))

# 4) 설치 파일
if (-not $NoSetup) {
    $iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
              "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
              "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $iscc) { throw "Inno Setup 6(ISCC.exe)을 찾지 못했어요. winget install JRSoftware.InnoSetup" }
    & $iscc /Q "/DAppVersion=$Version" (Join-Path $PSScriptRoot 'VisibonCamp.iss')
    if ($LASTEXITCODE -ne 0) { throw "설치 파일 만들기 실패" }
    $setup = Join-Path $distDir "VisibonCamp_Setup_v${Version}.exe"
    Write-Host ("SETUP : {0} ({1:N1} MB)" -f $setup, ((Get-Item $setup).Length / 1MB))
}
