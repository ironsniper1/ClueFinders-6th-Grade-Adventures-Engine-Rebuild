using System.Text;
public class Tok{public int Kind,Type;public int[] Hdr;public string Text;public string Ref;public string Raw="";public int[] Subs=new int[0];}
public class Mps{
 public List<(int op,int arg)> St=new();public ushort[] Args;public List<Tok> T=new();public int End,Len;public string Err="";
 public static Mps Load(string f){
  var b=File.ReadAllBytes(f);if(b.Length<9||b[0]!=2)return null;
  var m=new Mps{Len=b.Length};int p=1;
  int I(){int v=BitConverter.ToInt32(b,p);p+=4;return v;}
  int n=I();for(int i=0;i<n;i++){m.St.Add((b[p],BitConverter.ToUInt16(b,p+1)));p+=3;}
  n=I();m.Args=new ushort[n];for(int i=0;i<n;i++,p+=2)m.Args[i]=BitConverter.ToUInt16(b,p);
  n=I();foreach(var x in new[]{"SYSTEM","RECEIVER","RESULT"})m.T.Add(new Tok{Text=x,Hdr=new int[5]});
  for(int i=3;i<n;i++){int st=p;
   try{var t=new Tok();t.Raw=Convert.ToHexString(b,st,Math.Min(110,b.Length-st));Body(b,ref p,t);m.T.Add(t);}
   catch(Exception e){m.Err=$"tok {i}/{n} at {st:x}: {e.Message} "+Convert.ToHexString(b,st,Math.Min(120,b.Length-st));break;}}
  m.End=p;return m;}
 static void Body(byte[] b,ref int p,Tok t){
  int q=p;
  int I(){int v=BitConverter.ToInt32(b,q);q+=4;return v;}
  string S(){int n=I();if(n<0)return null;if(n>5000)throw new Exception("len "+n);var s=Encoding.Latin1.GetString(b,q,n);q+=n;return s;}
  t.Kind=I();t.Type=I();
  t.Hdr=new int[5];if(t.Type==3)t.Hdr[0]=I();for(int i=1;i<5;i++)t.Hdr[i]=I();
  t.Text=S();t.Ref=S();int c=I();
  if(c>0){t.Subs=new int[c];for(int i=0;i<c;i++){t.Subs[i]=BitConverter.ToUInt16(b,q);q+=2;}}
  p=q;}
}
