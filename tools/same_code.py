"""Did a change alter the compiled code? tools/same_code.py OLD_SRC BUILD_DIR, from the repository.

Compiles every changed file of src/ as it was (OLD_SRC, a copy of src/) and as it is, with the flags of BUILD_DIR (a build of
the hook DLL), and lists the functions whose machine code differs. A change of notation (a field for an offset, a variable for
an address) must leave none, or only ones that can be explained. Variables made with RE_VAR are given their addresses back
first: the compiler treats a named variable differently from a fixed address.
"""
import collections,difflib,json,shutil,shlex,subprocess,re,os,sys,tempfile
from concurrent.futures import ThreadPoolExecutor
SHOW=sys.argv[3] if len(sys.argv)>3 else ''
R=os.getcwd(); OLD=os.path.abspath(sys.argv[1]); T=tempfile.mkdtemp(); NEW=T+'/src'; WAS=T+'/old'
def addresses(src,dst):
    shutil.copytree(src,dst)
    for d,_,fs in os.walk(dst):
        for f in fs:
            if f[-2:] in('.c','.h') and f!='hook.h':
                s=open(d+'/'+f,errors='replace').read(); n=re.sub(r'^RE_VAR_DATA\(.*?^[^\n]*\);$|^RE_VAR_DEF\([^\n]*','',s,flags=re.M|re.S)
                n=re.sub(r'^RE_VAR\((0x\w+), (.*)\[\w+\], (\w+)\);',r'#undef \3\n#define \3 RE_ARRAY(\1, __typeof__(\2))',n,flags=re.M)   # as before: no known length
                n=re.sub(r'^RE_VAR\((0x\w+), (.*), (\w+)\);',r'#undef \3\n#define \3 RE_GLOBAL(\1, __typeof__(\2))',n,flags=re.M)
                if n!=s: open(d+'/'+f,'w').write(n)
addresses('src',NEW); addresses(OLD,WAS)
db={c['file']:c for c in json.load(open(sys.argv[2]+'/compile_commands.json')) if c['file'].startswith(R+'/src/') and c['file'].endswith('.c')}
def code(c,new,tag):
    a=shlex.split(c['command'])
    a=[x.replace(R+'/src',NEW if new else WAS) for x in a]
    o=f"{T}/{tag}.o"; a[a.index('-o')+1]=o
    # line numbers in asserts and debug data are not code
    r=subprocess.run(a+['-g0','-w'],cwd=c['directory'],capture_output=True,text=True)
    if r.returncode: return None,r.stderr[:300]
    d=subprocess.run(['i686-w64-mingw32-objdump','-dr','--no-show-raw-insn',o],capture_output=True,text=True).stdout
    ro=b''    # constants and strings: compare what they hold, not where the compiler put them
    for l in subprocess.run(['i686-w64-mingw32-objdump','-s','-j','.rdata',o],capture_output=True,text=True).stdout.split('\n'):
        m=re.match(r' [0-9a-f]{4,} ((?:[0-9a-f]{2,8} ){1,4})',l)
        if m: ro+=bytes.fromhex(m[1].replace(' ',''))
    def held(q,i):
        k=int(q[2],16); k=k-(1<<32) if k>>31 else k
        if not 0<=k<len(ro): return q[0]
        e=ro.find(b'\0',k); return q[1]+'{'+(ro[k:e][:60].decode('latin1') if '$' in q[1] and e>k else ro[k:k+(8 if i.split()[0][-1]=='l' and i[0]=='f' else 4)].hex())+'}'
    f={};n=None
    for l in d.split('\n'):
        m=re.match(r'[0-9a-f]+ <(.*)>:',l)
        if m: n=m[1]; f[n]=[]; continue
        m=re.search(r'dir32\s+_?re_var_0x([0-9A-Fa-f]+)',l,re.I)
        if m and f.get(n):      # address of a moved variable: put it into the instruction, as the linker does
            b=int(m[1],16); p=f[n][-1]
            f[n][-1]=re.sub(r'(?<![\w])\$?0x([0-9a-f]+)(?=\(|$|,)',lambda q:('$' if q[0][0]=='$' else '')+hex(int(q[1],16)+b),p,count=1); continue
        if re.search(r'dir32\s+\.rdata',l) and n and f[n]:
            if 'jmp' in f[n][-1]: continue
            f[n][-1]=re.sub(r'(?<![\w])(\$?)0x([0-9a-f]+)(?=\(|$|,)',lambda q:held(q,f[n][-1]),f[n][-1],count=1); continue
        if n and '\t' in l:
            i=re.sub(r'^\s*[0-9a-f]+:\s*','',l).strip()
            i=re.sub(r'\b[0-9a-f]+ <([^>+]*)(\+0x[0-9a-f]+)?>',r'<\1>',i)
            i=re.sub(r'^jmp +\*0x[0-9a-f]+\(','jmp *table(',i)
            if not re.match(r'(nop|xchg +%ax,%ax|lea +(%\w+:)?0x0\(%esi)',i): f[n].append(i)
    return {k:v for k,v in f.items() if 'hookreg' not in k},''
def one(p):
    k=re.sub(r'\W','_',p[len(R):]); a,e1=code(db[p],False,k+'_o'); b,e2=code(db[p],True,k+'_n')
    if a is None or b is None: return p,None,e1 or e2,0
    d=[n for n in b if a.get(n)!=b[n]]
    if SHOW:
        for n in d:
            if SHOW in n: print('\n'.join(difflib.unified_diff(a.get(n,[]),b[n],n+' before','after',lineterm='',n=2)))
    return p,[n for n in d if a.get(n) is None or loose(a[n])!=loose(b[n])],len(b),len(d)
# the same work with other registers, stack places or in another order
def loose(f):
    r=collections.Counter()
    for i in f:
        i=re.sub(r'%(e?[abcd][xhl]|e?[sd]i|e?bp|[abcd][hl])\b','%r',i); i=re.sub(r'-?(0x[0-9a-f]+)?\((%esp|%r)(,%r(,\d)?)?\)',lambda m:'M' if m[2]=='%esp' else (m[1] or '')+'(R)',i)
        o=i.split()[0]
        if o in ('mov','push','pop','lea','jmp','xor','test','cmp','movl','add','sub','movzwl','movzbl','leave') or o[0]=='j':
            i=' '.join(re.findall(r'\$?0x[0-9a-f]{5,}|(?:0x[0-9a-f]+)\(R\)|<[^>]*>',i))    # only what it refers to, with the field's offset
            if not i: continue
        r[i]+=1
    return r
ch=[p for p in db if not os.path.exists(OLD+p[len(R)+4:]) or open(p,'rb').read()!=open(OLD+p[len(R)+4:],'rb').read()]
tot=same=near=0
with ThreadPoolExecutor(3) as ex:
    for p,d,n,k in ex.map(one,ch):
        if d is None: print(p[len(R)+5:],'ERROR',n); continue
        tot+=n; same+=n-k; near+=k-len(d); print(f"{p[len(R)+5:]}: {n-k}/{n} identical, {k-len(d)} only in registers or order; differ: {' '.join(d[:60])}")
shutil.rmtree(T)
print(tot,'functions,',same,'identical,',near,'more differ only in registers or order')
