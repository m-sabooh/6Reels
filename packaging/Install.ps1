[CmdletBinding()]
param(
    [string]$Mods,
    [switch]$UpdateViceHook
)
$ErrorActionPreference = 'Stop'
if (!$Mods) {
    $Mods = (Read-Host 'Enter the full path to your VODKA mods folder').Trim().Trim('"')
    if (!$Mods -or ![IO.Path]::IsPathFullyQualified($Mods)) { throw 'Enter an absolute path to the mods folder.' }
    if ((Read-Host "Install into '$Mods'? Type YES to continue") -ne 'YES') { return }
}
if (!(Test-Path -LiteralPath $Mods -PathType Container)) { throw "Missing mods directory: $Mods" }
$Mods = (Resolve-Path -LiteralPath $Mods).ProviderPath
if (Get-Process -Name vodka,6ReelsHost -ErrorAction SilentlyContinue) { throw 'Close the game and 6Reels setup before installing.' }
function Get-ModPath([string]$Name) {
    $paths = @($Name, "$Name.disabled", "$Name.off" | ForEach-Object { Join-Path $Mods $_ } | Where-Object { Test-Path -LiteralPath $_ })
    if ($paths.Count -gt 1) { throw "Multiple copies of $Name. Resolve the launcher conflict first." }
    if ($paths.Count) { return $paths[0] }
    return Join-Path $Mods $Name
}
function Copy-ModFile([string]$Source, [string]$Destination) {
    if (Test-Path -LiteralPath $Destination) {
        $item = Get-Item -LiteralPath $Destination -Force
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Unexpected destination: $Destination"
        }
        if ((Get-FileHash -LiteralPath $Destination).Hash -eq (Get-FileHash -LiteralPath $Source).Hash) { return }
    }
    $temp = "$Destination.$([guid]::NewGuid()).tmp"
    try {
        [IO.File]::Copy($Source,$temp)
        # A scanner can briefly hold a new executable open on Windows.
        for ($attempt=0; ; $attempt++) {
            try {
                if ([IO.File]::Exists($Destination)) { [IO.File]::Replace($temp,$Destination,[NullString]::Value) }
                else { [IO.File]::Move($temp,$Destination) }
                break
            } catch [IO.IOException] {
                if ($attempt -ge 5 -or ![IO.File]::Exists($temp)) { throw "Cannot update $Destination. $($_.Exception.Message)" }
                Start-Sleep -Milliseconds (100 * ($attempt + 1))
            }
        }
    } finally { if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) } }
}
$entry = Get-ModPath '6Reels.asi'
$hook = Get-ModPath 'ViceHook.dll'
$target = Join-Path $Mods '6Reels'
if (Test-Path -LiteralPath $target) {
    $item = Get-Item -LiteralPath $target -Force
    if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Unexpected folder: $target" }
}
[IO.Directory]::CreateDirectory($target) | Out-Null
$newHook = Join-Path $PSScriptRoot 'ViceHook-0.28.1\ViceHook.dll'
$old = if (Test-Path -LiteralPath $hook) { (Get-FileHash -LiteralPath $hook).Hash }
if ($old -ne (Get-FileHash -LiteralPath $newHook).Hash) {
    if ($UpdateViceHook) {
        if ($old) {
            $backup = Join-Path $target "ViceHook-$old.bak"
            if (!(Test-Path -LiteralPath $backup)) { [IO.File]::Copy($hook,$backup) }
            if ((Get-FileHash -LiteralPath $backup).Hash -ne $old) { throw 'ViceHook backup verification failed.' }
            Write-Host "Saved original ViceHook to $backup"
        }
        Copy-ModFile $newHook $hook
    } else {
        Write-Warning 'Phone support targets ViceHook 0.28.1. The installer left your ViceHook unchanged.'
    }
}
foreach ($name in '6ReelsHost.exe','Microsoft.Web.WebView2.Core.dll','WebView2Loader.dll','LICENSE.txt','NOTICE.txt','ViceHook-LICENSE','ViceHook-NOTICE.md') {
    Copy-ModFile (Join-Path $PSScriptRoot "mods\6Reels\$name") (Join-Path $target $name)
}
Copy-ModFile (Join-Path $PSScriptRoot 'mods\6Reels.asi') $entry
Write-Host "Installed $entry"
Write-Host "Enable ViceHook and 6Reels in VODKA. For desktop sign-in open $target\6ReelsHost.exe"
