#Requires -Version 5.1
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
Checks a saved Forever model.json against the locally installed game and Unity player.
.DESCRIPTION
Run in a signed-in Windows desktop session with WMV closed. The viewer writes
its normal log files. This script never sends the profile, logs or PNG anywhere.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Viewer,
    [Parameter(Mandatory = $true)][string]$ModelJson,
    [string]$ExpectedSlug,
    [ValidateSet('us','eu','kr','tw')][string]$ExpectedRegion,
    [string]$OutputDirectory,
    [ValidateRange(60,3600)][int]$TimeoutSeconds = 600
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$exe = Get-Item -LiteralPath $Viewer
$json = Get-Item -LiteralPath $ModelJson
if ($exe -isnot [IO.FileInfo] -or $exe.Extension -ne '.exe') { throw 'Viewer must be a built WMV executable.' }
if ($json -isnot [IO.FileInfo] -or $json.Length -gt 4194304) { throw 'Choose a local model.json of at most 4 MiB.' }
if (Get-Process -Name $exe.BaseName -ErrorAction SilentlyContinue) { throw 'Close WMV before running the render check.' }
$character = (Get-Content -LiteralPath $json.FullName -Encoding UTF8 -Raw | ConvertFrom-Json).character
if ($ExpectedSlug -and $character.slug -ne $ExpectedSlug) { throw 'Unexpected character slug in the saved profile.' }
if ($ExpectedRegion -and $character.region -ne $ExpectedRegion) { throw 'Unexpected region in the saved profile.' }
$race = [int]$character.race.id
$sex = switch ($character.gender.enum) {
    'MALE' { 0 }
    'FEMALE' { 1 }
    default { throw 'Unknown profile gender.' }
}
if ($race -le 0) { throw 'Missing profile race.' }
if (-not $OutputDirectory) { $OutputDirectory = $json.DirectoryName }
$folder = Get-Item -LiteralPath $OutputDirectory
if ($folder -isnot [IO.DirectoryInfo]) { throw 'Choose an existing output folder.' }

# A unique filename ties one screenshot to one log and prevents stale success.
$tag = 'forever-' + [guid]::NewGuid().ToString('N')
$png = Join-Path $folder.FullName ($tag + '.png')
$log = Join-Path $exe.DirectoryName 'userSettings\log.txt'
if ($json.FullName -match '[;\r\n]' -or $png -match '[;\r\n]') {
    throw 'Choose paths without semicolons or line breaks. These separate viewer test steps.'
}
Add-Type -AssemblyName System.Drawing
$start = New-Object System.Diagnostics.ProcessStartInfo
$start.UseShellExecute = $false
$start.FileName = $exe.FullName
$start.WorkingDirectory = $exe.DirectoryName
# Start with a stock non-character model. The IPC harness changes the first
# model during its self-test, then imports our character from scratch.
$start.Arguments = '-product wowf -mo creature/bear/bear.m2 -unityipctest'
$start.EnvironmentVariables.Remove('WMV_FORCE_BUILD')
$start.EnvironmentVariables['WMV_IPCTEST_SEQUENCE'] = "forever:$($json.FullName);wait:500;screenshot:$png"
Write-Host "Testing local Forever profile. Viewer log at $log"
$process = [Diagnostics.Process]::Start($start)
try {
    if (-not $process.WaitForExit(1000 * $TimeoutSeconds)) {
        throw "WMV did not finish. Check the open viewer and $log before retrying."
    }
} finally {
    $process.Dispose()
}

# The wxWidgets headless harness exits through OnInit, including on success.
# Require the actual test verdict, correct product, successful steps and PNG.
$trace = Get-Content -LiteralPath $log -Raw
if (-not $trace -or $trace -notmatch 'WMV_FORCE_BUILD/PRODUCT selected config:[^\r\n]*\bwowf\b') {
    throw "No confirmed wowf client. Open the fully downloaded Forever client in WMV first. See $log"
}
if ($trace -notmatch '\[unityipc-test\]\s+RESULT:\s+PASS\b' -or
    $trace -notmatch 'step 1/3 forever:[^\r\n]+ -> OK\b' -or
    $trace -notmatch ("step 3/3 screenshot:[^\r\n]*" + $tag + '\.png -> OK\b') -or
    $trace -notmatch 'screenshotSaved[^\r\n]+ok=true 3840x2160\b' -or
    $trace -match 'Forever could not resolve appearances|Error during item update|Impossible to query information for item') {
    throw "Unity did not confirm a full render. Check the Forever and screenshot steps in $log"
}
$summary = [regex]::Match($trace, "Forever race=$race sex=$sex model=([1-9][0-9]*) resolved=([1-9][0-9]*) weapons=([0-2]) attachments=([0-9]+)")
if (-not $summary.Success) { throw "Missing model and equipment confirmation for this profile. See $log" }

# The C++ harness already checks the Unity request ID, file byte count, RGBA
# signature and dimensions. Reject a transparent or flat frame as well.
$image = [Drawing.Bitmap]::FromFile($png)
try {
    if ($image.Width -ne 3840 -or $image.Height -ne 2160) { throw "Unexpected capture dimensions in $png" }
    $visible = 0
    $colors = @{}
    for ($y = 8; $y -lt $image.Height; $y += 16) {
        for ($x = 8; $x -lt $image.Width; $x += 16) {
            $pixel = $image.GetPixel($x, $y)
            if ($pixel.A -gt 64) {
                $visible++
                $colors[$pixel.ToArgb() -band 0xffffff] = 1
            }
        }
    }
    if ($visible -lt 50 -or $colors.Count -lt 16) { throw "Empty or nearly uniform screenshot. Inspect $png" }
} finally {
    $image.Dispose()
}
[pscustomobject]@{
    Result = 'PASS'
    ModelFileDataID = [int]$summary.Groups[1].Value
    ResolvedItems = [int]$summary.Groups[2].Value
    Weapons = [int]$summary.Groups[3].Value
    Attachments = [int]$summary.Groups[4].Value
    Screenshot = $png
    ViewerLog = $log
}
