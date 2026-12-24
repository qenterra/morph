param([Parameter(Mandatory)][string]$OutDir)
$ErrorActionPreference = 'Stop'
# Install/uninstall QA operates on a disposable standard Windows Actions VM, never on a developer's computer.
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or $env:RUNNER_OS -ne 'Windows') {
    throw 'Installer smoke test requires an ephemeral GitHub-hosted Windows runner'
}
$bin = Join-Path $env:CommonProgramFiles 'VST3/Morph.vst3'
$docs = Join-Path $env:ProgramFiles 'QenTerra/Morph'
$key = 'HKLM:/SOFTWARE/Microsoft/Windows/CurrentVersion/Uninstall/QenTerra.Morph.VST3.x64'
if ((Test-Path $bin) -or (Test-Path $docs) -or (Test-Path $key)) { throw 'Refusing to overwrite an existing installation' }
$exe = Join-Path $OutDir 'morph-1.0.0-windows-x64-setup.exe'
$shots = Join-Path $OutDir 'screenshots'
New-Item -ItemType Directory -Path $shots | Out-Null
python "$PSScriptRoot/verify-installer-icon.py" $exe "$OutDir/installer-art/qenterra.ico" "$shots/morph-windows-installer-icon.png"
if ($LASTEXITCODE -ne 0) { throw 'Embedded setup icon did not match the branded original' }
& "$PSScriptRoot/capture-setup.ps1" -Installer $exe -Output $shots
function Confirm-Installed {
    $stage = Join-Path $OutDir 'stage'
    foreach ($f in (Get-ChildItem $stage -File -Recurse -Force)) {
        $rel = [IO.Path]::GetRelativePath($stage,$f.FullName)
        if ($rel.StartsWith('Morph.vst3\')) { $file=Join-Path $bin $rel.Substring(11) } else { $file=Join-Path $docs $rel }
        if ((Get-FileHash -LiteralPath $f.FullName).Hash -ne (Get-FileHash -LiteralPath $file).Hash) { throw "Bad installed bytes: $rel" }
    }
    if (!(Test-Path $key) -or (Get-ItemProperty $key).DisplayVersion -ne '1.0.0') { throw 'Missing uninstall registration' }
}
Confirm-Installed
$sentinel = Join-Path $bin ('keep-' + [guid]::NewGuid().ToString() + '.txt')
New-Item -ItemType File -Path $sentinel | Out-Null
# Repair a removed shipped file and confirm the installer does not clobber foreign material.
Remove-Item -LiteralPath "$bin/Contents/Resources/moduleinfo.json"
$p = Start-Process $exe -ArgumentList '/S' -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "Reinstall failed: $($p.ExitCode)" }
Confirm-Installed
$p = Start-Process "$docs/Uninstall Morph.exe" -ArgumentList '/S' -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "Uninstall failed: $($p.ExitCode)" }
$until = [DateTime]::UtcNow.AddSeconds(25)
while ((Test-Path $key) -and [DateTime]::UtcNow -lt $until) { Start-Sleep -Milliseconds 250 }
if ((Test-Path $key) -or (Test-Path $docs) -or (Test-Path "$bin/Contents/x86_64-win/Morph.vst3") -or !(Test-Path $sentinel)) {
    throw 'Uninstall failed to remove its own files or removed an unrelated file'
}
Remove-Item -LiteralPath $sentinel
Write-Output 'Installed files all matched, reinstall restored the missing manifest, uninstall removed only owned files.'
