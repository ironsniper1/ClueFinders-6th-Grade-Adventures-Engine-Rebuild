param($s,[string]$only='')
# names variables, two programs at a time; every result is checked by the tool itself
$e="$s\tool\bin\Release\net10.0\cf6tool.exe"
$a=@('CF6.EXE'),@('PreAssess.exe'),@('setup32.exe','CF6th.pls','pplug.pls','TLCRUN32.exe'),@('uninstall.exe','Setup.exe','Play.exe')
if($only -eq 'game'){$a=$a[0..1]}elseif($only -eq 'other'){$a=$a[2..3]}
for($i=0;$i -lt $a.Count;$i+=2){$j=foreach($g in $a[$i..($i+1)]){Start-Job -ArgumentList $e,$s,($g -join '|') -ScriptBlock{param($e,$s,$g)foreach($q in $g.Split('|')){& $e vars "$s\c4\$q\all.c" "$s\c5\$q\all.c"; if($LASTEXITCODE){"FAILED $q"}}}};$j|Wait-Job -Timeout 150|Out-Null;if(@($j|?{$_.State -ne 'Completed'}).Count){"NOT FINISHED"};$j|Receive-Job}
