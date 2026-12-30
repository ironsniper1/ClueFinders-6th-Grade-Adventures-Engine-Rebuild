public class Frame{public int W,H,Fmt,Used;public byte[] Px;public bool[] On;public string Err;}
public class Aseq{
 public int Ver,Rate,Depth;public List<Frame> Frames=new();public List<List<(int dx,int dy,int cmd,int arg)>> Seqs=new();public List<int> SeqTag=new();public string Err="";public int Base;
 public static Aseq Load(byte[] d){var a=new Aseq();int U(int o)=>d[o]|d[o+1]<<8;int S(int o)=>(short)U(o);
  try{a.Ver=U(0);int n=U(2);a.Depth=U(4);a.Rate=U(6);int ns=U(0);int p=10;var off=new int[n];for(int i=0;i<n;i++,p+=4)off[i]=BitConverter.ToInt32(d,p);
   for(int s=0;s<ns;s++,p+=4)a.SeqTag.Add(BitConverter.ToInt32(d,p));for(int s=0;s<ns;s++){int c=U(p);p+=2;var l=new List<(int,int,int,int)>();for(int i=0;i<c;i++,p+=8)l.Add((S(p),S(p+2),S(p+4),S(p+6)));a.Seqs.Add(l);}
   a.Base=p;for(int i=0;i<n;i++){var f=Dec(d,p+off[i]);a.Frames.Add(f);if(f.Err!=null)a.Err+=$"frame {i}: {f.Err}; ";}}
  catch(Exception e){a.Err+=e.Message;}
  return a;}
 static Frame Dec(byte[] d,int p){var f=new Frame();int st=p;
  if(p<0||p+6>d.Length){f.Err="offset outside data";f.Px=new byte[0];f.On=new bool[0];return f;}
  f.Fmt=d[p]|d[p+1]<<8;f.W=d[p+2]|d[p+3]<<8;f.H=d[p+4]|d[p+5]<<8;p+=6;
  f.Px=new byte[f.W*f.H];f.On=new bool[f.W*f.H];
  if(f.Fmt!=4&&f.Fmt!=0){f.Err="format "+f.Fmt;return f;}
  for(int y=0;y<f.H;y++){int x=0;while(x<f.W){
    if(p>=d.Length){f.Err=$"ran out at row {y}";return f;}
    int c=d[p++];int n;
    if(c==0){n=d[p++];if(n==0){f.Err=$"zero skip row {y} x {x}";return f;}x+=n;}
    else if(c==255){int v=d[p++];n=d[p++];if(x+n>f.W){f.Err=$"run overflow row {y}";return f;}for(int k=0;k<n;k++,x++){f.Px[y*f.W+x]=(byte)v;f.On[y*f.W+x]=true;}}
    else{n=c;if(x+n>f.W){f.Err=$"literal overflow row {y} x {x} n {n}";return f;}for(int k=0;k<n;k++,x++){f.Px[y*f.W+x]=d[p++];f.On[y*f.W+x]=true;}}}
   if(x>f.W){f.Err=$"skip overflow row {y}";return f;}}
  f.Used=p-st;return f;}
}
