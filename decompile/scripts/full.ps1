param($s)
$e="$s\tool\bin\Release\net10.0\cf6tool.exe"
& "$s\allnames.ps1" $s > "$s\allnames.log"; Get-Content "$s\allnames.log"|Select-String 'not found [1-9]|rror'|%{$_.Line}
& powershell -NoProfile -ExecutionPolicy Bypass -File "$s\round.ps1" $s 'ApplyCalls.java'; if($LASTEXITCODE){exit 1}
"== local variables"; $j=foreach($p in 'CF6.EXE','PreAssess.exe'){Start-Job -ArgumentList $e,$s,$p -ScriptBlock{param($e,$s,$p)& $e flowscan $s $p}}; $j|Wait-Job -Timeout 100|Receive-Job
& powershell -NoProfile -ExecutionPolicy Bypass -File "$s\round.ps1" $s "ApplyLocals.java|$s;ApplyCalls.java" -keep; if($LASTEXITCODE){exit 1}
"== local variables, second pass"; $j=foreach($p in 'CF6.EXE','PreAssess.exe'){Start-Job -ArgumentList $e,$s,$p -ScriptBlock{param($e,$s,$p)& $e flowscan $s $p 2}}; $j|Wait-Job -Timeout 100|Receive-Job
& powershell -NoProfile -ExecutionPolicy Bypass -File "$s\round.ps1" $s "ApplyLocals.java|$s;ApplyCalls.java" -keep; if($LASTEXITCODE){exit 1}
exit 0