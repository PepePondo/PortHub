# In-place edit of BuildSettings in globalgamemanagers (same byte length; a full UnityPy re-save corrupts the file).
# usage: patch_buildsettings.py <globalgamemanagers> key=value ...
import sys,UnityPy
p=sys.argv[1]; env=UnityPy.load(p)
kv=dict(a.split('=',1) for a in sys.argv[2:])
raw=open(p,'rb').read(); out=bytearray(raw)
for o in env.objects:
    if o.type.name!='BuildSettings': continue
    old=o.get_raw_data(); t=o.read_typetree()
    for k,v in kv.items():
        cur=t[k]; t[k]=(v.lower()=='true') if isinstance(cur,bool) else type(cur)(v); print(k,cur,'->',t[k])
    new=o.save_typetree(t)
    assert len(new)==len(old)
    i=raw.find(old); assert i>=0 and raw.find(old,i+1)<0
    out[i:i+len(old)]=new
open(p,'wb').write(out); print('changed bytes',sum(a!=b for a,b in zip(raw,out)))
