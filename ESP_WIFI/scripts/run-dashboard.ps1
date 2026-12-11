# One-shot launcher for the SCI_EXBH booth dashboard, Windows PowerShell version.
# Uses .venv if present; falls back to `py` (Python launcher) otherwise.

$ErrorActionPreference = 'Stop'
Set-Location (Split-Path -Parent $PSScriptRoot)

if (Test-Path .\.venv\Scripts\python.exe) {
    $py = '.\.venv\Scripts\python.exe'
} else {
    $py = 'py'
    Write-Host "note: .venv not found; using py. Run flash-setup for a clean setup."
}

& $py dashboard.py --open-browser @args
