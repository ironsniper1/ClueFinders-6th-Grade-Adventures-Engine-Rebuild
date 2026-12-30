param($s,$p)
$exe=Get-ChildItem $env:CF6_GAME -Recurse -Filter $p | ?{$_.FullName -notmatch 'decompiled'}|select -First 1 -Expand FullName; $by=[IO.File]::ReadAllBytes($exe)
$pe=[BitConverter]::ToInt32($by,60); $ns=[BitConverter]::ToInt16($by,$pe+6); $os=[BitConverter]::ToInt16($by,$pe+20); $sec=for($i=0;$i -lt $ns;$i++){ $o=$pe+24+$os+40*$i; ,@([BitConverter]::ToInt32($by,$o+12),[BitConverter]::ToInt32($by,$o+16),[BitConverter]::ToInt32($by,$o+20)) }
function RdA($va){ $r=$va-0x400000; foreach($x in $sec){ if($r -ge $x[0] -and $r -lt $x[0]+$x[1]){ return [BitConverter]::ToUInt32($by,$r-$x[0]+$x[2]) } }; 0 }
$names=@{}; Get-Content "$s\names\$p.tsv"|%{$c=$_ -split "`t"; $names[$c[0]]=$c[1]}
$par=@{}; Get-Content "$s\names_cf6.txt"|%{$c=$_.Trim() -split ' +'; if($c[0] -ceq 'p'){$par[$c[1]]=$c[2]}}; if(Test-Path "$s\parents_$p.txt"){Get-Content "$s\parents_$p.txt"|%{$c=$_.Trim() -split ' +'; if($c.Count -gt 1){$par[$c[0]]=$c[1]}}}
function Get-Chain($k){ $r=@($k);$g=0; while($par[$k] -and $g++ -lt 20){$k=$par[$k];$r+=$k}; ,$r }
$own=@{}; $has=@{}; foreach($l in Get-Content "$s\types\$p.types.tsv"){ if($l -notmatch '^T\t'){continue}; $c=$l -split "`t"; $has[$c[2]]=1; for($i=0;$i -lt [int]$c[3];$i++){ $a='{0:x8}' -f (RdA ([Convert]::ToInt64($c[1],16)+4*$i)); if(!$own[$a]){$own[$a]=@()}; $own[$a]+="$($c[2])|$i" } }
$tab=@{}; foreach($a in $own.Keys){foreach($q in $own[$a]){$tab[($q -split '\|')[0]+'|'+($q -split '\|')[1]]=$a}}
foreach($a in $own.Keys|sort){ $n=$names[$a]; if(!$n -or $n -notmatch '::'){continue}; $k=($n -split '::')[0]; $cls=@($own[$a]|%{($_ -split '\|')[0]}|sort -Unique); $slots=@($own[$a]|%{($_ -split '\|')[1]}|sort -Unique); if($cls -contains $k){continue}
 $com=Get-Chain $cls[0]; foreach($c in $cls|select -Skip 1){$ch=Get-Chain $c; $com=@($com|?{$ch -contains $_})}; $lca=if($com){$com[0]}else{'(none)'}; if($lca -eq '(none)'){"$a $n  ?? $($cls -join ',') slots $($slots -join ',')";continue}
 if($k -ne $lca){ $rel=if((Get-Chain $lca) -contains $k){'too high'}else{'unrelated'}; "$a $n => $lca [$rel] base slot $($names[$tab["$k|$($slots[0])"]])  in $($cls -join ',') slot $($slots -join ',')" } }
