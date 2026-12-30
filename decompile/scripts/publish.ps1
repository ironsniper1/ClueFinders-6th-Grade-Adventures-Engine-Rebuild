param($s,$o)
$progs='CF6.EXE','PreAssess.exe','setup32.exe','CF6th.pls','pplug.pls','Setup.exe','Play.exe','TLCRUN32.exe','uninstall.exe'
function Q($v){'"'+($v -replace '"','""')+'"'}
foreach($p in $progs){
 $d="$o\code\$p"
 foreach($f in 'functions.csv','strings.txt'){Copy-Item -LiteralPath "$s\c4\$p\$f" -Destination "$d\$f" -Force}
 # Ghidra writes the plain number 1 as the address of a variable at 1
 $a=[IO.File]::ReadAllText("$s\c5\$p\all.c"); $a=[regex]::Replace($a,'(// ==== \w+  CRT::_CIpow_core [^\n]*\n)// DECOMPILE FAILED[^\n]*\n',{param($m)$m.Groups[1].Value+[IO.File]::ReadAllText("$s\pow_by_hand.txt")}); $a=[regex]::Replace($a,'(CRT::loadMaskedControlWord\([^)]*\)\s*\{\r?\n|CRT::loadMaskedControlWord\([^)]*\)\s*\n\{\r?\n)',{param($m)$m.Value+"  // Ghidra leaves out the important instruction here: FLDCW, which loads the maths chip's control word`n"}); [IO.File]::WriteAllText("$d\all.c",$a.Replace('&DAT_00000001','0x1').Replace('_DAT_0049c374','childWindowSignature').Replace('_DAT_004aecfc','chooseScriptFileInitialValue'))
 $r=New-Object System.Collections.Generic.List[string]; $r.Add('"address","name","confidence","evidence"'); foreach($l in [IO.File]::ReadAllLines("$s\names\$p.tsv")){$q=$l -split "`t";$r.Add((Q $q[0])+','+(Q $q[1])+','+(Q $q[2])+','+(Q $q[3]))}; [IO.File]::WriteAllLines("$d\names.csv",$r)
 $r=New-Object System.Collections.Generic.List[string]; $r.Add('"address","name","type","confidence","evidence"'); foreach($l in [IO.File]::ReadAllLines("$s\types\$p.globals.tsv")){$q=$l -split "`t";$r.Add((Q $q[0])+','+(Q $q[1])+','+(Q $q[2])+','+(Q $q[3])+','+(Q $q[4]))}; [IO.File]::WriteAllLines("$d\data.csv",$r)
 $h=New-Object System.Collections.Generic.List[string]; $v=@{}; $n=0; $ls=[IO.File]::ReadAllLines("$s\types\$p.types.tsv"); foreach($l in $ls){$q=$l -split "`t"; if($q[0] -eq 'V'){$v[$q[1]]=$q[2]}}
 $h.Add("// Object layouts worked out for $p. The names are reconstructed, not original."); $h.Add('// Offsets are in hex. Bytes that no known code touches are left out. "guess" marks an uncertain name.'); $open=$false; $nm=''
 foreach($l in $ls){$q=$l -split "`t"; if($q[0] -eq 'S'){ if($open){$h.Add('};')}; $nm=$q[1]; $h.Add('');$h.Add("struct $nm {  // size 0x$('{0:x}' -f [int]$q[2])");$open=$true;$n++}elseif($q[0] -eq 'M'){ $t=$q[2];$arr='';if($t -match '^(.*?)(\[\d+\])$'){$t=$matches[1];$arr=$matches[2]}; $g=if($q.Count -gt 4 -and $q[4]){'  guess'}else{''}; $h.Add("    $($t.Trim()) $($q[3])$arr;  // +0x$('{0:x}' -f [int]$q[1])$g")}}
 if($open){$h.Add('};')}; if($v.Count){$h.Add('');$h.Add('// Function tables: slot number and name'); foreach($k in ($v.Keys|Sort-Object)){$h.Add("// $k"); $i=0; $h.Add('//   '+(($v[$k] -split ' '|%{"$i $_";$i++}) -join ', '))}}
 # Windows, DirectDraw and Smacker records, shared by the two game programs
 if($p -in 'CF6.EXE','PreAssess.exe'){ $h.Add('');$h.Add('// Records that belong to Windows, DirectDraw and the Smacker library'); foreach($l in [IO.File]::ReadAllLines("$s\types\common.txt")){$q=$l -split "`t"
  if($q[0] -eq 'S'){ $h.Add('');$h.Add("struct $($q[1]) {  // size 0x$('{0:x}' -f [int]$q[2])"); foreach($m in $q[3] -split ';'){ if($m.Trim() -match '^(\d+) (.+?)(\[\d+\])? (\w+)$'){$h.Add("    $($matches[2]) $($matches[4])$($matches[3]);  // +0x$('{0:x}' -f [int]$matches[1])")}else{Write-Warning "unread member: $m"}}; $h.Add('};');$n++ }
  elseif($q[0] -eq 'I'){ $h.Add('');$h.Add("struct $($q[1]) { $($q[1])_vtable *vtable; };  // COM interface; slots:"); $i=0; $h.Add('//   '+((($q[2..($q.Count-1)] -join ' ') -split ' (?=\w+:)'|%{"$i $(($_ -split ':')[0])";$i++}) -join ', ')) } } }
 if($n -or $v.Count){[IO.File]::WriteAllLines("$d\structures.h",$h)}
 "$p structures=$n tables=$($v.Count)"
}
