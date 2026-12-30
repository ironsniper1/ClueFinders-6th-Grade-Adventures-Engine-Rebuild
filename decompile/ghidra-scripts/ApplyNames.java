// Applies a recovered-name list to the open program.
// Argument 0: folder holding <program>.tsv (address, name, confidence, evidence) and <program>.tables.tsv (address, class)
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
public class ApplyNames extends GhidraScript {
  Namespace space(String[] p, int n) throws Exception {
    SymbolTable st=currentProgram.getSymbolTable(); Namespace ns=currentProgram.getGlobalNamespace();
    for(int i=0;i<n;i++) ns=st.getOrCreateNameSpace(ns,p[i],SourceType.USER_DEFINED);
    return ns;
  }
  public void run() throws Exception {
    Path dir=Paths.get(getScriptArgs()[0]); String prog=currentProgram.getName();
    int ok=0,missing=0,failed=0,tables=0;
    for(String l: Files.readAllLines(dir.resolve(prog+".tsv"),StandardCharsets.UTF_8)){
      String[] c=l.split("\t",-1); if(c.length<4)continue;
      Function f=getFunctionAt(toAddr(c[0]));
      if(f==null){missing++;println("NO FUNCTION AT "+c[0]);continue;}
      try{
        String[] p=c[1].split("::");
        for(int i=0;i<p.length;i++) p[i]=p[i].replaceAll("\\s+","_");
        f.getSymbol().setNameAndNamespace(p[p.length-1],space(p,p.length-1),SourceType.USER_DEFINED);
        f.setComment("Recovered name, confidence "+c[2]+": "+c[3]);
        ok++;
      }catch(Exception e){failed++;println("FAILED "+l+" : "+e);}
    }
    Path t=dir.resolve(prog+".tables.tsv");
    if(Files.exists(t)) for(String l: Files.readAllLines(t,StandardCharsets.UTF_8)){
      String[] c=l.split("\t"); if(c.length<2)continue;
      try{ createLabel(toAddr(c[0]),"vtable_"+c[1].replaceAll("[^A-Za-z0-9_]","_")+"_"+c[0],true,SourceType.USER_DEFINED); tables++; }catch(Exception e){println("TABLE "+l+" : "+e);}
    }
    println("NAMED ok="+ok+" missing="+missing+" failed="+failed+" tables="+tables);
  }
}
