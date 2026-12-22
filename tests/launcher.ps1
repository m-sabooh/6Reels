$ErrorActionPreference = 'Stop'
if (!(Test-Path build\mods.rs)) {
    Invoke-WebRequest 'https://raw.githubusercontent.com/skuza-oss/vodka/v0.8.1/launcher/src-tauri/src/mods.rs' -OutFile build\mods.rs
}
if ((Get-FileHash build\mods.rs).Hash -ne 'DDB26088A8A7976EA603B44E9913FA8957844AD4AD73E7D32B84D504ECE66AE2') { throw 'Unexpected VODKA source' }
cargo build --locked --manifest-path tests/launcher/Cargo.toml --target-dir build/cargo
if ($LASTEXITCODE) { throw "Could not build launcher test" }
$mods = (New-Item -ItemType Directory -Force build\launcher-test\mods).FullName
$test = 'build\cargo\debug\launcher-check.exe'
$dummy = Join-Path $mods 'ViceHook.dll'
Set-Content -LiteralPath $dummy 'Test stub'
$original = (Get-FileHash $dummy).Hash
& .\dist\Install.ps1 -Mods $mods -UpdateViceHook
if ((Get-FileHash "$mods\6Reels\ViceHook-$original.bak").Hash -ne $original) { throw 'Missing backup' }
& $test disable
if ($LASTEXITCODE) { throw 'Launcher disable failed' }
& .\dist\Install.ps1 -Mods $mods
& $test enable
if ($LASTEXITCODE) { throw 'Launcher re-enable failed' }
