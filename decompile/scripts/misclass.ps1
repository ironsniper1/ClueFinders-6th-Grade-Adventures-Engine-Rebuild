param($s,$p,$maxSize=400)
$x=[IO.File]::ReadAllLines("$s\c4\$p\all.c")
$gt=@{};$gn=@{};[IO.File]::ReadAllLines("$s\types\$p.globals.tsv")|%{$q=$_ -split "`t";$gt[$q[1]]=$q[2];$gn[$q[0]]=$q[1]}
$ft=@{};foreach($l in [IO.File]::ReadAllLines("$s\types\$p.types.tsv")){$q=$l -split "`t";if($q.Count -ge 5){$ft[$q[1]+'.'+$q[3]]=$q[4]};if($q.Count -ge 4 -and $q[0] -eq 'F'){ $ft[$q[1]+'.'+$q[3]]=$q[-1]}}
$votes=@{};$size=@{};$addr=@{};$fn='';$cls='';$loc=@{};$body=@{}
$rxCall=[regex]'([\w:~]+)\s*\((?:\((\w+) \*\))?(&?)(\w+(?:->\w+)?|\w+::\w+\(\))(?=[,)])'
$rxAs=[regex]'^\s*(\w+) = (?:\(\w+ \*\))?(\w+(?:->\w+)?|\w+::\w+\(\));'
foreach($l in $x){
 if($l.StartsWith('// ==== ')){ $m=[regex]::Match($l,'^// ==== (\w+)  (\S+)  size=(\d+)'); $fn=$m.Groups[2].Value;$size[$fn]=[int]$m.Groups[3].Value;$addr[$fn]=$m.Groups[1].Value;$cls=$fn -replace '::[^:]+$','';if($cls -eq $fn){$cls=''};$loc=@{};continue}
 $m=$rxAs.Match($l); if($m.Success){$v=$m.Groups[1].Value;$e=$m.Groups[2].Value;$t='';if($e -eq 'this'){$t=$cls}elseif($e -match '::getMainWindow\(\)$'){$t='OMMainWindow'}elseif($gt[$e]){$t=$gt[$e]}elseif($e -match '^this->(.*)'){$t=$ft["$cls."+$matches[1]]}; if($loc.ContainsKey($v) -and $loc[$v] -ne $t){$loc[$v]=''}else{$loc[$v]=$t}}
 if($l.IndexOf('(') -lt 0){continue}
 foreach($m in $rxCall.Matches($l)){ $f=$m.Groups[1].Value; $e=$m.Groups[4].Value;$amp=$m.Groups[3].Value; $t=''; if($e -eq 'this' -and !$amp){$t=$cls}elseif($e -match '::getMainWindow\(\)$'){$t='OMMainWindow'}elseif($loc[$e] -and !$amp){$t=$loc[$e]}elseif($gt[$e]){$t=$gt[$e]}elseif($e -match '^this->(.*)'){$t=$ft["$cls."+$matches[1]]}
  if(!$t){continue}; if(!$amp -and $t -notmatch '\*' -and $e -ne 'this' -and !($e -match 'getMainWindow') -and $t -ne $cls -and $t -ne 'OMMainWindow'){continue}; $t=$t -replace '[ \*]',''; if($t -in 'int','void','short','char','byte','uint',''){continue}
  if(!$votes[$f]){$votes[$f]=@{}}; $votes[$f][$t]++ }
}
foreach($f in $votes.Keys){ if(!$size.ContainsKey($f) -or $size[$f] -gt $maxSize){continue}; $c=$f -replace '::[^:]+$',''; if($c -eq $f){$c=''}; $v=$votes[$f].GetEnumerator()|Sort-Object Value -Descending; $tot=($v|Measure-Object Value -Sum).Sum; if(@($v|?{$_.Key -eq $c}).Count){continue}; "$($addr[$f])`t$f`t$($size[$f])`t"+(($v|Select-Object -First 4|%{"$($_.Key)x$($_.Value)"}) -join ' ') }
