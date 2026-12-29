# Local, pinned Windows x64 build. Does not edit the registry or system PATH.
[CmdletBinding()]
param([ValidateRange(1,32)][int]$Jobs=8, [switch]$Offline, [switch]$Loopback,
      [switch]$Gui, [switch]$UiTest, [switch]$Measure, [switch]$Package, [string]$Python)
$ErrorActionPreference = 'Stop'
if ($Measure) { $UiTest = $true }
if ($UiTest -or $Package) { $Gui = $true }
$root = Split-Path $PSScriptRoot -Parent
$deps = Join-Path $root '.deps'
$null = New-Item -Path $deps -ItemType Directory -Force
function Install-BuptDependency([string]$file, [string]$url, [string]$hash, [string]$check) {
    $archive = Join-Path $deps $file
    $marker = "$archive.ready"
    if ((Test-Path -LiteralPath (Join-Path $deps $check)) -and (Test-Path $marker) -and
        ((Get-Content $marker -Raw).Trim() -eq $hash)) { return }
    if (!(Test-Path -LiteralPath $archive) -or ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $hash)) {
        if ($Offline) { throw "Missing or invalid offline archive: $file" }
        Write-Host "Downloading $file"
        & curl.exe -fSL --retry 3 --connect-timeout 20 $url -o "$archive.part"
        if ($LASTEXITCODE -ne 0) { throw "Download failed: $url" }
        if ((Get-FileHash "$archive.part" -Algorithm SHA256).Hash -ne $hash) {
            throw "SHA256 mismatch: $file"
        }
        Move-Item -Force -LiteralPath "$archive.part" -Destination $archive
    }
    Write-Host "Extracting $file"
    & tar.exe -xf $archive -C $deps
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath (Join-Path $deps $check))) {
        throw "Extraction failed: $file (Windows tar with zstd support required)"
    }
    Set-Content -LiteralPath $marker -Value $hash -Encoding ascii
}

Install-BuptDependency 'gcc.zip' 'https://github.com/brechtsanders/winlibs_mingw/releases/download/15.2.0posix-13.0.0-ucrt-r3/winlibs-x86_64-posix-seh-gcc-15.2.0-mingw-w64ucrt-13.0.0-r3.zip' '7190d0a4970877cafb99eca33273a9c8dc1475a88e198d1f78800261d677b206' 'mingw64\bin\g++.exe'
Install-BuptDependency 'ninja.zip' 'https://github.com/ninja-build/ninja/releases/download/v1.13.1/ninja-win.zip' '26a40fa8595694dec2fad4911e62d29e10525d2133c9a4230b66397774ae25bf' 'ninja.exe'
Install-BuptDependency 'pj.zip' 'https://codeload.github.com/pjsip/pjproject/zip/refs/tags/2.18' '6767df1355cfd9eac80e50ba1187c2f27fcd30dd61d0e76098a219576b3fc8c5' 'pjproject-2.18\CMakeLists.txt'
Install-BuptDependency 'sdl.zip' 'https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.zip' 'f15cff5fca62ec9381a016ef1d42a95c638cd72d2f226ba5781c76fe43dbd1ac' 'SDL2-2.32.10\x86_64-w64-mingw32\bin\SDL2.dll'
Install-BuptDependency 'vpx.tar.zst' 'https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-libvpx-1.17.0-1-any.pkg.tar.zst' '8ff6919dbb88ea26ce28d22fd81d6f0d6e200cf56a4dd81ffc2d33124fe98024' 'ucrt64\bin\libvpx-1.dll'

if (($Gui -or $Loopback) -and !$Python) {
    $installed = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($installed -and $installed.Source -notlike '*\Microsoft\WindowsApps\python.exe') {
        $Python = $installed.Source
    } else {
        $archive = Join-Path $deps 'python.zip'
        $hash = '4ACBED6DD1C744B0376E3B1CF57CE906F9DC9E95E68824584C8099A63025A3C3'
        $folder = Join-Path $deps 'python'
        if (!(Test-Path $archive) -or (Get-FileHash $archive).Hash -ne $hash) {
            if ($Offline) { throw 'Provide -Python or cache .deps/python.zip for offline builds.' }
            & curl.exe -fSL --retry 3 --connect-timeout 20 'https://www.python.org/ftp/python/3.12.10/python-3.12.10-embed-amd64.zip' -o "$archive.part"
            if ($LASTEXITCODE -or (Get-FileHash "$archive.part").Hash -ne $hash) { throw 'Python download failed' }
            Move-Item -LiteralPath "$archive.part" -Destination $archive -Force
        }
        $Python = Join-Path $folder 'python.exe'
        if (!(Test-Path $Python)) {
            $null = New-Item -ItemType Directory -Force $folder
            & tar.exe -xf $archive -C $folder
            if ($LASTEXITCODE) { throw 'Python extraction failed' }
        }
    }
}
if ($Gui) {
    $qtArgs = @()
    if ($Offline) { $qtArgs += '--offline' }
    & $Python (Join-Path $PSScriptRoot 'qt_deps.py') @qtArgs
    if ($LASTEXITCODE -ne 0) { throw 'Qt SDK setup failed' }
}

# An ASCII path is necessary for MinGW ld. Keep Ninja's cached path stable.
$oldPath = $env:Path
$driveFile = Join-Path $deps 'build-drive.txt'
$drive = if (Test-Path $driveFile) { (Get-Content $driveFile -Raw).Trim() } else {
    @('V:','U:','T:','S:','R:','Q:','P:','O:','N:','M:') | Where-Object {
        !([IO.DriveInfo]::GetDrives().Name -contains "$_\")
    } | Select-Object -First 1
}
if (!$drive -or $drive -notmatch '^[M-V]:$' -or [IO.DriveInfo]::GetDrives().Name -contains "$drive\") {
    throw "Build drive $drive unavailable. See docs/build.md."
}
& subst.exe $drive $root
if ($LASTEXITCODE -ne 0) { throw "Cannot create temporary drive $drive" }
try {
    Set-Content $driveFile $drive -Encoding ascii
    Push-Location "$drive\"
    try {
        $env:Path = "$drive\.deps\mingw64\bin;$oldPath"
        $targets = @('bupt-call','pjsua','protocol-test')
        if ($Loopback) { $targets += 'video-motion-test' }
        $withQt = 'OFF'
        if ($Gui) {
            $withQt = 'ON'
            $targets += 'bupt_gui'
            if ($UiTest) { $targets += 'gui-test' }
            $qt = "$drive\.deps\qt\ucrt64"
            $null = New-Item -ItemType Directory -Force 'out/qt-runtime'
            foreach ($dll in 'libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll') {
                Copy-Item -LiteralPath "$qt\bin\$dll" -Destination 'out/qt-runtime' -Force
            }
            $env:Path = "$drive\out\qt-runtime;$env:Path"
        }
        & cmake.exe -S . -B build-win -G Ninja "-DBUPT_GUI=$withQt" "-DCMAKE_MAKE_PROGRAM=$drive/.deps/ninja.exe" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-no-canonical-prefixes -DCMAKE_CXX_FLAGS=-no-canonical-prefixes
        if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
        if ($Gui) { $env:Path += ";$qt\bin" }
        & cmake.exe --build build-win --target @targets -j $Jobs
        if ($LASTEXITCODE -ne 0) { throw 'Compilation failed' }
        & ctest.exe --test-dir build-win --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed' }
        if ($UiTest) {
            $oldMeasure = $env:BUPT_MEASURE
            try {
                if ($Measure) { $env:BUPT_MEASURE='1' }
                & '.\build-win\gui\gui-test.exe' -o 'out/ui-results.txt,txt'
                $testCode = $LASTEXITCODE
            } finally { $env:BUPT_MEASURE=$oldMeasure }
            Get-Content -LiteralPath 'out/ui-results.txt'
            if ($testCode -ne 0) { throw 'Qt integration tests failed' }
        }
    } finally { Pop-Location }
} finally {
    $env:Path = $oldPath
    & subst.exe $drive /D
}
if ($Loopback) {
    & $Python (Join-Path $root 'tests\core\test_media_summary.py')
    if ($LASTEXITCODE -ne 0) { throw 'Packet analysis tests failed' }
    & $Python (Join-Path $root 'tests\core\loopback.py')
    if ($LASTEXITCODE -ne 0) { throw 'Loopback test failed' }
    & $Python (Join-Path $root 'tests/core/video_motion.py')
    if ($LASTEXITCODE -ne 0) { throw 'Video motion test failed' }
}
if ($Package) {
    & $Python (Join-Path $root 'packaging\package.py')
    if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
}
Write-Host "Ready: $root\build-win\bin\bupt-call.exe"
if ($Gui) { Write-Host "Ready: $root\build-win\gui\BUPT-Talk.exe" }
