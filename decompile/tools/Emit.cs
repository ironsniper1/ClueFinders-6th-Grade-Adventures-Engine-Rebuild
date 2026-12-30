using System.Text;
public class Emit{
 Mps m;StringBuilder o=new();public int Bad=0,Seen=0;public List<string> Notes=new();
 static readonly Dictionary<int,string> Kw=new(){{0x06,"call"},{0x07,"procedure"},{0x13,"drop"},{0x23,"set"},{0x24,"get"},{0x25,"yield"},{0x28,"play"},{0x2d,"relay"},{0x2e,"quit"},{0x0e,"say"},{0x16,"wait"},{0x17,"idle"},{0x18,"schedule"},{0x19,"exit"},{0x1a,"suspend"},{0x1b,"resume"},{0x1c,"pause"},{0x1d,"debug"}};
 public static Dictionary<int,string> Extra=new();
 string Args(int a,string sep=" "){var l=new List<string>();for(int k=a;k<m.Args.Length&&m.Args[k]!=0xffff;k++)l.Add(m.T[m.Args[k]].Text);return string.Join(sep,l);}
 List<string> L(int a){var l=new List<string>();for(int k=a;k<m.Args.Length&&m.Args[k]!=0xffff;k++)l.Add(m.T[m.Args[k]].Text);return l;}
 void W(int ind,string s)=>o.Append('\t',ind).Append(s).Append("\r\n");
 void Err(int i,string s){Bad++;Notes.Add($"{i}: {s}");W(0,$";!! {i}: {s}");}
 public string Run(Mps x,string name){m=x;W(0,$"; {name} - decompiled from compiled script bytecode");W(0,$"; {m.St.Count} statements, {m.T.Count} tokens. Comments and include lines were not kept by the compiler.");W(0,"");
  Block(0,m.St.Count,0,-1,-1);return o.ToString();}
 void Block(int i,int end,int ind,int brk,int cont){
  while(i<end){var (op,a)=m.St[i];Seen++;
   switch(op){
    case 0x07:{W(0,"");W(0,"procedure "+Args(a));W(0,"[");int e=i+1;
      // procedure ends at the first 0f that is not inside a nested block
      while(e<end&&m.St[e].op!=0x0f){if(m.St[e].op==0x07){Err(e,"procedure inside procedure");break;}e++;}
      Block(i+1,e,1,-1,-1);if(e<end&&m.St[e].op==0x0f)Seen++;W(0,"]");i=e+1;continue;}
    case 0x0c:{if(i+1>=end||m.St[i+1].op!=0x0a){Err(i,"if without branch");i++;continue;}
      int t=m.St[i+1].arg;Seen++;
      if(t<=i+1||t>end){Err(i,"if target "+t);i+=2;continue;}
      if(m.St[t-1].op==0x0d&&m.St[t-1].arg==0){W(ind,"if "+Args(a));Body(i+2,t-1,ind,brk,cont);Seen++;i=t;continue;}
      if(m.St[t-1].op==0x0b&&t<m.St.Count&&m.St[t].op==0x0d){int e=m.St[t-1].arg;if(e<m.St.Count&&m.St[e].op==0x0d&&m.St[e].arg!=0){int r=ChainEnd(t+1);if(r>0&&r<=end){Quirks++;W(ind,$"; NOTE: in the shipped bytecode the branch below does not skip the whole else-if chain. It falls into the test at statement {e+1}.");e=r;}}if(e<t||e>end){Err(i,"else target "+e);i+=2;continue;}
        W(ind,"if "+Args(a));Body(i+2,t-1,ind,brk,cont);Seen+=2;W(ind,"else");Body(t+1,e,ind,brk,cont);i=e;continue;}
      Err(i,"unrecognised if shape, target "+t);i+=2;continue;}
    case 0x08:{if(i+2>=end||m.St[i+1].op!=0x09||m.St[i+2].op!=0x0a){Err(i,"for shape");i++;continue;}
      int t=m.St[i+2].arg;if(t>end||m.St[t-1].op!=0x0b||m.St[t-1].arg!=i+1||m.St[i+1].arg!=a&&Args(m.St[i+1].arg)!=Args(a)){Err(i,"for target "+t);i+=3;continue;}
      W(ind,"for "+Args(a));Seen+=3;Body(i+3,t-1,ind,t,i+1);i=t;continue;}
    case 0x0b:if(a==brk)W(ind,"break");else if(a==cont)W(ind,"continue");else Err(i,"jump to "+a);break;
    case 0x0f:W(ind,"return");break;
    case 0x12:{var l=L(a);W(ind,l.Count==0?"=":l[0]+"="+string.Join(" ",l.Skip(1)));break;}
    case 0x15:W(ind,Args(a));break;
    default:
      if(Kw.TryGetValue(op,out var k)||Extra.TryGetValue(op,out k)){W(ind,(k+" "+Args(a)).TrimEnd());}
      else Err(i,$"opcode {op:x2} {Args(a)}");break;}
   i++;}
 }
public int Quirks=0; int ChainEnd(int i){if(i+1>=m.St.Count||m.St[i].op!=0x0c)return -1;int t=m.St[i+1].arg;if(m.St[t-1].op==0x0d&&m.St[t-1].arg==0)return t;if(m.St[t-1].op!=0x0b)return -1;int e=m.St[t-1].arg;return e<m.St.Count&&m.St[e].op==0x0d&&m.St[e].arg!=0?ChainEnd(t+1):e;}
 void Body(int s,int e,int ind,int brk,int cont){W(ind,"[");Block(s,e,ind+1,brk,cont);W(ind,"]");}
}
