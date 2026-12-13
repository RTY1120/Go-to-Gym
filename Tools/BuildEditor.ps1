# Run with the editor closed. UE 5.8 can pass non-ASCII project paths to MSVC
# in a response file that MSVC decodes using the Windows system code page.
param(
    [string]$Engine = "$env:ProgramFiles\Epic Games\UE_5.8\Engine",
    [string]$Cache = $env:TEMP
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$build = Join-Path $Engine 'Build\BatchFiles\Build.bat'
if (-not (Test-Path -LiteralPath $build)) { throw "Unreal build tools not found at $build" }

$root = $project
if ($project -match '[^\x00-\x7f]') {
    $Cache = [IO.Path]::GetFullPath($Cache)
    if ($Cache -match '[^\x00-\x7f]') { throw 'Use -Cache with a writable ASCII path.' }

    # Separate caches when files are added, renamed or removed so an obsolete
    # translation unit cannot be picked up by UnrealBuildTool.
    $files = @(Get-Item -LiteralPath "$project\GetToGym.uproject")
    $files += Get-ChildItem -LiteralPath "$project\Source","$project\Config" -File -Recurse
    $key = ($files.FullName | Sort-Object) -join "`n"
    $hash = [Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($key))
    $root = Join-Path $Cache ('GetToGym-' + [BitConverter]::ToString($hash, 0, 8).Replace('-', ''))
    foreach ($file in $files) {
        $dest = Join-Path $root $file.FullName.Substring($project.Length + 1)
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $dest))
        if (!(Test-Path -LiteralPath $dest) -or (Get-FileHash -LiteralPath $dest).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {
            Copy-Item -LiteralPath $file.FullName -Destination $dest
        }
    }
}

& $build GetToGymEditor Win64 Development "-Project=$root\GetToGym.uproject" -WaitMutex -NoHotReloadFromIDE -NoLiveCoding
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }
if ($root -ne $project) {
    $output = [IO.Directory]::CreateDirectory("$project\Binaries\Win64")
    foreach ($name in 'UnrealEditor-GetToGym.dll','UnrealEditor-GetToGym.pdb','UnrealEditor.modules','GetToGymEditor.target') {
        Copy-Item -LiteralPath "$root\Binaries\Win64\$name" -Destination $output.FullName
    }
}
