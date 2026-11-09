"""TU3 recordings (TU3Trace *.trace.tsv with proc_2468 / proc_2484 / com_v columns): for every PrepareJump tick (Processed2468
bit 21) that leads to a launch, print TrickFromManual (2484 bit 0x800), board reversed (2468 bit 20 at the launch), the left
stick at PrepareJump and the change from the deck's ground velocity (4 ticks before PrepareJump) to the skater COM velocity
3..7 ticks into the air, split along / across the travel direction; then group means by stick direction and board state.
Usage: python tu3_launch_push.py TRACE.tsv [...]  (supporting evidence only: the COM also carries body lean)."""
import sys,math,statistics as st
cols=['tick','lx','ly','phys','vx','vy','vz','proc_2468','proc_2484','com_vx','com_vz','yaw_deg']
def num(s):
    try: return float(s)
    except: return float('nan')
def hx(s):
    try: return int(s,16)
    except: return 0
res=[]
for p in sys.argv[1:]:
    fh=open(p,errors='replace');h=fh.readline().rstrip('\n').split('\t')
    if any(c not in h for c in cols): continue
    ix=[h.index(c) for c in cols];R=[]
    for l in fh:
        row=l.rstrip('\n').split('\t')
        if len(row)<=max(ix): continue
        v=[row[k] for k in ix]
        try: t=int(v[0])
        except: continue
        R.append(dict(t=t,lx=num(v[1])/32767,ly=num(v[2])/32767,ph=v[3],vx=num(v[4]),vz=num(v[6]),f68=hx(v[7]),f84=hx(v[8]),cvx=num(v[9]),cvz=num(v[10]),yaw=num(v[11])))
    i=0
    while i<len(R):
        if R[i]['f68']&0x200000 and R[i]['ph'] not in ('200','201'):
            j=i
            while j<len(R) and j<i+40 and R[j]['ph'] not in('200','201'): j+=1
            if j>=len(R)-12 or j>=i+40 or i<4: i+=1; continue
            tfm=any(R[k]['f84']&0x800 for k in range(i,j+1))
            flip=(R[j-1]['f68']>>20)&1
            b=[R[k] for k in range(i-4,i)]
            a=[R[k] for k in range(j+3,j+8) if R[k]['ph'] in('200','201')]
            if len(a)<3: i=j;continue
            vb=(st.mean(x['vx'] for x in b),st.mean(x['vz'] for x in b))
            va=(st.mean(x['cvx'] for x in a),st.mean(x['cvz'] for x in a))
            sb=math.hypot(*vb)
            if sb>1.0:
                d=(vb[0]/sb,vb[1]/sb);dv=(va[0]-vb[0],va[1]-vb[1])
                fwd=dv[0]*d[0]+dv[1]*d[1];side=dv[0]*d[1]-dv[1]*d[0]
                res.append((p[-16:-10],R[i]['t'],int(tfm),flip,R[i]['lx'],R[i]['ly'],sb,fwd,side))
            i=j;continue
        i+=1
for r in res: print('%s PJ %6d TFM %d flip %d LS %5.2f %5.2f | speed %5.2f | air-ground dv fwd %+.3f side %+.3f'%r)
print('--- groups (mean fwd, mean side, n)')
def grp(name,f):
    g=[r for r in res if f(r)]
    if g: print('%-34s fwd %+.3f side %+.3f n %d'%(name,st.mean(r[7] for r in g),st.mean(r[8] for r in g),len(g)))
for flip in (0,1):
    grp('LS neutral flip %d'%flip,lambda r:abs(r[4])<0.1 and abs(r[5])<0.1 and r[3]==flip)
    grp('LS right(lx>0.5) flip %d'%flip,lambda r:r[4]>0.5 and r[3]==flip)
    grp('LS left(lx<-0.5) flip %d'%flip,lambda r:r[4]<-0.5 and r[3]==flip)
    grp('LS fwd(ly>0.5) flip %d'%flip,lambda r:r[5]>0.5 and r[3]==flip)
