using System.Text;
public class Res{public int Type,Id;public string TypeName="",Name="";public byte[] Data;}
public static class NE{
 public static List<Res> Read(string f){
  var b=File.ReadAllBytes(f);var L=new List<Res>();if(b.Length<64||b[0]!='M'||b[1]!='Z')return null;
  int U(int o)=>b[o]|b[o+1]<<8;int ne=BitConverter.ToInt32(b,60);if(b[ne]!='N'||b[ne+1]!='E')return null;
  int rt=ne+U(ne+0x24);int sh=U(rt);int p=rt+2;
  string PS(int o)=>Encoding.Latin1.GetString(b,o+1,b[o]);
  while(U(p)!=0){int t=U(p),n=U(p+2);p+=8;string tn=(t&0x8000)!=0?"#"+(t&0x7fff):PS(rt+t);
   for(int i=0;i<n;i++,p+=12){int off=U(p)<<sh,len=U(p+2)<<sh,id=U(p+6);string nm="";int rid=id&0x7fff;if((id&0x8000)==0){nm=PS(rt+id);rid=-1;}
    if(off+len>b.Length)len=Math.Max(0,b.Length-off);
    L.Add(new Res{Type=t,TypeName=tn,Id=rid,Name=nm,Data=b[off..(off+len)]});}}
  // NAMETABLE (type 15): len,type,id,typename\0,name\0
  foreach(var r in L.Where(x=>x.Type==0x800f).ToList()){var d=r.Data;int q=0;while(q+6<d.Length){int l=d[q]|d[q+1]<<8;if(l==0)break;int t=d[q+2]|d[q+3]<<8,id=(d[q+4]|d[q+5]<<8)&0x7fff;
    int e=q+6;while(e<q+l&&d[e]!=0)e++;string tn=Encoding.Latin1.GetString(d,q+6,e-q-6);int s=e+1;e=s;while(e<q+l&&d[e]!=0)e++;string nm=s<e?Encoding.Latin1.GetString(d,s,e-s):"";
    foreach(var x in L.Where(x=>x.Type==t&&(x.Id==id))){if(tn!="")x.TypeName=tn;if(nm!="")x.Name=nm;}q+=l;}}
  return L;}
}
