param([Parameter(Mandatory)][string]$OutDir)
$ErrorActionPreference = 'Stop'
$root = (Get-Item "$PSScriptRoot/../..").FullName
$stage = Join-Path $OutDir 'stage'
$makensis = Join-Path ${env:ProgramFiles(x86)} 'NSIS/makensis.exe'
$version = (& $makensis /VERSION | Out-String).Trim()
if ($version -notmatch '^v?3\.10(?:\s|$)') { throw "Expected runner-image NSIS 3.10, found $version" }
[ordered]@{
    name = 'NSIS'; version = $version
    source = 'https://github.com/nsis-dev/nsis/tree/dcc3cbce29f380c1883cbae7b2fb78b78132ee3c'
    origin = 'Preinstalled GitHub-hosted windows-2022 runner image'
    sha256 = (Get-FileHash -LiteralPath $makensis).Hash.ToLowerInvariant()
} | ConvertTo-Json | Set-Content -Encoding utf8 "$OutDir/logs/installer-builder.json"
& "$PSScriptRoot/make-art.ps1" -Root $root -Output "$OutDir/installer-art"

# Generate only fixed, named per-file install/remove instructions. No recursive uninstaller.
$install = @()
$remove = @()
$directories = [Collections.Generic.HashSet[string]]::new()
foreach ($item in (Get-ChildItem -LiteralPath $stage -Recurse -File -Force | Sort-Object FullName)) {
    $relative = [IO.Path]::GetRelativePath($stage,$item.FullName).Replace('/','\')
    if ($relative -notmatch '^[A-Za-z0-9._ \\-]+$' -or $relative -match '(^|\\)\.\.(\\|$)' -or $item.FullName -match '["$]') {
        throw 'Unexpected filename in staged package'
    }
    if ($relative -like 'Morph.vst3\*') {
        $base = '$COMMONFILES64\VST3'
    } else {
        $base = '$PROGRAMFILES64\QenTerra\Morph'
    }
    $dir = [IO.Path]::GetDirectoryName($relative)
    $dest = if ($dir) { "$base\$dir" } else { $base }
    $install += 'SetOutPath "' + $dest + '"'
    $install += 'File "' + $item.FullName + '"'
    $remove += 'Delete "' + $base + '\' + $relative + '"'
    while ($dir) {
        [void]$directories.Add("$base\$dir")
        $dir = [IO.Path]::GetDirectoryName($dir)
    }
}
foreach ($d in ($directories | Sort-Object Length -Descending)) { $remove += 'RMDir "' + $d + '"' }
$install | Set-Content -Encoding utf8BOM "$OutDir/install-files.nsh"
$remove | Set-Content -Encoding utf8BOM "$OutDir/uninstall-files.nsh"
& $makensis /V3 "/DOUTPUT=$OutDir" "$PSScriptRoot/morph.nsi"
if ($LASTEXITCODE -ne 0) { throw "makensis failed ($LASTEXITCODE)" }
