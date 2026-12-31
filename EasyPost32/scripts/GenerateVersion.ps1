param([Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference = 'Stop'
$version = 'development'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = 'git'
    $info.Arguments = 'describe --tags --always'
    $info.WorkingDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = [Diagnostics.Process]::Start($info)
    try {
        $description = $process.StandardOutput.ReadToEnd().Trim()
        $process.StandardError.ReadToEnd() | Out-Null
        $process.WaitForExit()
        if ($process.ExitCode -eq 0 -and $description -match '^[A-Za-z0-9._+-]+$') { $version = $description }
    } finally { $process.Dispose() }
}
$text = "#pragma once`r`n#define EASYPOST32_BUILD_VERSION `"$version`"`r`n"
$path = [IO.Path]::GetFullPath($Output)
[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path)) | Out-Null
if (-not [IO.File]::Exists($path) -or [IO.File]::ReadAllText($path) -cne $text) {
    [IO.File]::WriteAllText($path, $text, [Text.Encoding]::ASCII)
}
