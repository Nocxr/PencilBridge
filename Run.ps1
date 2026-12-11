Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$paths = @(
    (Join-Path $PSScriptRoot "build\PencilBridge.exe"),
    (Join-Path $PSScriptRoot "build\Release\PencilBridge.exe")
)
$exe = $paths | Where-Object { Test-Path $_ } | Select-Object -First 1
if (!$exe) { throw "PencilBridge.exe not found. Run make or Build.ps1 first." }
$helper = Join-Path $PSScriptRoot "scripts\Project-Commands.ps1"
& $helper -Action Stop -Executable $exe
& $helper -Action Run -Executable $exe
