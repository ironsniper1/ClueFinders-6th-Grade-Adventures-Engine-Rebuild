import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.util.*;
public class ExportC extends GhidraScript {
  public void run() throws Exception {
    File out=new File(getScriptArgs()[0],currentProgram.getName()); out.mkdirs();
    // two decompilers share the work; results are kept in function order
    List<Function> fs=new ArrayList<>(); for(Function f: currentProgram.getFunctionManager().getFunctions(true))fs.add(f); String[] bodies=new String[fs.size()],errs=new String[fs.size()]; java.util.concurrent.atomic.AtomicInteger next=new java.util.concurrent.atomic.AtomicInteger(); Thread[] ts=new Thread[2];
    for(int k=0;k<ts.length;k++){ ts[k]=new Thread(()->{ DecompInterface d=new DecompInterface(); d.setOptions(new DecompileOptions()); d.toggleCCode(true); d.openProgram(currentProgram); int i; while((i=next.getAndIncrement())<fs.size()&&!monitor.isCancelled()){ DecompileResults r=d.decompileFunction(fs.get(i),120,monitor); if(r!=null&&r.decompileCompleted()&&r.getDecompiledFunction()!=null)bodies[i]=r.getDecompiledFunction().getC(); else errs[i]=r==null?"":r.getErrorMessage(); } d.dispose(); }); ts[k].start(); } for(Thread x:ts)x.join();
    PrintWriter c=new PrintWriter(new File(out,"all.c"),"UTF-8"); PrintWriter h=new PrintWriter(new File(out,"functions.csv"),"UTF-8"); PrintWriter st=new PrintWriter(new File(out,"strings.txt"),"UTF-8");
    h.println("address,name,size,library,callers,callees,decompiled");
    int ok=0,bad=0;
    for(int q=0;q<fs.size();q++){ Function f=fs.get(q); String body=bodies[q];
      boolean lib=f.getSymbol().getSource()==SourceType.ANALYSIS && !f.getName().startsWith("FUN_");
      StringBuilder ca=new StringBuilder(); int n=0; for(Function g:f.getCallingFunctions(monitor)){ if(n++<12) ca.append(g.getName()).append(' ');}
      c.println("// ==== "+f.getEntryPoint()+"  "+f.getName(true)+"  size="+f.getBody().getNumAddresses()+(lib?"  [library]":"")+"  callers: "+ca);
      if(body!=null){c.println(body);ok++;} else {c.println("// DECOMPILE FAILED: "+errs[q]);bad++;}
      h.println(f.getEntryPoint()+",\""+f.getName(true)+"\","+f.getBody().getNumAddresses()+","+lib+","+n+","+f.getCalledFunctions(monitor).size()+","+(body!=null));
    }
    DataIterator di=currentProgram.getListing().getDefinedData(true);
    while(di.hasNext()){ Data x=di.next(); if(x.hasStringValue()){ StringBuilder b=new StringBuilder(); for(Reference rf: getReferencesTo(x.getAddress())){Function g=getFunctionContaining(rf.getFromAddress()); b.append(g==null?rf.getFromAddress().toString():g.getName()).append(' ');} st.println(x.getAddress()+"\t"+x.getDefaultValueRepresentation()+"\t"+b);} }
    c.close();h.close();st.close(); println("EXPORTED ok="+ok+" failed="+bad);
  }
}
