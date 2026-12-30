param($s)
function Cn($x,$r){[regex]::Matches($x,$r).Count}
foreach($k in 'A','B','C'){Select-String -Path "$s\tlog_$k.txt" -Pattern 'NAMED|TYPED|EXPORTED|SCRIPT ERROR|FIELD |GLOBAL |SIGNATURE '|Select-Object -First 12|%{$_.Line.Substring(0,[Math]::Min(190,$_.Line.Length))}}
foreach($p in 'CF6.EXE','PreAssess.exe','setup32.exe','CF6th.pls','pplug.pls','Setup.exe','Play.exe','TLCRUN32.exe','uninstall.exe'){ $x=[IO.File]::ReadAllText("$s\c4\$p\all.c"); $a=[regex]::Matches($x,'\bDAT_([0-9a-f]{8})')
 $f=Cn $x 'field_0x'; $o=Cn $x '\w+ \+ 0x[0-9a-f]+\)'; $v=Cn $x '\(\*\*\(code \*\*'; $u=Cn $x '\bFUN_'
 "$p DAT_=$($a.Count) field_0x=$f rawoff=$o rawslots=$v FUN_=$u :: "+(($a|Group-Object Value|Sort-Object Count -Descending|Select-Object -First 22|%{"$($_.Name.Substring(4)) $($_.Count)"}) -join ', ')
 if($p -in 'CF6.EXE','PreAssess.exe'){ $cls='';$cnt=@{};foreach($l in $x.Split("`n")){ if($l.StartsWith('// ==== ')){$cls=($l -split '\s+')[3] -replace '::[^:]+$','';continue}; if($l.Contains('field_0x')){foreach($m in [regex]::Matches($l,'(\w+)(?:->|\.)field_0x(\w+)')){$w=if($m.Groups[1].Value -eq 'this'){$cls}else{'~'+$m.Groups[1].Value}; $cnt["$w $($m.Groups[2].Value)"]++}}}; ($cnt.GetEnumerator()|Sort-Object Value -Descending|Select-Object -First 60|%{"$($_.Key)x$($_.Value)"}) -join '; '}}
