[CmdletBinding()]
param([switch]$Test)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    function Get-VerifiedArchive($Name, $Uri, $Digest) {
        $file = "build\$Name.zip"
        if (!(Test-Path $file)) { Invoke-WebRequest $Uri -OutFile $file }
        if ((Get-FileHash $file -Algorithm SHA256).Hash -ne $Digest) { throw "Checksum mismatch for $file" }
        $stamp = "build\$Name\.verified"
        if (!(Test-Path $stamp) -or (Get-Content $stamp) -ne $Digest) {
            Expand-Archive $file "build\$Name" -Force
            Set-Content $stamp $Digest
        }
    }
    function Invoke-Compiler([string]$Tool, [string[]]$Params) {
        & $Tool @Params
        if ($LASTEXITCODE -ne 0) { throw "Build or test failure in $Tool ($LASTEXITCODE)" }
    }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install Visual Studio Build Tools with x64 C++ and Windows SDK.' }
    $csc = "$vs\MSBuild\Current\Bin\Roslyn\csc.exe"
    & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
    $package = 'dist\mods'
    $companion = "$package\6Reels"
    $runtime = 'dist\ViceHook-0.28.1'
    New-Item -ItemType Directory -Force build,$companion,$runtime | Out-Null
    Get-VerifiedArchive vh 'https://github.com/0x000NULL/vicehook/releases/download/v0.28.1/ViceHook-0.28.1-windows-x64.zip' '1f680106b9502a3d7cdaec89749875ab07e2cb22f9b08ca73a4272abf6870834'
    Get-VerifiedArchive web 'https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.4402.50/microsoft.web.webview2.1.0.4402.50.nupkg' 'ce932a5fc2e49a050839434eec3d31f8ff0b7cb8e2ffcc79cb541b256f4b1f2b'
    $cpp = '/nologo','/std:c++17','/W4','/WX','/EHsc','/MT','/O2','/Ibuild\vh\SDK\inc'
    Invoke-Compiler cl.exe ($cpp + '/LD','src\plugin.cpp','/Fo:build\plugin.obj','/link',"/OUT:$package\6Reels.asi")
    $core = 'build\web\lib\net462\Microsoft.Web.WebView2.Core.dll'
    $loader = 'build\web\runtimes\win-x64\native\WebView2Loader.dll'
    $cs = '/nologo','/target:winexe','/platform:x64','/unsafe','/optimize','/warnaserror','/resource:src\player.js,player.js',"/r:$core",'src\*.cs'
    Invoke-Compiler $csc ($cs + "/out:$companion\6ReelsHost.exe")
    Copy-Item $loader,$core,'build\web\LICENSE.txt','build\web\NOTICE.txt' $companion -Force
    Copy-Item 'build\vh\bin\ViceHook.dll','build\vh\LICENSE','build\vh\NOTICE.md' $runtime -Force
    Copy-Item 'build\vh\LICENSE' "$companion\ViceHook-LICENSE" -Force
    Copy-Item 'build\vh\NOTICE.md' "$companion\ViceHook-NOTICE.md" -Force
    Copy-Item 'packaging\Install.ps1','packaging\README.txt','packaging\Install with ViceHook.cmd' dist -Force
    if ($Test) {
        & .\tests\performance.ps1
        $exports = dumpbin.exe /nologo /exports "$runtime\ViceHook.dll" | ForEach-Object {
            if ($_ -match '^\s+\d+\s+\w+\s+\w+ (\w+)$') { $Matches[1] }
        }
        $api = [regex]::Matches((Get-Content -Raw 'src\plugin.cpp'), '\b(?:MEMBER|X)\((\w+)\)') |
            ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -ne 'fn' }
        if (!$api -or ($api | Where-Object { $_ -notin $exports })) { throw 'ViceHook API mismatch' }
        Write-Host "PASS: $($api.Count) required ViceHook exports"
        $mock = 'build\simulation'
        $helper = "$mock\6Reels"
        New-Item -ItemType Directory -Force $helper | Out-Null
        Invoke-Compiler cl.exe ($cpp + '/LD','tests\mock.cpp','/Fo:build\mock.obj','/link',"/OUT:$mock\ViceHook.dll","/IMPLIB:$mock\mock.lib")
        Invoke-Compiler cl.exe ($cpp + 'tests\runner.cpp','/Fo:build\runner.obj',"/Fe:$mock\runner.exe")
        Invoke-Compiler $csc ($cs + '/define:FIXTURE','tests\Fixture.cs',"/out:$helper\6ReelsHost.exe")
        New-Item -ItemType Directory -Force "$mock\shadow" | Out-Null
        Copy-Item "$package\6Reels.asi" "$mock\shadow" -Force
        Copy-Item $core,$loader,'tests\fixture.html' $helper -Force
        $previousCase = $env:SIXREELS_CASE
        try {
            foreach ($case in 'normal','reject','close') {
                $env:SIXREELS_CASE = $case
                Write-Host "Testing offline Like ($case)"
                Set-Content "$helper\fixture.log" ''
                $setup = Start-Process -FilePath "$helper\6ReelsHost.exe" -WorkingDirectory $helper -WindowStyle Hidden -PassThru -Wait
                if ($setup.ExitCode) { throw 'Desktop setup fixture failed' }
                Push-Location $mock
                try { Invoke-Compiler '.\runner.exe' @() } finally { Pop-Location }
                $log = Get-Content "$helper\fixture.log"
                $expected = if ($case -eq 'reject') { 'rejected' } else { 'saved' }
                if (($log -match 'click').Count -ne 1 -or $log -notcontains 'click 0 count 1' -or
                    $log -notcontains $expected -or $log -notcontains 'audio 0 on' -or
                    $log -notcontains 'browser audible') {
                    throw "Unexpected Like or startup audio behavior ($case)"
                }
                if ($case -eq 'close' -and ($log -join ',') -notmatch 'click 0 count 1,.*browser muted,.*saved') {
                    throw 'Browser did not mute while finishing the Like'
                }
                if ($case -eq 'normal') {
                    if (Test-Path "$helper\test-profile\viewing.enabled") { throw 'Prompt did not revoke viewing' }
                    if ($log -notcontains 'prompt' -or $log -notcontains 'audio 0 off' -or $log -notcontains 'audio 1 on') {
                        throw 'Unexpected mute or prompt behavior'
                    }
                }
            }
        } finally { $env:SIXREELS_CASE = $previousCase }
        Write-Host 'PASS: offline WebView2, controls and phone simulation'
        & .\tests\launcher.ps1
    }
} finally { Pop-Location }
