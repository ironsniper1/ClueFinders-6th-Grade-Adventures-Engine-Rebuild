using System.Text;using System.Text.Json;using System.Text.RegularExpressions;
public class Fn{public string A,N,Src,H,Ops,Thunk;public int Size,Ni,Np;public string[] Calls,Strs,Imps,Data;public string C="";public string Name,Why;public int Conf;public static readonly Regex Bogus=new(@"CAsync|DatasetFilter|CDockingPanes|CDlgControl|^CRect::|^MoveToXY|DName|Concurrency|ATL::|CMFC|_Iterator|CTempBuffer|COle|Scheduler|CStatusBar|CComVariant|UMS|_Container|CWnd|Mfc|Afx|HashMap|Platform::|^CAnim|^CD2D|^CTask|^CSimple");public bool Lib,Hi;public bool Un=>N.StartsWith("FUN_")||(!Lib&&Src!="IMPORTED"&&string.IsNullOrEmpty(Thunk)&&string.CompareOrdinal(A,"0047b000")<0)||(Hi&&Src!="IMPORTED"&&string.IsNullOrEmpty(Thunk)&&string.CompareOrdinal(A,"00489000")<0);}
public partial class Namer{
 public Dictionary<string,Fn> F=new();public List<(string start,string[] refs,string[] fns)> Tabs=new();public byte[] B;public Dictionary<string,string> VtClass=new();public Dictionary<string,List<string>> Callers=new();
 public string Dir,Prog;public uint IB=0x400000;
 public Dictionary<string,List<string>> VtWrites=new();
 static readonly Regex Hd=new(@"^// ==== ([0-9a-f]{8})",RegexOptions.Multiline);
 public void Load(string facts,string cdir,string bin,string prog){Prog=prog;
  foreach(var l in File.ReadLines(Path.Combine(facts,prog+".facts.jsonl"))){var j=JsonDocument.Parse(l).RootElement;string[] S(string k)=>j.GetProperty(k).EnumerateArray().Select(x=>x.GetString()).ToArray();
   var f=new Fn{Hi=prog=="PreAssess.exe",Lib=!(prog is "CF6.EXE" or "PreAssess.exe"),A=j.GetProperty("a").GetString(),N=j.GetProperty("n").GetString(),Src=j.GetProperty("src").GetString(),H=j.GetProperty("h").GetString(),Ops=j.GetProperty("ops").GetString(),Thunk=j.GetProperty("thunk").GetString(),Size=j.GetProperty("size").GetInt32(),Ni=j.GetProperty("ni").GetInt32(),Np=j.GetProperty("np").GetInt32(),Calls=S("calls"),Strs=S("strs"),Imps=S("imps"),Data=S("data")};F[f.A]=f;}
  foreach(var l in File.ReadLines(Path.Combine(facts,prog+".tables.txt"))){var p=l.Split('|');if(p.Length<3)continue;Tabs.Add((p[0],p[1].Trim().Split(' ',StringSplitOptions.RemoveEmptyEntries),p[2].Trim().Split(' ',StringSplitOptions.RemoveEmptyEntries)));}
  var t=File.ReadAllText(Path.Combine(cdir,prog,"all.c"));var ms=Hd.Matches(t);for(int i=0;i<ms.Count;i++){int s=ms[i].Index,e=i+1<ms.Count?ms[i+1].Index:t.Length;if(F.TryGetValue(ms[i].Groups[1].Value,out var f))f.C=t[s..e];}
  foreach(var f in F.Values)foreach(var c in f.Calls){if(!Callers.TryGetValue(c,out var l))Callers[c]=l=new();l.Add(f.A);}
  B=File.ReadAllBytes(bin);
  foreach(var f in F.Values)VtWrites[f.A]=Regex.Matches(f.C,@"= &(?:PTR_)?(?:\w+_)?([0-9a-f]{8});").Select(m=>m.Groups[1].Value).Where(a=>Tab(a)!=null).ToList();}
 Dictionary<string,(string,string[],string[])?> tabIx;
 public (string start,string[] refs,string[] fns)? Tab(string a){tabIx??=Tabs.GroupBy(x=>x.start).ToDictionary(g=>g.Key,g=>((string,string[],string[])?)g.First());return tabIx.TryGetValue(a,out var v)?v:null;}
 int Raw(uint va){int pe=BitConverter.ToInt32(B,60),n=BitConverter.ToUInt16(B,pe+6),o=pe+24+BitConverter.ToUInt16(B,pe+20);uint rva=va-IB;for(int i=0;i<n;i++){int s=o+40*i;uint v=BitConverter.ToUInt32(B,s+12),r=BitConverter.ToUInt32(B,s+20),z=BitConverter.ToUInt32(B,s+16);if(rva>=v&&rva<v+z)return (int)(rva-v+r);}return -1;}
 public string Str(uint va){int p=Raw(va);if(p<0)return null;var s=new StringBuilder();while(p<B.Length&&B[p]>=32&&B[p]<127&&s.Length<60)s.Append((char)B[p++]);return s.Length>0&&p<B.Length&&B[p]==0?s.ToString():null;}
 public string Sym(string s){var m=Regex.Match(s,@"([0-9a-f]{8})\s*$");if(!m.Success)return null;uint a=Convert.ToUInt32(m.Groups[1].Value,16);if(s.Contains("PTR_")){int p=Raw(a);if(p<0)return null;return Str(BitConverter.ToUInt32(B,p));}var x=Str(a);return x;}
 public void Set(string a,string name,int conf,string why){if(!F.TryGetValue(a,out var f)||!f.Un)return;if(f.Name!=null&&f.Conf>=conf)return;f.Name=name;f.Conf=conf;f.Why=why;}
 static string Cap(string s)=>s.Length==0?s:char.ToUpper(s[0])+s[1..];public static string Id(string s)=>Regex.Replace(s,@"[^A-Za-z0-9_]","_");
 // roles of helper functions, given by address
 public string RegClass,RegProp,RegVerb,RegSignal,Delete,NewOp="operator_new";
 public Dictionary<string,string> FactoryOf=new();public Dictionary<string,string> RegistrarClass=new();
 public void Auto(){
  // class registration
  foreach(var f in F.Values.Where(f=>f.C.Contains("FUN_"+RegClass+"(")&&f.A!=RegClass)){foreach(Match m in Regex.Matches(f.C,"FUN_"+RegClass+@"\(\s*[^,]+,\s*([^,]+),\s*(?:&)?(?:FUN_|LAB_|\(\w+ \*\))?([0-9a-fx]+)\)")){var cls=Sym(m.Groups[1].Value);if(cls==null)continue;var fa=m.Groups[2].Value.Replace("0x","").PadLeft(8,'0');cls=Id(cls);FactoryOf[fa]=cls;Set(f.A,$"{cls}::registerClass",95,"registers this class name with the script engine");Set(fa,$"{cls}::createFromScript",95,"factory registered for this class name");
    foreach(var c in Callers.GetValueOrDefault(f.A)??new())if(F[c].Size<=20)Set(c,$"{cls}::staticInit_registerClass",90,"start-up stub that calls registerClass");}}
  // constructor through factory
  foreach(var (fa,cls) in FactoryOf){if(!F.TryGetValue(fa,out var f))continue;foreach(var c in f.Calls){if(VtWrites.TryGetValue(c,out var w)&&w.Count>0&&F[c].Un){VtClass.TryAdd(w[^1],cls);Set(c,$"{cls}::{cls}",92,"constructor called by the class factory");}}
   if(VtWrites[fa].Count>0)VtClass.TryAdd(VtWrites[fa][^1],cls);}
 }
 public void Vt(){
  // name constructors and destructors for known vtables
  foreach(var f in F.Values.Where(f=>f.Un&&f.Name==null&&VtWrites[f.A].Count>0)){var w=VtWrites[f.A];if(!VtClass.TryGetValue(w[^1],out var cls)&&!VtClass.TryGetValue(w[0],out cls))continue;
   bool ctor=f.C.Contains("return this;")||Regex.IsMatch(f.C,@"return param_1;")||w.Count>1&&VtClass.TryGetValue(w[^1],out _);bool alloc=f.C.Contains("operator_new(");
   if(alloc&&!f.C.Contains("return this;"))Set(f.A,VtClass.TryGetValue(w[^1],out var c2)?$"create_{c2}":$"create_{cls}",70,"allocates an object and installs this class's vtable");
   else if(ctor&&VtClass.TryGetValue(w[^1],out var c3))Set(f.A,$"{c3}::{c3}",85,"constructor: installs this class's vtable");
   else if(VtClass.TryGetValue(w[0],out var c4))Set(f.A,$"{c4}::~{c4}",85,"destructor: restores this class's vtable then cleans up");}
  // deleting destructors
  foreach(var f in F.Values.Where(f=>f.Un&&f.Size<=60&&f.C.Contains("& 1) != 0")&&f.C.Contains("FUN_"+Delete+"(this)"))){var d=f.Calls.FirstOrDefault(c=>c!=Delete);if(d!=null&&F.TryGetValue(d,out var g)){if(g.Name!=null&&g.Name.Contains("::~")){var c=g.Name[..g.Name.IndexOf("::")];Set(f.A,$"{c}::deletingDestructor",90,"runs the destructor then frees the object");}}}
 }
 public void Registrars(){
  foreach(var t in Tabs.Where(t=>VtClass.ContainsKey(t.start)))foreach(var fa in t.fns)if(F.TryGetValue(fa,out var f)&&IsReg(f))RegistrarClass.TryAdd(f.A,VtClass[t.start]);
  foreach(var f in F.Values.Where(IsReg)){if(!RegistrarClass.TryGetValue(f.A,out var cls))continue;Set(f.A,$"{cls}::registerScriptInterface",95,"registers this class's script properties, verbs and signals");
   var c=f.C;var delg=new Dictionary<string,string>();
   foreach(var line in Regex.Split(c,@";\s*\n")){var m=Regex.Match(line,@"(\w+) = \(?(?:\w+ \*\)?)?\s*FUN_[0-9a-f]{8}\(\s*\(?[^,]+,\s*[^,]+,\s*(?:\(\w+ \*?\))?&?(?:FUN_|LAB_)?([0-9a-f]{8})",RegexOptions.Singleline);
    if(m.Success){delg[m.Groups[1].Value]=m.Groups[2].Value;continue;}
    m=Regex.Match(line,@"^\s*(\w+) = (\(\w+ \*\))?0x0$");if(m.Success){delg[m.Groups[1].Value]=null;continue;}
    m=Regex.Match(line,"FUN_("+RegProp+"|"+RegVerb+@")\(\s*[^,]+,\s*([^,]+),\s*([^,]+?)(?:,\s*(.+?))?\)\s*$",RegexOptions.Singleline);
    if(m.Success){var nm=Sym(m.Groups[2].Value.Trim());if(nm==null)continue;string T(string v)=>delg.TryGetValue(v.Trim(),out var x)?x:null;
      if(m.Groups[1].Value==RegProp){var s=T(m.Groups[3].Value);var g=T(m.Groups[4].Value);if(s!=null)Set(s,$"{cls}::set{Cap(Id(nm))}",96,$"registered as the setter of script property \"{nm}\"");if(g!=null)Set(g,$"{cls}::get{Cap(Id(nm))}",96,$"registered as the getter of script property \"{nm}\"");}
      else{var v=T(m.Groups[3].Value);if(v!=null)Set(v,$"{cls}::do{Cap(Id(nm))}",96,$"registered as the handler of script verb \"{nm}\"");}}}}
 }
 bool IsReg(Fn f)=>f.C.Contains("FUN_"+RegProp+"(")||f.C.Contains("FUN_"+RegVerb+"(")||f.C.Contains("FUN_"+RegSignal+"(");
 public void Manual(string file){if(!File.Exists(file))return;foreach(var l in File.ReadLines(file)){if(l.Length<10||l[0]=='#')continue;var p=l.Split(' ',3,StringSplitOptions.RemoveEmptyEntries);var a=p[0].PadLeft(8,'0');if(p[0].Length<6||!Regex.IsMatch(p[0],"^([0-9a-f]{6}|[0-9a-f]{8})$"))continue;Set(a,p[1],p.Length>2&&p[2].StartsWith("?")?60:88,p.Length>2?p[2].TrimStart('?',' '):"read from the code");}}
 public void ManualVt(string file){if(!File.Exists(file))return;foreach(var l in File.ReadLines(file))if(l.StartsWith("v ")){var p=l.Split(' ');VtClass[p[1].PadLeft(8,'0')]=p[2];}}
 public string Compact(Fn f,int max){var t=f.C;if(t=="")return f.A+" "+f.Ops;
  t=Regex.Replace(t,@"^// ==== (\S+)\s+\S+\s+size=(\d+).*?callers: ?(.*)$",m=>$"@{m.Groups[1].Value[2..]} {string.Join(" ",(Callers.GetValueOrDefault(m.Groups[1].Value)??new()).Take(4).Select(Nm))}",RegexOptions.Multiline);
  t=Regex.Replace(t,@"^\s*/\*.*?\*/\s*$","",RegexOptions.Multiline|RegexOptions.Singleline);
  t=Regex.Replace(t,@"^(?!\s*return\b)\s*(?:unsigned |const )?[A-Za-z_][\w:]* \**\w+(?: ?\[\d+\])*;\r?$","",RegexOptions.Multiline);
  t=Regex.Replace(t,@"^\s*(?:\w+ = ExceptionList|ExceptionList = .*|puStack_\w+ = .*|local_\w+ = 0xffffffff|(?:uStack|local)_4 = \w+|return);\r?$","",RegexOptions.Multiline);
  t=Regex.Replace(t,@"s_(\w+?)_00[0-9a-f]{6}","\"$1\"");t=Regex.Replace(t,@"\b(?:FUN|thunk_FUN)_([0-9a-f]{8})",m=>F.TryGetValue(m.Groups[1].Value,out var g)&&g.Name!=null?g.Name:"F"+m.Groups[1].Value[2..]);
  t=Regex.Replace(t,@"&?PTR_(?:FUN|LAB)_([0-9a-f]{8})",m=>VtClass.TryGetValue(m.Groups[1].Value,out var c)?"VT:"+c:"VT"+m.Groups[1].Value[2..]);
  t=t.Replace("undefined4","u4").Replace("undefined2","u2").Replace("undefined1","u1").Replace("undefined","u").Replace("(int)this","T").Replace("operator_new","new").Replace("__thiscall ","").Replace("__fastcall ","").Replace("__cdecl ","").Replace("param_","p").Replace("local_","l").Replace("(code *)","").Replace("(int *)","").Replace("(int)","").Replace("(u4 *)","").Replace("(void *)","").Replace("DAT_00","D").Replace("DAT_10","D");
  t=Regex.Replace(t,@"\*\((?:int|u4|uint|undefined4) \*\)","*");t=Regex.Replace(t,@"\s*\r?\n\s*"," ");t=Regex.Replace(t,@" ?([=+\-*,<>!&|?:]+) ?","$1");t=Regex.Replace(t,@" {2,}"," ").Trim();
  return t.Length>max?t[..max]+"…":t;}
 public string Short(Fn f,int max){var t=Compact(f,100000);int nl=t.IndexOf(" {");var m=Regex.Match(t,@"^@(\S+) (.*?)(?:[\w:]+\s?\**\s?(?:__\w+ )?\**F[0-9a-f]{6}\([^{]*\) )?\{ ?");if(m.Success){var c=string.Join(" ",(Callers.GetValueOrDefault(f.A)??new()).Take(3).Select(Nm));t="@"+m.Groups[1].Value+" ("+c+") "+t[m.Length..];}
  t=Regex.Replace(t,@"\bl8(?:\._0_1_)?=(?:0x)?[0-9a-f]+; ?","");t=t.Replace("ScriptEngine::nextArgument()","ARG()").Replace("stringToInt","toInt").Replace("DebugLog::getField_","fld").Replace("(uint*)","").Replace("(byte*)","").Replace("(char*)","").Replace("(code**)","").Replace("operator_delete","del");return t.Length>max?t[..max]:t.TrimEnd('}',' ');}
 string Nm(string a)=>F.TryGetValue(a,out var f)?f.Name??(f.Un?a[2..]:f.N):a;
 public List<(uint a,string n)> Units=new();public Dictionary<string,string> Parent=new();public Dictionary<string,string[]> Slots=new();
 public void Rules(string file){foreach(var l in File.ReadLines(file)){var p=l.Split(' ',StringSplitOptions.RemoveEmptyEntries);if(p.Length<2)continue;if(p[0]=="u")Units.Add((Convert.ToUInt32(p[1],16),p[2]));else if(p[0]=="p")Parent[p[1]]=p[2];else if(p[0]=="s")Slots[p[1]]=p[2..];else if(p[0]=="v")VtClass[p[1].PadLeft(8,'0')]=p[2];}Units=Units.OrderBy(x=>x.a).ToList();}
 public string Unit(string a){uint v=Convert.ToUInt32(a,16);string r="";foreach(var u in Units){if(u.a>v)break;r=u.n;}return r==""?DefUnit:r;}
 public int Depth(string c){int d=0;while(Parent.TryGetValue(c,out c)&&d<20)d++;return d;}
 public string SlotName(string c,int i){int g=0;while(c!=null&&g++<20){if(Slots.TryGetValue(c,out var s)&&i<s.Length&&s[i]!="-")return s[i];Parent.TryGetValue(c,out c);}return null;}
 public Dictionary<string,(string cls,int slot)> InVt=new();
 public void VtSlots(){var own=new Dictionary<string,(string,int)>();foreach(var t in Tabs.Where(t=>VtClass.ContainsKey(t.start))){var c=VtClass[t.start];for(int i=0;i<t.fns.Length;i++){if(!own.TryGetValue(t.fns[i],out var o)||Depth(c)<Depth(o.Item1))own[t.fns[i]]=(c,i);}}
  InVt=own;foreach(var (a,(c,i)) in own){var n=SlotName(c,i);if(n!=null)Set(a,$"{c}::{n}",80,$"slot {i} of the {c} function table");}}
 public string Cls(Fn f){if(InVt.TryGetValue(f.A,out var o))return o.cls;foreach(var c in Callers.GetValueOrDefault(f.A)??new())if(F[c].Name!=null&&F[c].Name.EndsWith("registerScriptInterface"))return F[c].Name.Split("::")[0];return Unit(f.A);}
 string Dat(Fn f){var m=Regex.Match(f.Ops,@"0x0*(4[89a][0-9a-f]{4})\b");if(m.Success)return m.Groups[1].Value;foreach(var c in f.Calls.Take(1))if(F.TryGetValue(c,out var g)&&g!=f){m=Regex.Match(g.Ops,@"0x0*(4[89a][0-9a-f]{4})\b");if(m.Success)return m.Groups[1].Value;}return f.A[2..];}
 Dictionary<Fn,string> kc=new();public string Key(Fn f){if(!kc.TryGetValue(f,out var k))kc[f]=k=Key0(f);return k;}
 string Key0(Fn f){if(f.C==""){return Regex.Replace(f.Ops,@"0x(?:0*4|100)[0-9a-f]{5}\b","D");}var i=f.C.IndexOf('{');var t=i<0?f.C:f.C[i..];t=Regex.Replace(t,@"\b(?:FUN|LAB)_([0-9a-f]{8})",m=>F.TryGetValue(m.Groups[1].Value,out var g)?"H"+g.H:"H");t=Regex.Replace(t,@"\w*_?(?:004|100)[0-9a-f]{5}\b","D");t=Regex.Replace(t,@"0x(?:4|100)[0-9a-f]{5}\b","D");return Regex.Replace(t,@"\s+"," ");}
 public void Families(string file){var by=F.Values.GroupBy(f=>f.H).ToDictionary(g=>g.Key,g=>g.ToList());foreach(var l in File.ReadLines(file).Where(l=>l.StartsWith("h "))){var p=l.Split(' ');if(!F.TryGetValue(p[1].PadLeft(8,'0'),out var e))continue;var ek=Key(e);foreach(var f in by[e.H].Where(x=>Key(x)==ek)){var c=Cls(f);Set(f.A,p[2].Replace("{c}",c).Replace("{d}",Dat(f)),75,$"same machine code as {p[1]}, which was read");}}}
 public void Inlined(){foreach(var f in F.Values.Where(IsReg)){if(!RegistrarClass.TryGetValue(f.A,out var cls)&&f.Name?.EndsWith("registerScriptInterface")==true)cls=f.Name.Split("::")[0];if(cls==null)continue;string pend=null;var st=new Dictionary<string,string>();
   foreach(var line in Regex.Split(f.C,@";\s*\n")){var m=Regex.Match(line,@"(local_\w+) = (?:\(\w+ \*?\))?(?:FUN_|LAB_|&LAB_)([0-9a-f]{8})$");if(m.Success){pend=m.Groups[2].Value;continue;}
    m=Regex.Match(line,"FUN_("+RegProp+"|"+RegVerb+@")\(\s*[^,]+,\s*([^,]+),",RegexOptions.Singleline);if(m.Success){if(pend!=null){var nm=Sym(m.Groups[2].Value.Trim());if(nm!=null)Set(pend,$"{cls}::{(m.Groups[1].Value==RegVerb?"do":"access")}{Cap(Id(nm))}",90,$"registered for script {(m.Groups[1].Value==RegVerb?"verb":"property")} \"{nm}\"");}pend=null;}}}}
 static readonly string OF=@"(?:0x[0-9a-f]+|\d+)";
 public string Body(Fn f){var t=Compact(f,100000);int i=t.IndexOf('{');return i<0?"":t[(i+1)..].TrimEnd('}',' ').Trim();}
 string VName(Fn f,string off){int o=off.StartsWith("0x")?Convert.ToInt32(off,16):int.Parse(off);var c=Cls(f);return SlotName(c,o/4)??$"virtual{o/4}";}
 public void Structural(){foreach(var f in F.Values.Where(f=>f.Un&&f.Name==null)){var c=Cls(f);var b=Body(f);b=Regex.Replace(b,@"(?<=[;}]) ?return\(?[^;(]*\)?;$","");Match m;string n=null,w="";if(f.C==""&&f.Ops!=""){}
   const string O=@"(?:in_ECX|p1|this|T)";
   if((m=Regex.Match(b,$@"^return(?: \(int\))?\s?\*(?:\(\w+\s?\*\))?\({O}\+({OF})\);$")).Success||(m=Regex.Match(b,$@"^return {O}\[({OF})\];$")).Success){n="getField_"+m.Groups[1].Value;w="returns the field at this offset";}
   else if((m=Regex.Match(b,@"^return D([0-9a-f]{6});$")).Success){n="getGlobal_"+m.Groups[1].Value;w="returns this global";}
   else if((m=Regex.Match(b,@"^_?D([0-9a-f]{6})=p\d;$")).Success){n="setGlobal_"+m.Groups[1].Value;w="stores its argument in this global";}
   else if((m=Regex.Match(b,@"^_?D([0-9a-f]{6})=(\w+);$")).Success){n=$"setGlobal_{m.Groups[1].Value}_to_{m.Groups[2].Value}";w="stores a constant in this global";}
   else if((m=Regex.Match(b,$@"^\*(?:\(\w+\s?\*\))?\({O}\+({OF})\)=p\d;$")).Success){n="setField_"+m.Groups[1].Value;w="stores its argument at this offset";}
   else if((m=Regex.Match(b,$@"^\*(?:\(\w+\s?\*\))?\({O}\+({OF})\)=({OF});$")).Success){n=$"setField_{m.Groups[1].Value}_to_{m.Groups[2].Value}";w="stores a constant at this offset";}
   else if((m=Regex.Match(b,$@"^return {O}\+({OF});$")).Success){n="getMemberAt_"+m.Groups[1].Value;w="returns the address of the member at this offset";}
   else if(b==""){n="noOp";w="does nothing";}
   else if((m=Regex.Match(b,@"^return\(?(?: ?\(?\w*\)?)? ?(0x[0-9a-f]+|\d+|true|false);$")).Success){n="returns_"+m.Groups[1].Value;w="only returns this fixed value";}
   else if((m=Regex.Match(b,@"^return \w*_?D([0-9a-f]{6});$")).Success){n="getGlobal_"+m.Groups[1].Value;w="returns this global";}
   else if((m=Regex.Match(b,@"^return &?\w*D([0-9a-f]{6});$")).Success){n="getAddressOf_"+m.Groups[1].Value;w="returns the address of this global";}
   else if(Regex.IsMatch(b,@"^return (?:this|p1|in_ECX);$")){n="returnThis";w="only returns its argument";}
   else if((m=Regex.Match(b,$@"^(?:return )?\(\*\*\(code\*\*\)\(\*{O}\+({OF})\)\)\([^;]*\);(?: return[^;]*;)?$")).Success){n="call_"+VName(f,m.Groups[1].Value);w="forwards to a virtual method";}
   else if((m=Regex.Match(b,$@"^if \((?:\*(?:\(\w+\*+\))?\({O}\+({OF})\)|{O}\[({OF})\])(?:!=|==)\w+\) {{.{{0,40}}\(\*\*\(code\*\*\)\(\*\*.*\+4\)\)\(\);(?: }})?$")).Success){n="fireCallback_"+(m.Groups[1].Success?m.Groups[1].Value:m.Groups[2].Value);w="runs the callback stored at this offset, if any";}
   else if((m=Regex.Match(b,$@"^formatString\(p1,.*?,\*\({O}\+({OF})\)\);$")).Success){n="formatField_"+m.Groups[1].Value;w="writes the field at this offset as text";}
   else if((m=Regex.Match(b,$@"^\w+=stringToInt\(.*?\); \*\({O}\+({OF})\)=\w+;$")).Success){n="parseField_"+m.Groups[1].Value;w="parses text into the field at this offset";}
   else if((m=Regex.Match(b,@"^(?:return |\w+=)?([A-Za-z_][\w:~]*)\([^;{]*\);(?: return \w+;)?$")).Success&&!Regex.IsMatch(m.Groups[1].Value,"^F[0-9a-f]{6}$")){n="call_"+m.Groups[1].Value.Split("::")[^1].TrimStart('~');w="only calls "+m.Groups[1].Value;}
   if(n!=null)Set(f.A,$"{c}::{n}",50,w);}}
 public void Siblings(){var by=F.Values.Where(f=>f.C!="").GroupBy(f=>f.H);foreach(var g in by){if(g.Count()<2||!g.Any(f=>f.Un&&f.Name==null))continue;foreach(var k in g.GroupBy(Key)){var ex=k.Where(f=>f.Name!=null&&f.Conf>=60).ToList();var nm=ex.Select(f=>Regex.Replace(f.Name.Split("::")[^1],"_[0-9a-f]{6}$","")).Distinct().ToList();if(ex.Count==0||nm.Count!=1)continue;if(ex[0].Ni<9&&nm[0]==ex[0].Name.Split("::")[0])continue;foreach(var f in k.Where(f=>f.Un&&f.Name==null)){var c=Cls(f);var oc=ex[0].Name.Split("::")[0];if(oc is "List" or "ListIterator" or "OMPoint" or "OMRect" or "CRT")c=oc;var m=nm[0]==oc?c:nm[0]=="~"+oc?"~"+c:nm[0];Set(f.A,c+"::"+m,72,"same machine code as "+ex[0].Name+" at "+ex[0].A);}}}}
 public void Fallback(){foreach(var f in F.Values.Where(f=>f.Un&&f.Name==null)){var c=Cls(f);string h=null;var imp=f.Imps.FirstOrDefault();var str=f.Strs.Select(x=>Regex.Replace(x,"[^A-Za-z0-9]+","_").Trim('_')).FirstOrDefault(x=>x.Length>=3);var cal=f.Calls.Where(x=>F.TryGetValue(x,out var g)&&g.Name!=null&&g.Conf>=60).Select(x=>F[x].Name.Split("::")[^1].TrimStart('~')).FirstOrDefault();
   if(str!=null)h="uses_"+(str.Length>28?str[..28]:str);else if(imp!=null)h="uses_"+Id(imp.Split(new[]{':','!','.'})[^1]);else if(cal!=null)h="uses_"+cal;else h="helper";Set(f.A,$"{c}::{h}",20,"not understood: named only from what it touches");}}
 public void Unique(){foreach(var g in F.Values.Where(f=>f.Name!=null).GroupBy(f=>f.Name).Where(g=>g.Count()>1))foreach(var f in g)f.Name+="_"+f.A.TrimStart('0');}
 public void All(string file){Rules(file);Manual(file);Auto();Registrars();Inlined();Vt();VtSlots();Vt();Families(file);Siblings();Structural();Siblings();Structural();}
 // ---- carrying names over from another program ----
 public Dictionary<string,string> Hit=new(); // here -> there
 static bool Lib(string s)=>s.StartsWith("FUN_")||s.StartsWith("Unwind@")||s.StartsWith("thunk_");
 void Pair(Fn f,Fn g,Namer o,int cap,string how){if(Hit.ContainsKey(f.A))return;Hit[f.A]=g.A;How[f.A]=how;var nm=g.Un?g.Name:Lib(g.N)?null:g.N;if(nm==null||!f.Un)return;int gc=g.Un?g.Conf:90;
   nm=Regex.Replace(nm,"_"+g.A.TrimStart('0')+"$","");nm=Regex.Replace(nm,"_[0-9a-f]{6}$","");Set(f.A,nm,Math.Min(cap,gc),$"{how} {o.Prog} {g.A}"+(gc<=cap?"":""));}
 public void Carry(Namer o){
  var od=o.F.Values.Where(g=>g.Thunk==null).GroupBy(g=>g.H).ToDictionary(g=>g.Key,g=>g.ToList());
  var me=F.Values.Where(g=>g.Thunk==null).GroupBy(g=>g.H).ToDictionary(g=>g.Key,g=>g.ToList());
  foreach(var (h,l) in me){if(!od.TryGetValue(h,out var ol))continue;var ok=ol.GroupBy(o.Key).ToDictionary(g=>g.Key,g=>g.ToList());
   foreach(var k in l.GroupBy(Key)){if(ok.TryGetValue(k.Key,out var c)){if(c.Count==1&&k.Count()==1)Pair(k.First(),c[0],o,86,"same code as");}
    else if(l.Count==1&&ol.Count==1&&l[0].Ni>=12)Pair(l[0],ol[0],o,78,"same instructions as");}}
  // callees of matched pairs, by position
  for(int round=0;round<8;round++){int before=Hit.Count;foreach(var (a,b) in Hit.ToList()){if(!F.TryGetValue(a,out var f)||!o.F.TryGetValue(b,out var g))continue;if(f.H!=g.H||f.Calls.Length!=g.Calls.Length)continue;for(int i=0;i<f.Calls.Length;i++){if(!F.TryGetValue(f.Calls[i],out var x)||!o.F.TryGetValue(g.Calls[i],out var y)||Hit.ContainsKey(x.A))continue;
     if(x.H==y.H)Pair(x,y,o,82,"same code and same caller as");else if(x.Ni>=8&&y.Ni>=8&&Math.Abs(x.Ni-y.Ni)<=0.15*y.Ni&&x.Np==y.Np)Pair(x,y,o,65,"called from the same place, with similar code, as");}}if(Hit.Count==before)break;}
  // same-code groups: use the position between matched neighbours
  var anch=Hit.Where(h=>true).Select(h=>(a:Convert.ToUInt32(h.Key,16),b:Convert.ToUInt32(h.Value,16))).OrderBy(x=>x.a).ToList();
  foreach(var (h,l) in me){if(!od.TryGetValue(h,out var ol))continue;foreach(var f in l.Where(f=>!Hit.ContainsKey(f.A))){uint a=Convert.ToUInt32(f.A,16);var k=Key(f);var cs=ol.Where(g=>o.Key(g)==k).ToList();if(cs.Count==0)continue;
     var p=anch.Where(x=>x.a<a).TakeLast(3).Concat(anch.Where(x=>x.a>a).Take(3)).ToList();var best=cs.Select(g=>(g,d:p.Count==0?long.MaxValue:p.Min(x=>Math.Abs((long)(a-(long)x.a)-((long)Convert.ToUInt32(g.A,16)-x.b))))).OrderBy(x=>x.d).First();
     if(best.d<0x40)Pair(f,best.g,o,80,"same code and same neighbours as");
     else{var ms=cs.Select(g=>g.Un?g.Name:Lib(g.N)?null:g.N).Where(x=>x!=null).Select(x=>Regex.Replace(x,"_[0-9a-f]{6}$","")).Distinct().ToList();if(ms.Count==1)Set(f.A,ms[0],72,$"same code as {o.Prog} {cs[0].A}");}}}
  // vtables
  foreach(var t in Tabs){var v=new Dictionary<string,int>();for(int i=0;i<t.fns.Length;i++)if(Hit.TryGetValue(t.fns[i],out var y))foreach(var u in o.Tabs)if(o.VtClass.ContainsKey(u.start)&&i<u.fns.Length&&u.fns[i]==y&&Math.Abs(u.fns.Length-t.fns.Length)<=1)v[u.start]=v.GetValueOrDefault(u.start)+1;
   if(v.Count==0)continue;var top=v.OrderByDescending(x=>x.Value).ToList();if(top[0].Value*2>=t.fns.Length&&(top.Count==1||top[1].Value<top[0].Value))VtClass.TryAdd(t.start,o.VtClass[top[0].Key]);}
  foreach(var (k,v) in o.Parent)Parent.TryAdd(k,v);foreach(var (k,v) in o.Slots)Slots.TryAdd(k,v);
  string Loc(string a)=>Hit.FirstOrDefault(h=>h.Value==a).Key;RegClass??=Loc(o.RegClass);RegProp??=Loc(o.RegProp);RegVerb??=Loc(o.RegVerb);RegSignal??=Loc(o.RegSignal);Delete??=Loc(o.Delete);}
 // ---- similarity matching for a differently compiled build of the same source ----
 static readonly Regex Num=new(@"\b(?:0x[0-9a-f]+|\d+)\b");
 Dictionary<string,List<string>> Stat=new();
 List<string> StatF(Fn f){if(Stat.TryGetValue(f.A,out var l))return l;l=new();foreach(var x in f.Imps.Distinct())l.Add("i:"+x);foreach(var x in f.Strs.Distinct())l.Add("s:"+x);int i=f.C.IndexOf('{');var b=i<0?"":f.C[i..];b=Regex.Replace(b,@"\w*(?:FUN|DAT|LAB|PTR)_\w+","");
   foreach(var g in Num.Matches(b).Select(m=>m.Value).Where(x=>x.Length>1&&!Regex.IsMatch(x,"^0x(?:4[0-9a-f]{5}|ffffffff)$")).GroupBy(x=>x)){l.Add("c:"+g.Key);if(g.Count()>1)l.Add("c2:"+g.Key);if(g.Count()>3)l.Add("c4:"+g.Key);}
   foreach(var g in f.Calls.Where(c=>F.TryGetValue(c,out var h)&&!Lib(h.N)&&!h.Un))l.Add("l:"+F[g].N);return Stat[f.A]=l;}
 public void Fuzzy(Namer o){
  // names already known on both sides (registered script members, constructors) are anchors
  var on=o.F.Values.Where(g=>(g.Un?g.Name:null)!=null&&g.Conf>=84).GroupBy(g=>g.Name).Where(g=>g.Count()==1).ToDictionary(g=>g.Key,g=>g.First());
  foreach(var g in F.Values.Where(f=>f.Un&&f.Name!=null&&f.Conf>=84).GroupBy(f=>f.Name).Where(g=>g.Count()==1)){var f=g.First();if(!Hit.ContainsKey(f.A)&&on.TryGetValue(g.Key,out var y)){if(HoldOut&&(Convert.ToUInt32(f.A,16)*2654435761u>>28)%4==0){Held[f.A]=y.A;continue;}Hit[f.A]=y.A;}}
  var taken=new HashSet<string>(Hit.Values);
  int minN(Fn f)=>f.Ni;
  for(int round=0;round<14;round++){int before=Hit.Count;var df=new Dictionary<string,int>();
   var inv=new Dictionary<string,List<Fn>>();var ofe=new Dictionary<string,List<string>>();
   var rev=Hit.GroupBy(h=>h.Value).ToDictionary(g=>g.Key,g=>g.First().Key);
   List<string> OF(Fn g){var l=new List<string>(o.StatF(g));foreach(var c in g.Calls.Distinct())if(rev.ContainsKey(c))l.Add(">"+c);foreach(var c in (o.Callers.GetValueOrDefault(g.A)??new()).Distinct())if(rev.ContainsKey(c))l.Add("<"+c);if(o.InVt.TryGetValue(g.A,out var v))l.Add("v:"+v.cls+v.slot);return l;}
   List<string> MF(Fn f){var l=new List<string>(StatF(f));foreach(var c in f.Calls.Distinct())if(Hit.TryGetValue(c,out var y))l.Add(">"+y);foreach(var c in (Callers.GetValueOrDefault(f.A)??new()).Distinct())if(Hit.TryGetValue(c,out var y))l.Add("<"+y);if(InVt.TryGetValue(f.A,out var v))l.Add("v:"+v.cls+v.slot);return l;}
   foreach(var g in o.F.Values.Where(g=>!rev.ContainsKey(g.A)&&g.Thunk==null)){var l=OF(g);ofe[g.A]=l;foreach(var x in l){if(!inv.TryGetValue(x,out var z))inv[x]=z=new();z.Add(g);}}
   double W(string x)=>inv.TryGetValue(x,out var z)?Math.Log(1+(double)o.F.Count/z.Count)*(x[0]=='s'||x[0]=='v'?1.6:x[0]=='<'?0.8:1):6;
   var tot=ofe.ToDictionary(k=>k.Key,k=>k.Value.Sum(W));var best=new Dictionary<string,(string g,double s,double m)>();
   foreach(var f in F.Values.Where(f=>!Hit.ContainsKey(f.A)&&f.Thunk==null&&(f.Un||true))){var l=MF(f);if(l.Count==0)continue;double me=l.Sum(W);var sc=new Dictionary<Fn,double>();foreach(var x in l)if(inv.TryGetValue(x,out var z)&&z.Count<=60)foreach(var g in z)sc[g]=0;
     foreach(var g in sc.Keys.ToList()){var gs=ofe[g.A];var hs=new HashSet<string>(gs);double c=l.Where(hs.Contains).Sum(W);double r=Math.Min(f.Ni,g.Ni)/(double)Math.Max(f.Ni,g.Ni);sc[g]=c<4?0:c/(me+tot[g.A]-c)*(0.6+0.4*r);}
     if(sc.Count==0)continue;var t=sc.OrderByDescending(x=>x.Value).Take(2).ToList();best[f.A]=(t[0].Key.A,t[0].Value,t.Count>1?t[0].Value-t[1].Value:t[0].Value);}
   double th=round<4?0.6:round<9?0.45:0.36,mg=round<4?0.12:0.08;
   foreach(var g in best.GroupBy(b=>b.Value.g)){var t=g.OrderByDescending(x=>x.Value.s).ToList();if(t[0].Value.s<th||t[0].Value.m<mg||t.Count>1&&t[0].Value.s-t[1].Value.s<0.05)continue;Pair(F[t[0].Key],o.F[g.Key],o,t[0].Value.s>=0.6?80:t[0].Value.s>=0.45?74:66,$"{t[0].Value.s*100:0}% similar to");}
   // runs of functions between matched neighbours in the same order
   var mo=F.Values.OrderBy(f=>f.A).ToList();var oo=o.F.Values.OrderBy(f=>f.A).ToList();var oi=oo.Select((f,i)=>(f.A,i)).ToDictionary(x=>x.A,x=>x.i);int last=-1;for(int i=0;i<mo.Count;i++){if(!Hit.TryGetValue(mo[i].A,out var y)||!oi.TryGetValue(y,out var j))continue;if(last>=0&&i-last>1&&oi.TryGetValue(Hit[mo[last].A],out var j0)&&j-j0>0&&j-j0<40){int ga=i-last,gb=j-j0;if(ga==gb){bool ok=true;for(int k=1;k<ga;k++){var f=mo[last+k];var g=oo[j0+k];double r=Math.Min(f.Ni,g.Ni)/(double)Math.Max(1,Math.Max(f.Ni,g.Ni));if(r<0.45&&Math.Abs(f.Ni-g.Ni)>8||Hit.ContainsKey(f.A))ok=false;}
       if(ok)for(int k=1;k<ga;k++){var f=mo[last+k];var g=oo[j0+k];Pair(f,g,o,72,"same position between matched neighbours as");}}}last=i;}
   if(Hit.Count==before&&round>=9)break;}
 }
 List<(uint a,string c)> near;
 public void NearUnits(){near=F.Values.Where(f=>f.Un&&f.Conf>=78&&f.Name!=null&&f.Name.Contains("::")).Select(f=>(a:Convert.ToUInt32(f.A,16),c:f.Name.Split("::")[0])).Where(x=>x.c is not("List" or "ListIterator" or "OMPoint" or "ListBase")).OrderBy(x=>x.a).ToList();
  foreach(var x in near)if(Units.Count==0||Units[^1].n!=x.c)Units.Add(x);}
 public static bool HoldOut=Environment.GetEnvironmentVariable("HOLD")=="1";public Dictionary<string,string> Held=new();public Dictionary<string,string> How=new();public string DefUnit="",FuzzyWith="";
 public void AllOther(string file,Namer[] src){if(File.Exists(file)){Rules(file);Manual(file);}foreach(var o in src)Carry(o);RegClass??="none";RegProp??="none";RegVerb??="none";RegSignal??="none";Delete??="none";
  Auto();Registrars();Inlined();Vt();VtSlots();foreach(var o in src)if(FuzzyWith==o.Prog)Fuzzy(o);if(Units.Count==0)NearUnits();VtSlots();Vt();if(File.Exists(file))Families(file);Siblings();Structural();Siblings();Structural();}
 public void Finish(){foreach(var f in F.Values.Where(f=>f.Un&&f.Name!=null)){f.Name=Regex.Replace(f.Name,"(call_){2,}","call_");if(f.Name.StartsWith("::"))f.Name=f.Name[2..];f.Name=f.Name.TrimEnd('_');}}
}