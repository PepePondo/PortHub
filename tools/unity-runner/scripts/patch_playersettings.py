"""Edit PlayerSettings fields of a Unity globalgamemanagers file in place (no re-layout of the file).
usage: patch_playersettings.py IN OUT key=value ...   (values: int or true/false)"""
import sys,UnityPy
src,dst=sys.argv[1],sys.argv[2]
edits={}
for kv in sys.argv[3:]:
    k,v=kv.split('=',1); edits[k]=(v=='true') if v in('true','false') else int(v)
data=bytearray(open(src,'rb').read())
e=UnityPy.load(src)
for o in e.objects:
    if o.type.name!='PlayerSettings': continue
    raw=bytes(o.get_raw_data())
    t=o.read_typetree()
    for k,v in edits.items():
        assert k in t, k
        print(k, t[k], '->', v); t[k]=v
    new=o.save_typetree(t)
    assert len(new)==len(raw), (len(new),len(raw))
    start=o.byte_start
    assert bytes(data[start:start+len(raw)])==bytes(raw)
    data[start:start+len(raw)]=new
    print('changed bytes:', sum(a!=b for a,b in zip(raw,new)))
open(dst,'wb').write(data)
