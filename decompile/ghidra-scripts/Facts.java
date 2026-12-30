import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.scalar.Scalar;
import java.io.*;
import java.util.*;
public class Facts extends GhidraScript {
  Memory mem; Listing L; FunctionManager fm;
  boolean code(Address a){ MemoryBlock b=mem.getBlock(a); return b!=null&&b.isExecute()&&b.isInitialized(); }
  Address ptr(Address a){ try{ return toAddr(mem.getInt(a)&0xffffffffL);}catch(Exception e){return null;} }
  boolean seh(Address a){ Instruction i=L.getInstructionAt(a); if(i==null||!i.getMnemonicString().equals("MOV"))return false; Instruction n=i.getNext(); return n!=null&&n.getMnemonicString().equals("JMP")&&i.getLength()==5; }
  boolean mk(Address a){ if(fm.getFunctionAt(a)!=null)return true; if(fm.getFunctionContaining(a)!=null)return false; if(L.getInstructionAt(a)==null){ if(L.getInstructionContaining(a)!=null)return false; new DisassembleCommand(a,null,true).applyTo(currentProgram,monitor);} if(L.getInstructionAt(a)==null)return false; return createFunction(a,null)!=null; }
  String q(String s){ StringBuilder b=new StringBuilder("\""); for(char c:s.toCharArray()){ if(c=='"'||c=='\\')b.append('\\').append(c); else if(c<32||c>126)b.append(' '); else b.append(c);} return b.append('"').toString(); }
  String str(Address a){ try{ StringBuilder b=new StringBuilder(); for(int i=0;i<80;i++){ int c=mem.getByte(a.add(i))&255; if(c==0)break; if(c<9||c>126)return null; b.append((char)c);} return b.length()>=2?b.toString():null;}catch(Exception e){return null;} }
  public void run() throws Exception {
    mem=currentProgram.getMemory(); L=currentProgram.getListing(); fm=currentProgram.getFunctionManager(); int made=0;
    // function pointers referenced from code
    List<Address> cand=new ArrayList<>();
    for(Function f: fm.getFunctions(true)) for(Instruction i: L.getInstructions(f.getBody(),true)) for(Reference r: i.getReferencesFrom()) if(!r.getReferenceType().isFlow()&&code(r.getToAddress())&&fm.getFunctionContaining(r.getToAddress())==null) cand.add(r.getToAddress());
    for(Address a:cand) if(!seh(a)&&fm.getFunctionAt(a)==null&&mk(a)) made++;
    // tables of code pointers in data
    Map<Address,List<Address>> tabs=new LinkedHashMap<>();
    for(MemoryBlock b: mem.getBlocks()){ if(b.isExecute()||!b.isInitialized()||b.getName().equals(".rsrc")||b.getName().equals("Headers"))continue; Address a=b.getStart(); a=a.add((4-(a.getOffset()&3))&3); List<Address> cur=null; Address st=null;
      while(a.compareTo(b.getEnd().subtract(3))<=0){ Address p=ptr(a); boolean ok=p!=null&&code(p)&&(fm.getFunctionAt(p)!=null||(L.getInstructionContaining(p)==null||L.getInstructionAt(p)!=null)&&fm.getFunctionContaining(p)==null&&!seh(p)&&(cur!=null||currentProgram.getReferenceManager().hasReferencesTo(a)));
        if(ok&&fm.getFunctionAt(p)==null){ ok=mk(p); if(ok)made++; }
        if(ok&&cur!=null&&currentProgram.getReferenceManager().hasReferencesTo(a)){ boolean w=false; for(Reference r:getReferencesTo(a)) if(fm.getFunctionContaining(r.getFromAddress())!=null) w=true; if(w){tabs.put(st,cur);cur=null;} }
        if(ok){ if(cur==null){cur=new ArrayList<>();st=a;} cur.add(p);} else if(cur!=null){tabs.put(st,cur);cur=null;}
        a=a.add(4);} if(cur!=null)tabs.put(st,cur); }
    PrintWriter w=new PrintWriter(new File(getScriptArgs()[0],currentProgram.getName()+".tables.txt"));
    for(Map.Entry<Address,List<Address>> e:tabs.entrySet()){ StringBuilder b=new StringBuilder(e.getKey().toString()); b.append('|'); for(Reference r:getReferencesTo(e.getKey())){Function g=fm.getFunctionContaining(r.getFromAddress()); if(g!=null)b.append(g.getEntryPoint()).append(' ');} b.append('|'); for(Address p:e.getValue())b.append(p).append(' '); w.println(b);} w.close();
    w=new PrintWriter(new File(getScriptArgs()[0],currentProgram.getName()+".facts.jsonl")); int n=0;
    for(Function f: fm.getFunctions(true)){ n++; LinkedHashSet<String> calls=new LinkedHashSet<>(),strs=new LinkedHashSet<>(),imps=new LinkedHashSet<>(),data=new LinkedHashSet<>(); StringBuilder ops=new StringBuilder(); int ni=0; long h=17;
      for(Instruction i: L.getInstructions(f.getBody(),true)){ ni++; if(ni<=14)ops.append(i.toString()).append("; "); h=h*31+i.getMnemonicString().hashCode(); for(int k=0;k<i.getNumOperands();k++){h=h*31+i.getOperandType(k); Scalar sc=i.getScalar(k); if(sc!=null&&!code(toAddr(sc.getUnsignedValue()))&&mem.getBlock(toAddr(sc.getUnsignedValue()))==null)h=h*31+sc.getUnsignedValue();}
        for(Reference r:i.getReferencesFrom()){ Address t=r.getToAddress(); if(t.isExternalAddress()){Symbol s=getSymbolAt(t); if(s!=null)imps.add(s.getName());continue;} Function g=fm.getFunctionAt(t); if(g!=null){ if(g.isThunk()&&g.getThunkedFunction(true).isExternal())imps.add(g.getThunkedFunction(true).getName()); calls.add(t.toString()); continue;}
          for(Reference r2: currentProgram.getReferenceManager().getReferencesFrom(t)) if(r2.getToAddress().isExternalAddress()){Symbol s=getSymbolAt(r2.getToAddress()); if(s!=null)imps.add(s.getName());}
          if(mem.getBlock(t)!=null&&!code(t)){ String x=str(t); if(x==null){Address p=ptr(t); if(p!=null&&mem.getBlock(p)!=null&&!code(p)){x=str(p);}} if(x!=null&&x.length()>2)strs.add(x); data.add(t.toString()); } } }
      StringBuilder b=new StringBuilder("{\"a\":\""+f.getEntryPoint()+"\",\"n\":"+q(f.getName())+",\"src\":\""+f.getSymbol().getSource()+"\",\"size\":"+f.getBody().getNumAddresses()+",\"ni\":"+ni+",\"h\":\""+Long.toHexString(h)+"\",\"thunk\":"+(f.isThunk()?q(f.getThunkedFunction(true).getName()):"null")+",\"conv\":"+q(""+f.getCallingConventionName())+",\"np\":"+f.getParameterCount()+",\"purge\":"+f.getStackPurgeSize());
      String[] ks={"calls","strs","imps","data"}; List<LinkedHashSet<String>> vs=Arrays.asList(calls,strs,imps,data); for(int k=0;k<4;k++){b.append(",\""+ks[k]+"\":["); int j=0; for(String x:vs.get(k)){ if(j++>0)b.append(','); b.append(q(x)); if(j>60)break;} b.append(']');}
      b.append(",\"ops\":"+q(ops.toString())+"}"); w.println(b); }
    w.close(); println("FACTS functions="+n+" created="+made+" tables="+tabs.size());
  }
}
