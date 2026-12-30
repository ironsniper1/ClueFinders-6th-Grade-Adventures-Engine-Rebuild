param($s,[string]$extra='',[switch]$keep)
# one round for the two game programs, side by side: names, types, clean project copies, Ghidra, export
$sw=[Diagnostics.Stopwatch]::StartNew(); $began=Get-Date; $e="$s\tool\bin\Release\net10.0\cf6tool.exe"
if(!$keep){ foreach($p in 'CF6.EXE','PreAssess.exe'){& $e refine $s $p|Select-String 'classes'|%{$_.Line}}; foreach($p in 'CF6.EXE','PreAssess.exe'){& $e flowapply $s $p}
 foreach($k in 'A','B'){robocopy "$s\projbak_$k" "$s\gs_$k\proj" /MIR /NFL /NDL /NJH /NJS /NP|Out-Null} }
"prepared $([int]$sw.Elapsed.TotalSeconds)s"
$js=foreach($x in @('A','CF6.EXE'),@('B','PreAssess.exe')){Start-Job -ArgumentList $s,$x[0],$x[1],$extra,$keep.IsPresent -ScriptBlock{param($s,$k,$prog,$extra,$keep)$d="$s\gs_$k"
$env:Path="$env:JAVA_HOME\bin;$env:Path"
$env:_JAVA_OPTIONS="-Dapplication.settingsdir=$d\set -Dapplication.cachedir=$d\cache -Dapplication.tempdir=$d\tmp"
$a=@("$d\proj","p_$k",'-process',$prog,'-noanalysis','-scriptPath',"$d\scr"); if(!$keep){$a+='-postScript','ApplyNames.java',"$s\names",'-postScript','ApplyTypes.java',"$s\types"}; foreach($one in $extra.Split(';')){if($one){$a+='-postScript';$a+=$one.Split('|')}}; $a+='-postScript','ExportC.java',"$s\c4"
& "$env:GHIDRA_HOME\support\analyzeHeadless.bat" @a *> "$s\tlog_$k.txt";"$prog exit $LASTEXITCODE"}}
$js|Wait-Job -Timeout 560|Receive-Job; "ghidra done $([int]$sw.Elapsed.TotalSeconds)s"
foreach($p in 'CF6.EXE','PreAssess.exe'){if((Get-Item "$s\c4\$p\all.c").LastWriteTime -lt $began){"STOPPED: $p was not exported"; exit 1}}
if(!$keep){foreach($k in 'A','B'){Select-String "$s\tlog_$k.txt" -Pattern 'PURGE'|%{$_.Line -replace '^.*PURGE ',''}|Out-File "$s\purge_$k.txt" -Encoding ascii}}
Select-String -Path "$s\tlog_A.txt","$s\tlog_B.txt" -Pattern 'NAMED|TYPED|CALLS|CALL |LOCALS|EXPORTED|SCRIPT ERROR|FIELD |GLOBAL |SIGNATURE |error:|Exception'|Select-Object -First 24|%{$_.Line.Substring(0,[Math]::Min(210,$_.Line.Length))}
foreach($p in 'CF6.EXE','PreAssess.exe'){& $e metric "$s\c4\$p\all.c"}
"total $([int]$sw.Elapsed.TotalSeconds)s"; exit 0
