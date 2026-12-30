using System.IO.Compression;using System.Text;using System.Collections.Concurrent;
public static class Png{
 static readonly uint[] T=Enumerable.Range(0,256).Select(n=>{uint c=(uint)n;for(int k=0;k<8;k++)c=(c&1)!=0?0xEDB88320^(c>>1):c>>1;return c;}).ToArray();
 static void Chunk(Stream s,string t,byte[] d){var b=new byte[d.Length+4];Encoding.ASCII.GetBytes(t).CopyTo(b,0);d.CopyTo(b,4);uint c=0xffffffff;foreach(var x in b)c=T[(c^x)&255]^(c>>8);c=~c;s.Write(BE(d.Length));s.Write(b);s.Write(BE((int)c));}
 static byte[] BE(int v)=>new[]{(byte)(v>>24),(byte)(v>>16),(byte)(v>>8),(byte)v};
 public static void Save(string f,int w,int h,Func<int,int,(byte,byte,byte,byte)> px){
  var raw=new byte[h*(w*4+1)];int p=0;for(int y=0;y<h;y++){raw[p++]=0;for(int x=0;x<w;x++){var c=px(x,y);raw[p++]=c.Item1;raw[p++]=c.Item2;raw[p++]=c.Item3;raw[p++]=c.Item4;}}
  using var m=new MemoryStream();using(var z=new ZLibStream(m,CompressionLevel.Fastest,true))z.Write(raw);
  using var s=File.Create(f);s.Write(new byte[]{137,80,78,71,13,10,26,10});Chunk(s,"IHDR",BE(w).Concat(BE(h)).Concat(new byte[]{8,6,0,0,0}).ToArray());Chunk(s,"IDAT",m.ToArray());Chunk(s,"IEND",new byte[0]);}
}
public static class Extract{
 public static void Run(string src,string dst){
  Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);var mac=Encoding.GetEncoding(10000);
  var files=Directory.GetFiles(src).Where(x=>x.EndsWith(".rsc",StringComparison.OrdinalIgnoreCase)).ToList();
  var all=files.ToDictionary(f=>f,f=>NE.Read(f));
  var pals=all.SelectMany(k=>k.Value.Where(r=>r.TypeName=="RRGB").Select(r=>(f:k.Key,r))).ToList();
  var idx=new ConcurrentBag<string>();var err=new ConcurrentBag<string>();var cnt=new ConcurrentDictionary<string,int>();
  void C(string k,int n=1)=>cnt.AddOrUpdate(k,n,(_,v)=>v+n);
  Res Pal(string f,int id){
   var x=pals.Where(p=>p.f==f&&p.r.Id==id).Select(p=>p.r).FirstOrDefault()??pals.Where(p=>p.r.Id==id).Select(p=>p.r).FirstOrDefault();if(x!=null)return x;
   var n=Path.GetFileNameWithoutExtension(f);if(n.StartsWith("LockV")&&n.Length==6){int want=11000+n[5]-'1';x=pals.Where(p=>p.r.Id==want).Select(p=>p.r).FirstOrDefault();if(x!=null)return x;}
   return pals.Where(p=>p.f==f).OrderBy(p=>p.r.Id).Select(p=>p.r).FirstOrDefault()??pals.Where(p=>p.r.Id/1000==id/1000).OrderBy(p=>p.r.Id).Select(p=>p.r).FirstOrDefault()??pals.OrderBy(p=>p.r.Id==1209?0:1).Select(p=>p.r).First();}
  Parallel.ForEach(files,new ParallelOptions{MaxDegreeOfParallelism=3},f=>{var bn=Path.GetFileNameWithoutExtension(f);var root=Path.Combine(dst,bn);
   foreach(var r in all[f]){string Dir(string s){var d=Path.Combine(root,s);Directory.CreateDirectory(d);return d;}
    string note="";try{switch(r.TypeName){
     case "#15":continue;
     case "WAVE":{int n=Math.Min(r.Data.Length,BitConverter.ToInt32(r.Data,4)+8);if(Encoding.ASCII.GetString(r.Data,0,4)!="RIFF")throw new Exception("not RIFF");File.WriteAllBytes(Path.Combine(Dir("sounds"),r.Id+".wav"),r.Data[..n]);note=n+" bytes";break;}
     case "TEXT":{int n=Array.IndexOf(r.Data,(byte)0);if(n<0)n=r.Data.Length;var t=mac.GetString(r.Data,0,n).Replace("\r\n","\r").Replace("\r","\r\n");File.WriteAllText(Path.Combine(Dir("text"),r.Id+".txt"),t,new UTF8Encoding(false));note=n+" chars";break;}
     case "RRGB":{var d=Dir("palettes");var sb=new StringBuilder("index,r,g,b\r\n");for(int i=0;i<256;i++)sb.Append($"{i},{r.Data[i*6+1]},{r.Data[i*6+3]},{r.Data[i*6+5]}\r\n");File.WriteAllText(Path.Combine(d,r.Id+".csv"),sb.ToString());break;}
     case "LIPS":case "LIP2":case "LIP3":{int n=r.Data[4]|r.Data[5]<<8;int prev=0;var sb=new StringBuilder("time,mouth_shape\r\n");for(int i=0;i<n;i++){int o=8+i*6;int t=r.Data[o]|r.Data[o+1]<<8,m=r.Data[o+4]|r.Data[o+5]<<8;if(t<prev)throw new Exception($"time goes back at {i}");prev=t;sb.Append($"{t},{m}\r\n");}File.WriteAllText(Path.Combine(Dir("lipsync"),$"{r.Id}.{r.TypeName}.csv"),sb.ToString());note=n+" keys";break;}
     case "ASEQ":{var a=Aseq.Load(r.Data);if(a.Err!="")throw new Exception(a.Err);var pr=Pal(f,r.Id);var pd=pr.Data;var d=Dir("images");bool one=a.Frames.Count==1;var fd=one?d:Path.Combine(d,r.Id.ToString());Directory.CreateDirectory(fd);
       for(int i=0;i<a.Frames.Count;i++){var q=a.Frames[i];if(q.W==0||q.H==0)continue;Png.Save(Path.Combine(fd,one?r.Id+".png":$"{i:000}.png"),q.W,q.H,(x,y)=>{int k=y*q.W+x;int c=q.Px[k]*6;return q.On[k]?(pd[c+1],pd[c+3],pd[c+5],(byte)255):((byte)0,(byte)0,(byte)0,(byte)0);});C("image frames");}
       var sb=new StringBuilder("step,dx,dy,frame_or_command,checksum\r\n");int st=0;foreach(var c in a.Seqs[0])sb.Append($"{st++},{c.dx},{c.dy},{c.cmd},{c.arg&0xffff:x4}\r\n");File.WriteAllText(Path.Combine(fd,one?r.Id+".sequence.csv":"sequence.csv"),sb.ToString());for(int z=1;z<a.Seqs.Count;z++){sb.Clear();sb.Append("step,dx,dy,frame_or_command,checksum\r\n");st=0;foreach(var c in a.Seqs[z])sb.Append($"{st++},{c.dx},{c.dy},{c.cmd},{c.arg&0xffff:x4}\r\n");File.WriteAllText(Path.Combine(fd,(one?r.Id+".":"")+$"sequence_{z+1:00}.csv"),sb.ToString());}note=$"{a.Frames.Count} frames; {a.Seqs.Count} sequences; palette {pr.Id}";break;}
     case "NFNT":{var d=r.Data;int U(int o)=>d[o]|d[o+1]<<8;int hgt=U(14),row=U(24)*2;if(26+row*hgt>d.Length)throw new Exception("font strike size");File.WriteAllBytes(Path.Combine(Dir("fonts"),r.Id+".nfnt"),d);Png.Save(Path.Combine(Dir("fonts"),r.Id+".png"),row*8,hgt,(x,y)=>(d[26+y*row+x/8]>>(7-x%8)&1)!=0?((byte)0,(byte)0,(byte)0,(byte)255):((byte)255,(byte)255,(byte)255,(byte)255));note=$"height {hgt}, chars {U(2)}-{U(4)}";break;}
     default:File.WriteAllBytes(Path.Combine(Dir("other"),$"{r.Id}.{r.TypeName}.bin"),r.Data);break;}
     C(r.TypeName);idx.Add($"{bn},{r.TypeName},{r.Id},{r.Data.Length},{note}");}
    catch(Exception e){err.Add($"{bn} {r.TypeName} {r.Id}: {e.Message}");}}});
  File.WriteAllLines(Path.Combine(dst,"index.csv"),new[]{"archive,type,id,size,details"}.Concat(idx.OrderBy(x=>x,StringComparer.OrdinalIgnoreCase)));
  Console.WriteLine($"{Path.GetFileName(src)}: resources in={all.Sum(k=>k.Value.Count(r=>r.TypeName!="#15"))} out={idx.Count} errors={err.Count} "+string.Join(", ",cnt.Select(k=>k.Key+"="+k.Value)));foreach(var e in err.Take(12))Console.WriteLine("  "+e);
 }
}
