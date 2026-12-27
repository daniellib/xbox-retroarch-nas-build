import sys,os
root,txt=sys.argv[1],open(sys.argv[2],encoding='utf-8').read().replace('\r\n','\n')
if txt.endswith('\n'): txt=txt[:-1]
files=[]
for l in txt.split('\n'):
    k=l.lstrip()
    if k.startswith('@@@ '): files.append((k[4:].strip(),[]))
    elif k.startswith('@ '): files[-1][1].append((*map(int,k.split()[1:3]),[]))
    else: files[-1][1][-1][2].append(l)
for f,ch in files:
    p=os.path.join(root,f); old=open(p,'rb').read() if os.path.exists(p) else b''
    crlf=b'\r\n' in old
    L=old.replace(b'\r\n',b'\n').decode('utf-8','surrogateescape').split('\n') if old else []
    for a,b,n in reversed(ch): L[a-1:b]=n
    s='\n'.join(L)
    open(p,'wb').write((s.replace('\n','\r\n') if crlf else s).encode('utf-8','surrogateescape'))
    print(f,len(ch))
