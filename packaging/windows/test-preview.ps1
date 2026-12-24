param([Parameter(Mandatory)][string]$Plugin,
      [Parameter(Mandatory)][string]$Validator,
      [Parameter(Mandatory)][string]$OutDir)
$ErrorActionPreference = 'Stop'
$root = (Get-Item "$PSScriptRoot/../..").FullName
$stage = Join-Path $OutDir 'stage'
$unpack = Join-Path $OutDir 'unpacked'
$logs = Join-Path $OutDir 'logs'
foreach ($path in @($stage, $unpack, $logs)) { New-Item -ItemType Directory -Path $path -ErrorAction Stop | Out-Null }
Copy-Item $Plugin "$stage/Morph.vst3" -Recurse
Copy-Item "$root/LICENSE" -Destination $stage
Copy-Item "$PSScriptRoot/distribution-notices.md" "$stage/THIRD_PARTY_NOTICES.md"
New-Item -ItemType Directory "$stage/docs" | Out-Null
Copy-Item "$root/docs/licenses" "$stage/docs/licenses" -Recurse
Copy-Item "$PSScriptRoot/nsis-license.txt" "$stage/docs/licenses/nsis.txt"
$commit = git rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot determine source revision' }
@"
Morph 1.0.0: VST3 for Windows x64
Extract the complete Morph.vst3 folder into C:\Program Files\Common Files\VST3.
This binary is unsigned. Automated Windows validation does not replace a hands-on DAW test.
Project source for this exact binary: https://github.com/qenterra/morph/tree/$commit
Matching offline source: morph-1.0.0-windows-x64-source.tar.gz (provided alongside this package).
See LICENSE, THIRD_PARTY_NOTICES.md and docs/licenses/ for distribution terms.
"@ | Set-Content -Encoding utf8 "$stage/readme.txt"
$archive = Join-Path $OutDir 'morph-1.0.0-windows-x64.zip'
# tar preserves the whole bundle, including the hidden desktop.ini when JUCE creates it.
tar -a -cf $archive -C $stage .
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
tar -xf $archive -C $unpack
if ($LASTEXITCODE -ne 0) { throw 'Round-trip extraction failed' }
$bundle = Join-Path $unpack 'Morph.vst3'
$bin = Join-Path $bundle 'Contents/x86_64-win/Morph.vst3'
$info = Join-Path $bundle 'Contents/Resources/moduleinfo.json'
if (!(Test-Path $info -PathType Leaf)) { throw 'Missing VST3 class manifest' }
$bytes = [IO.File]::ReadAllBytes($bin)
$offset = [BitConverter]::ToInt32($bytes, 0x3c)
if ([BitConverter]::ToUInt32($bytes,$offset) -ne 0x4550 -or [BitConverter]::ToUInt16($bytes,$offset+4) -ne 0x8664) { throw 'Not an AMD64 PE binary' }
# Verify no separately installed MSVC runtime is required by the released DLL.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$tool = (& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC/Tools/MSVC/**/bin/Hostx64/x64/dumpbin.exe' | Select-Object -First 1)
if (!$tool) { throw 'MSVC dependency inspector unavailable' }
$deps = & $tool /NOLOGO /DEPENDENTS $bin
if ($LASTEXITCODE -ne 0 -or ($deps -match '(?i)(VCRUNTIME|MSVCP|ucrtbased)[^ ]*\.dll')) { throw 'Unexpected external VC runtime dependency' }
$deps | Set-Content -Encoding utf8 "$logs/windows-imports.txt"
$orig = @(Get-ChildItem -LiteralPath $stage -File -Recurse -Force)
$copy = @(Get-ChildItem -LiteralPath $unpack -File -Recurse -Force)
if ($orig.Count -ne $copy.Count) { throw 'Archive file count mismatch' }
foreach ($f in $orig) {
    $relative = [IO.Path]::GetRelativePath($stage,$f.FullName)
    if ((Get-FileHash -LiteralPath $f.FullName).Hash -ne (Get-FileHash -LiteralPath (Join-Path $unpack $relative)).Hash) { throw "Archive mismatch: $relative" }
}
$p = Start-Process -FilePath $Validator -ArgumentList @('--strictness-level','10','--output-dir',"`"$logs`"",'--validate',"`"$bundle`"") -PassThru -Wait -NoNewWindow
if ($p.ExitCode -ne 0) { Get-ChildItem $logs -File | Get-Content -Tail 30; throw "pluginval failed: $($p.ExitCode)" }
$checks = @(Get-ChildItem $logs -File | Where-Object Name -ne 'windows-imports.txt')
if (!$checks.Count) { throw 'No validator log; refusing to publish an unchecked binary' }
$checks | Get-Content -Tail 12
$sha = (Get-FileHash $archive).Hash.ToLowerInvariant()
"$sha  $(Split-Path $archive -Leaf)" | Tee-Object "$OutDir/sha256sums.txt"
