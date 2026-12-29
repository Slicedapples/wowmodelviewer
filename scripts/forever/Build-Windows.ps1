# SPDX-License-Identifier: GPL-3.0-or-later
# Use on a clean, disposable hosted Windows runner. No game data is included.
param([Parameter(Mandatory)][ValidateSet('Dependencies','Build','Package')][string]$Phase)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'This script stages a release on GitHub-hosted Windows runners only.'
}
$repo = $env:GITHUB_WORKSPACE
Set-Location $repo
$tools = Join-Path $env:RUNNER_TEMP 'forever'
$upstream = Join-Path $tools 'wmv11'
$qt = 'C:\Qt\5.13.2\msvc2017_64'
$wx = "$repo\ThirdParty\wxWidgets33"
$vc = $env:VCPKG_INSTALLATION_ROOT
if (!$vc) { $vc = 'C:\vcpkg' }
$build = 'D:\wmv-build'
function Get-CheckedDownload([string]$Uri, [string]$File, [string]$Digest) {
    curl.exe -fLsS --proto '=https' --proto-redir '=https' --retry 3 --connect-timeout 25 --max-time 180 -o $File $Uri
    if ($LASTEXITCODE -ne 0) { throw "Download failed for $File" }
    if ((Get-FileHash $File -Algorithm SHA256).Hash -ne $Digest) { throw "Digest mismatch for $File" }
}
function Expand-CheckedArchive([string]$Path, [string]$Destination) {
    7z.exe x -aoa -y "-o$Destination" $Path
    if ($LASTEXITCODE -ne 0) { throw "Cannot extract $Path" }
}
if ($Phase -eq 'Dependencies') {
    New-Item -Type Directory -Force $tools | Out-Null
    $qtUrl = 'https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt5_5132/qt.qt5.5132.win64_msvc2017_64/5.13.2-0-201910281254qtbase-Windows-Windows_10-MSVC2017-Windows-Windows_10-X86_64.7z'
    Get-CheckedDownload $qtUrl "$tools\qtbase.7z" '180a6a6a99921c9847eebcf65c770ea43353f46cf3da25af7550cb39b5e47f94'
    Expand-CheckedArchive "$tools\qtbase.7z" 'C:\Qt'
    @('[Paths]', 'Prefix=..') | Set-Content -Encoding ascii "$qt\bin\qt.conf"
    if (!(Test-Path "$qt\lib\cmake\Qt5\Qt5Config.cmake")) { throw 'Qt5 development files missing' }
    $wxPackages = [ordered]@{
        'wxWidgets-3.3.3-headers.7z' = 'cbd0481d791f4c2629175b6c10ea22d08821e75749645d131e1e9edd29554710'
        'wxMSW-3.3.3_vc14x_x64_Dev.7z' = '35aefecaa0ba3b34ef4b6e9a0bf5a86f8f97f76bc49fc474f85ebdf4fec84c77'
        'wxMSW-3.3.3_vc14x_x64_ReleaseDLL.7z' = 'b990cea91a25ae8548ea6b382973848d8c3d9682198825cbbe3e5c52d221fab2'
    }
    foreach ($archive in $wxPackages.Keys) {
        Get-CheckedDownload "https://github.com/wxWidgets/wxWidgets/releases/download/v3.3.3/$archive" "$tools\$archive" $wxPackages[$archive]
        Expand-CheckedArchive "$tools\$archive" $wx
    }
    # The SHA-256 digest from the upstream release pins the prebuilt Unity player and OpenSSL runtime.
    Get-CheckedDownload 'https://github.com/wowmodelviewer/wowmodelviewer/releases/download/1.1/WoWModelViewer-Setup-1.1.exe' "$tools\wmv11.exe" 'cb29777babf293bbe8e160437ed929ac11dff1b9a31c2a36b13a5b188cbd7edf'
    $setup = Start-Process "$tools\wmv11.exe" -Wait -PassThru -ArgumentList @('/VERYSILENT','/SP-','/NORESTART','/SUPPRESSMSGBOXES',"/DIR=$upstream","/LOG=$tools\setup.log")
    if ($setup.ExitCode -ne 0 -or !(Test-Path "$upstream\tools\unity-renderer\UnityRenderer.exe")) {
        Get-Content "$tools\setup.log" -Tail 25
        throw 'Cannot stage the official 1.1 player'
    }
    & "$vc\vcpkg.exe" install glew:x64-windows-static-md libjpeg-turbo:x64-windows libpng:x64-windows
    if ($LASTEXITCODE -ne 0) { throw 'vcpkg dependency install failed' }
}
if ($Phase -eq 'Build') {
    # Adapt the upstream maintainer's absolute vcpkg paths only in this disposable checkout.
    $rootCmake = Join-Path $repo CMakeLists.txt
    $paths = [IO.File]::ReadAllText($rootCmake).Replace('C:/Users/Rasmus Lund/vcpkg',$vc.Replace('\','/'))
    [IO.File]::WriteAllText($rootCmake,$paths)
    # These two non-distributable data files are IDE-only sources. WMV fetches them at first launch.
    foreach ($data in 'bin_support/wow/listfile.csv','bin_support/Encryption/extraEncryptionKeys.csv') {
        if (!(Test-Path $data)) { New-Item -ItemType File -Force $data | Out-Null }
    }
    cmake -S . -B $build -G 'Visual Studio 17 2022' -A x64 -DWMV_BUILD_FBX_EXPORTER=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
    $env:CL = '/MP3'
    cmake --build $build --config Release --parallel 3 -- /p:CL_MPCount=3 /verbosity:minimal
    if ($LASTEXITCODE -ne 0) { throw 'MSVC build failed' }
}
if ($Phase -eq 'Package') {
    $stage = Join-Path $repo 'installer\stage'
    & "$repo\installer\build-installer.ps1" -StageOnly -Stage $stage -BuildDir $build -PlayerDir "$upstream\tools\unity-renderer" -OpenSslDir $upstream -QtBinDir "$qt\bin" -WxDllDir "$wx\lib\vc14x_x64_dll"
    foreach ($name in 'jpeg*.dll','libpng*.dll','zlib*.dll') {
        Get-ChildItem "$vc\installed\x64-windows\bin" -Filter $name | Copy-Item -Destination $stage
    }
    Copy-Item "$qt\bin\Qt5Widgets.dll" $stage
    Copy-Item "$repo\Tools\Forever\Test-ForeverRender.ps1" $stage
    Copy-Item "$repo\Tools\Forever\Render-check.md" $stage
    Copy-Item "$repo\Tools\Forever\README.md" "$stage\Forever.md"
    $exe = "$stage\wowmodelviewer.exe"
    "Source revision $env:GITHUB_SHA" | Set-Content "$stage\BUILD.txt"
    $digest = (Get-FileHash $exe -Algorithm SHA256).Hash
    Write-Host "wowmodelviewer.exe SHA256 $digest"
    "$digest *wowmodelviewer.exe" | Set-Content "$stage\wowmodelviewer.exe.sha256" -Encoding ascii
    # Start a separate copy. Never package transient logs, preferences or downloads.
    $probe = "$tools\smoke"
    Copy-Item $stage -Recurse -Destination $probe
    $hostProcess = Start-Process "$probe\wowmodelviewer.exe" -WorkingDirectory $probe -PassThru
    $ready = $false
    try {
        for ($i=0; $i -lt 45; $i++) {
            Start-Sleep -Seconds 1
            if ($hostProcess.HasExited) { throw "Viewer terminated during startup ($($hostProcess.ExitCode))" }
            $log = "$probe\userSettings\log.txt"
            if ((Test-Path $log) -and (Select-String -Path $log -SimpleMatch 'unityReady' -Quiet)) {
                $ready = $true
                break
            }
        }
        if (!(Test-Path "$probe\userSettings\log.txt")) { throw 'The viewer did not initialize logging' }
        if (!$ready) { Write-Warning 'Player handshake not confirmed on the hosted runner.' }
        "Host started. Unity handshake $ready. No WoW installation on this runner." | Add-Content "$stage\BUILD.txt"
    } finally {
        foreach ($name in 'log.txt','unityRenderer.log') {
            if (Test-Path "$probe\userSettings\$name") { Get-Content "$probe\userSettings\$name" -Tail 25 }
        }
        if (!$hostProcess.HasExited) { Stop-Process -Id $hostProcess.Id -Force }
    }
}
