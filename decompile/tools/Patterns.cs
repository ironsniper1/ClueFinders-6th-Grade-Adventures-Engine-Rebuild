using System.Text.RegularExpressions;
public partial class Namer{
 static string Pre(string n){var i=n.LastIndexOf("::");return i<0?null:n[..i];}
 string CallerCls(Fn f){if(!Callers.TryGetValue(f.A,out var l))return null;return l.Distinct().Select(a=>F.TryGetValue(a,out var g)?(g.Name??(g.Un?null:g.N)):null).Where(n=>n!=null&&n.Contains("::")).Select(Pre).Where(p=>p is not("List" or "Callback")).GroupBy(p=>p).OrderByDescending(g=>g.Count()).Select(g=>g.Key).FirstOrDefault();}
 public void Patterns(){for(int round=0;round<4;round++)foreach(var f in F.Values.Where(f=>f.Un&&f.Name==null).OrderBy(f=>f.A).ToList()){
  var t=Short(f,4000);int b=t.IndexOf(") ");if(b<0)continue;t=t[(b+2)..];var cc=CallerCls(f);var cl=cc??Cls(f);if(string.IsNullOrEmpty(cl))cl="Engine";Match m;string n=null,w=null;
  if(t.StartsWith("Callback::Callback(this)")){n=$"{cl}Callback::{cl}Callback"+(t.Contains("=p3;")?"_withArgument":"");w="constructor of a callback object used by "+cl;}
  else if((m=Regex.Match(t,@"^this=new\(0x14\).*= ?([\w:]+)::copyConstruct\(this,p1\)")).Success){n=$"{m.Groups[1].Value}Callback::clone";w="allocates and copy-constructs a callback object";}
  else if((m=Regex.Match(t,@"^del\(\*\(LPVOID\*\)\(T\+(0x[0-9a-f]+|\d+)\)\); if \(p1==0x0\)")).Success&&t.Contains("(**(*p1+8))()")){var o=m.Groups[1].Value;if(!o.StartsWith("0x"))o="0x"+int.Parse(o).ToString("x");n=$"{cl}::setCallback_{o}";w="replaces the callback object stored at offset "+o;}
  else if((m=Regex.Match(t,@"^([\w:]+?)::(registerActionClass|staticInit_list|call_constructArray|call_clear)\(\); ([\w:]+)\(\);\s*$")).Success){n=m.Groups[1].Value+"::staticInit";w="start-up code: calls "+m.Groups[2].Value+" and registers the clean-up";}
  else if((m=Regex.Match(t,@"^if \(\((D\w+)&\w+\)==0\) \{ ?\1=\1\|\w+; ([\w:~]+)\(&?\w+\)")).Success){n=(Pre(m.Groups[2].Value)??cl)+"::staticDestroy";w="exit code: destroys a static object once";}
  else if((m=Regex.Match(t,@"^([\w:~]+)\((?:this|T)?\); if \(\(p1&1\)!=0\) \{ [\w:]*del\(this\); \}")).Success||(m=Regex.Match(t,@"^([\w:~]+)\((?:this|T)?\); if \(\(p1&1\)!=0\) \{ CFixedAlloc::Free")).Success){n=(Pre(m.Groups[1].Value)??cl)+"::deletingDestructor";w="destroys the object, then frees it";}
  else if(t.StartsWith("if (*(T+0x1c)!=0) { l8=*(u4**)(T+4);*(T+0x1c)=0;")){m=Regex.Match(t,@"\*l8!=0x0\)\) \{ ([\w:~]+)\(\*l8");n=(m.Success?Pre(m.Groups[1].Value)??cl:cl)+"::List::deleteAll";w="empties a list, deleting its items when asked";}
  else if((m=Regex.Match(t,@"^([\w:]+::List)::deleteAll\(\w+,p1\);\s*$")).Success){n=m.Groups[1].Value+"::clear";w="passes on to deleteAll";}
  else if((m=Regex.Match(t,@"^\*p1=VT[^;]*;(?: del\(\(LPVOID\)p1\[\d+\]\);)? ([\w:]+)::~\w+\(p1\);\s*$")).Success&&cc!=null){n=$"{cc}::~{cc.Split("::")[^1]}";w="sets the class table, then runs the base destructor";}
  if(n!=null)Set(f.A,n,70,"recognised pattern: "+w);}}
}