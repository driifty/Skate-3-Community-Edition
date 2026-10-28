# SPDX-License-Identifier: GPL-3.0-only
"""Conservative literal-call index of decoded Lua5.1 instructions; not control-flow execution."""
def calls(proto,path='root'):
 regs={};result=[];constants=proto['constants'];instructions=proto['instructions'];branched=any(i['op'] in ('JMP','EQ','LT','LE','TEST','TESTSET','FORLOOP','TFORLOOP') for i in instructions)
 def rk(n):return constants[n-256] if n>=256 else regs.get(n,{'unknown_register':n})
 for i in instructions:
  op=i['op'];dst=i['A'];b=i['B'];c=i['C']
  if op=='GETGLOBAL':regs[dst]={'symbol':constants[i['Bx']]}
  elif op=='GETTABLE':
   base=regs.get(b,{});key=rk(c);regs[dst]={'symbol':base['symbol']+'.'+key} if isinstance(base,dict) and 'symbol' in base and isinstance(key,str) else {'unknown_register':dst}
  elif op=='LOADK':regs[dst]=constants[i['Bx']]
  elif op=='LOADBOOL':regs[dst]=bool(b)
  elif op=='MOVE':regs[dst]=regs.get(b,{'unknown_register':b})
  elif op=='LOADNIL':
   for n in range(dst,b+1):regs[n]=None
  elif op=='CALL':
   fn=regs.get(dst,{});name=fn.get('symbol') if isinstance(fn,dict) else None
   if name:result.append({'call':name,'args':[regs.get(n,{'unknown_register':n}) for n in range(dst+1,dst+b)] if b else [],'pc':i['pc'],'prototype':path,'has_control_flow':branched})
   regs[dst]={'call_result':name or 'unknown'}
  elif op not in ('RETURN','SETGLOBAL','SETTABLE','CLOSURE','CLOSE','JMP','TEST','EQ','LT','LE'):
   regs[dst]={'unknown_register':dst}
 for n,child in enumerate(proto['prototypes']):result+=calls(child,path+'/'+str(n))
 return result
