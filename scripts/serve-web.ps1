$script = Join-Path $PSScriptRoot "serve-web.py"
Write-Host "打开 http://127.0.0.1:8765/web/"
python $script
