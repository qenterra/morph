param([Parameter(Mandatory)][string]$Plugin, [Parameter(Mandatory)][string]$OutDir,
      [string]$LegacyInstaller = "$env:RUNNER_TEMP/morph-preview/morph-1.0.0-windows-x64-setup.exe")
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
    $env:RUNNER_OS -ne 'Windows' -or ![Environment]::Is64BitProcess) {
    throw 'Install/uninstall smoke tests are restricted to a disposable Windows x64 hosted runner'
}
$binRoot = Join-Path $env:CommonProgramFiles 'VST3'
$userRoot = Join-Path $env:LOCALAPPDATA 'Programs/Common/VST3'
$bin = Join-Path $binRoot 'Morph 1.1.vst3'
$legacy = Join-Path $binRoot 'Morph.vst3'
$legacyExe = Join-Path $legacy 'Contents/x86_64-win/Morph.vst3'
$docsRoot = Join-Path $env:ProgramFiles 'QenTerra'
$docs = Join-Path $docsRoot 'Morph 1.1'
$registry = 'HKLM:/SOFTWARE/Microsoft/Windows/CurrentVersion/Uninstall'
$key = Join-Path $registry 'QenTerra.Morph.Instrument.VST3.x64'
$legacyKey = Join-Path $registry 'QenTerra.Morph.VST3.x64'
$setup = Join-Path $OutDir 'morph-1.1.0-windows-x64-setup.exe'
$previews = @((Join-Path $binRoot 'Morph Instrument.vst3'), (Join-Path $userRoot 'Morph Instrument.vst3'))
foreach ($p in (@($bin, $docs, $key, $legacyKey, $legacyExe, (Join-Path $docsRoot 'Morph')) + $previews)) {
    if (Test-Path -LiteralPath $p) { throw "Refusing to overwrite an existing installation: $p" }
}
function Run-Setup([string]$exe, [switch]$ExpectRefusal) {
    $result = Start-Process -FilePath $exe -ArgumentList '/S' -Wait -PassThru
    if ($ExpectRefusal -ne ($result.ExitCode -ne 0)) { throw "Unexpected setup exit code: $($result.ExitCode)" }
}
function Assert-Matches([string]$src, [string]$dst) {
    if ((Get-FileHash -LiteralPath $src).Hash -ne (Get-FileHash -LiteralPath $dst).Hash) {
        throw "Installed bytes do not match source: $dst"
    }
}
function Assert-Installed {
    $source = (Resolve-Path -LiteralPath $Plugin).Path
    foreach ($item in Get-ChildItem -LiteralPath $source -File -Recurse -Force) {
        $rel = [IO.Path]::GetRelativePath($source, $item.FullName)
        Assert-Matches $item.FullName (Join-Path $bin $rel)
    }
    $repo = (Get-Item "$PSScriptRoot/../../..").FullName
    Assert-Matches "$repo/LICENSE" "$docs/LICENSE"
    Assert-Matches "$PSScriptRoot/notices.md" "$docs/notices.md"
    Assert-Matches "$PSScriptRoot/../nsis-license.txt" "$docs/licenses/nsis.txt"
    foreach ($item in (Get-ChildItem -File "$repo/docs/licenses/*.txt")) {
        if ($item.Name -notin @('apple-audio-unit-sdk.txt', 'nsis.txt')) {
            Assert-Matches $item.FullName (Join-Path "$docs/licenses" $item.Name)
        }
    }
    $r = Get-ItemProperty -LiteralPath $key
    if ($r.DisplayVersion -ne '1.1.0' -or $r.InstallLocation -ne $bin -or
        $r.DisplayIcon -ne "$docs\Uninstall Morph.exe") { throw 'Incorrect instrument receipt' }
    python "$PSScriptRoot/../verify-installer-icon.py" "$docs/Uninstall Morph.exe" "$repo/packaging/assets/morph.ico" "$OutDir/uninstaller-icon.png"
    if ($LASTEXITCODE -ne 0) { throw 'Installed uninstaller icon differs from the product artwork' }
}
function Wait-ForRemoval([string]$receipt) {
    $deadline = [DateTime]::UtcNow.AddSeconds(25)
    while ((Test-Path -LiteralPath $receipt) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 250 }
    if (Test-Path -LiteralPath $receipt) { throw "Uninstaller left its receipt: $receipt" }
}

# Exercise real 1.0 and 1.1 installers side by side, rather than inventing a legacy receipt.
Run-Setup $LegacyInstaller
$legacyHash = (Get-FileHash -LiteralPath $legacyExe).Hash
$legacyUninstaller = Join-Path $docsRoot 'Morph/Uninstall Morph.exe'
$legacyUnHash = (Get-FileHash -LiteralPath $legacyUninstaller).Hash
function Assert-Legacy {
    if ((Get-FileHash -LiteralPath $legacyExe).Hash -ne $legacyHash -or
        (Get-FileHash -LiteralPath $legacyUninstaller).Hash -ne $legacyUnHash -or
        (Get-ItemProperty -LiteralPath $legacyKey).DisplayVersion -ne '1.0.0') { throw 'Original effect was changed' }
}

foreach ($preview in $previews) {
    [void][IO.Directory]::CreateDirectory($preview)
    $keep = Join-Path $preview 'retain-test.txt'
    [IO.File]::WriteAllText($keep, 'existing preview')
    Run-Setup $setup -ExpectRefusal
    if ([IO.File]::ReadAllText($keep) -ne 'existing preview' -or (Test-Path $bin) -or
        (Test-Path $docs) -or (Test-Path $key)) { throw 'Preview collision did not safely refuse installation' }
    Assert-Legacy
    [IO.File]::Delete($keep)
    [IO.Directory]::Delete($preview)
}
[void][IO.Directory]::CreateDirectory($bin)
Run-Setup $setup -ExpectRefusal
if (!(Test-Path $bin) -or (Test-Path $key)) { throw 'Unowned destination was modified' }
[IO.Directory]::Delete($bin)

Run-Setup $setup
Assert-Installed
Assert-Legacy
$sentinel = Join-Path $bin 'retain-test.txt'
[IO.File]::WriteAllText($sentinel, 'not owned by installer')
[IO.File]::Delete((Join-Path $bin 'Contents/Resources/moduleinfo.json'))
Run-Setup $setup
Assert-Installed
Assert-Legacy
Run-Setup "$docs/Uninstall Morph.exe"
Wait-ForRemoval $key
if ((Test-Path "$bin/Contents") -or (Test-Path $docs) -or [IO.File]::ReadAllText($sentinel) -ne 'not owned by installer') {
    throw 'Instrument uninstall left owned artifacts or deleted unrelated data'
}
Assert-Legacy
[IO.File]::Delete($sentinel)
[IO.Directory]::Delete($bin)
Run-Setup $legacyUninstaller
Wait-ForRemoval $legacyKey
Write-Output 'Verified installed bytes, both setup icons, compatibility refusals, repair, coexistence and scoped uninstall.'
