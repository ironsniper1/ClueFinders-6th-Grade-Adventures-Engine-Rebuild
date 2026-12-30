param($s,$p,$write)
$src=[IO.File]::ReadAllText("$s\c3\$p\all.c"); $nm=@{};$cf=@{};[IO.File]::ReadAllLines("$s\names\$p.tsv")|%{$c=$_ -split "`t";$nm[$c[0]]=$c[1];$cf[$c[0]]=[int]$c[2]}
$at=@{};$pos=@{}; $h=[regex]::Matches($src,'(?m)^// ==== ([0-9a-f]{8})\s+(\S+)'); for($i=0;$i -lt $h.Count;$i++){$at[$h[$i].Groups[2].Value]=$h[$i].Groups[1].Value;$e=if($i+1 -lt $h.Count){$h[$i+1].Index}else{$src.Length};$pos[$h[$i].Groups[1].Value]=@($h[$i].Index,$e)}
$out=@()
foreach($m in $h){ $a=$m.Groups[1].Value; $b=$src.Substring($pos[$a][0],$pos[$a][1]-$pos[$a][0]); if(-not $b.Contains('registerProperty(') ){continue}; $cls=($nm[$a] -split '::')[0]; $oldc=($m.Groups[2].Value -replace '::[^:]+$',''); $var=@{}
 foreach($q in [regex]::Matches($b,'(\w+) = (?:\([^()]*\)\s*)?[\w:]+\s*\(\s*\w+,\s*(?:\([^()]*\)\s*)?(?:\w+,\s*)?([\w:~]+)(?:,\s*0)?\);|registerProperty\s*\(\s*(?:\([^()]*\)\s*)?\w+,\s*(?:\([^()]*\)\s*)?(?:PTR_)?s_(\w+?)_00[0-9a-f]{6},\s*(?:\([^()]*\)\s*)?(\w+),\s*(?:\([^()]*\)\s*)?(\w+)\)')){
  if($q.Groups[1].Success){$var[$q.Groups[1].Value]=$q.Groups[2].Value;continue}
  $pn=$q.Groups[3].Value; foreach($r in @('set',4),@('get',5)){$fn=$var[$q.Groups[$r[1]].Value]; if(-not $fn){continue}; $fa=$at["${oldc}::$fn"]; if(-not $fa){$fa=$at[$fn]}; if(-not $fa){continue}; $fb=$src.Substring($pos[$fa][0],$pos[$fa][1]-$pos[$fa][0]); $o=@([regex]::Matches($fb,'(?:param_1|this) \+ (0x[0-9a-f]+|\d+)\)')|%{$_.Groups[1].Value}|Sort-Object -Unique); $out+=[pscustomobject]@{A=$fa;C=$cls;P=$pn;R=$r[0];O=$(if($o.Count -eq 1){$o[0]}else{''});N=$nm[$fa];F=$cf[$fa]}}}}
$out
