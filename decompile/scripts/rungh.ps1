param($s,$scripts,$tag,[string[]]$sets=@('A','B','C'))
$js=foreach($k in $sets){Start-Job -ArgumentList $s,$k,$scripts,$tag -ScriptBlock{param($s,$k,$scripts,$tag)$d="$s\gs_$k"
$env:Path="$env:JAVA_HOME\bin;$env:Path"
$env:_JAVA_OPTIONS="-Dapplication.settingsdir=$d\set -Dapplication.cachedir=$d\cache -Dapplication.tempdir=$d\tmp"
$a=@("$d\proj","p_$k",'-process','-noanalysis','-scriptPath',"$d\scr");foreach($x in $scripts){$a+='-postScript';$a+=$x.Split("|")}
& "$env:GHIDRA_HOME\support\analyzeHeadless.bat" @a *> "$s\${tag}_$k.txt";"$k exit $LASTEXITCODE"}}
$js|Wait-Job -Timeout 560|Receive-Job