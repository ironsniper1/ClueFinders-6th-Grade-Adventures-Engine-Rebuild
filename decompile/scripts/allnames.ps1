param($s)
$e="$s\tool\bin\Release\net10.0\cf6tool.exe"
$all='CF6.EXE','PreAssess.exe','setup32.exe','CF6th.pls','pplug.pls','Setup.exe','Play.exe','TLCRUN32.exe','uninstall.exe'
& $e multi $s write|Out-Null; foreach($p in $all[0..1]){& $e refine $s $p|Out-Null}
Remove-Item "$s\carry_PreAssess.exe.txt" -ErrorAction SilentlyContinue; & $e fcarry $s CF6.EXE PreAssess.exe
foreach($p in $all[1..8]){& $e gcarry $s CF6.EXE $p}
& $e multi $s write|Out-Null; foreach($p in $all){& $e refine $s $p}
foreach($p in $all[0..1]){& $e flowapply $s $p}
