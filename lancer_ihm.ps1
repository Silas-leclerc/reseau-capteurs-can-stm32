param([switch]$Demo)
$taskRoot = $PSScriptRoot
$taskPython = Join-Path $taskRoot '.venv/Scripts/python.exe'
if (-not (Test-Path -LiteralPath $taskPython)) { throw 'Créer .venv et installer ihm/requirements.txt selon README.md.' }
if ($Demo) { & $taskPython (Join-Path $taskRoot 'ihm/app.py') --demo }
else { & $taskPython (Join-Path $taskRoot 'ihm/app.py') }
