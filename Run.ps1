Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$paths = @("build\PencilBridge.exe", "build\Release\PencilBridge.exe", "build\Debug\PencilBridge.exe")
$exe = $paths | Where-Object { Test-Path -LiteralPath (Join-Path $PSScriptRoot $_) } | Select-Object -First 1
if (!$exe) { throw "PencilBridge.exe not found. Run make or Build.ps1 first." }
$helper = Join-Path $PSScriptRoot "scripts\Project-Commands.ps1"
& $helper -Action Stop -Executable $exe -ExtraExecutables ($paths -join ';')
& $helper -Action Run -Executable $exe
