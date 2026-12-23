# Build, test and install in one step. Nothing is installed if a test fails.
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
New-Item -ItemType Directory -Force build | Out-Null
$log = Join-Path $PSScriptRoot 'build\last-build.log'
$result = Join-Path $PSScriptRoot 'build\last-install.txt'
function Finish([string]$message, [int]$code) {
    Set-Content -LiteralPath $result -Value $message
    Write-Host "`n$message" -ForegroundColor $(if ($code) {'Yellow'} else {'Green'})
    exit $code
}
if (Get-Process Warhammer3 -ErrorAction SilentlyContinue) {
    Finish 'Close Warhammer III, then run update.cmd again. Nothing was changed.' 1
}
# cmd merges both output streams, so a compiler warning cannot stop the script.
cmd.exe /d /c 'powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File build.ps1 2>&1' | Tee-Object -FilePath $log
if ($LASTEXITCODE) {Finish 'The build or a test failed. Nothing was installed. See build\last-build.log.' 1}
Remove-Item -LiteralPath $result -ErrorAction SilentlyContinue
$setup = Start-Process -FilePath (Join-Path $PSScriptRoot 'dist\WH3VR-Gaze-of-the-Gods-Setup.exe') -ArgumentList "--install `"$result`"" -Wait -PassThru
$message = if (Test-Path -LiteralPath $result) {Get-Content -Raw -LiteralPath $result} else {'Setup did not report a result.'}
Finish $message $setup.ExitCode
