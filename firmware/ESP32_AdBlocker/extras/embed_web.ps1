# Rebuild embedded web pages using the deterministic Python generator.
$generator = Join-Path $PSScriptRoot 'embed_web.py'
if (Get-Command py -ErrorAction SilentlyContinue) { & py -3 $generator }
else { & python $generator }
exit $LASTEXITCODE
