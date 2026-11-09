"""manual-pulldowns A/B summary: python summarize.py RUNS_DIR TAG
Reads RUNS_DIR/TAG_<script>.log (deck viewer --pos-trace 1 runs of the f*_*.txt scripts here) and prints, per script, the
last trick's takeoff node, the board-reversed state at the takeoff (ANIM 'board flipped' = Processed2468 bit 20), the deck
horizontal speed before the trick / at the pop / 3 ticks into the air / 10 ticks after landing, and for *_lsfwd the
landing+10 speed minus the matching *_ls0 run (= the pull-down push)."""
import re,sys,glob,os,math
runs=sys.argv[1];tag=sys.argv[2]
rows={}
for p in sorted(glob.glob(os.path.join(runs,tag+'_f*.log'))):
    n=os.path.basename(p)[len(tag)+1:-4]
    L=open(p,errors='replace').read().splitlines()
    pos={};flipped=0;fl_at={};pops=[];take=[];lands=[]
    for l in L:
        m=re.match(r'POS tick (\d+) \| deck \S+ velocity ([-\de.]+),([-\de.]+),([-\de.]+) forward ([-\de.]+),([-\de.]+),([-\de.]+)',l)
        if m:
            t=int(m.group(1));pos[t]=(float(m.group(2)),float(m.group(4)),float(m.group(5)),float(m.group(7)));continue
        m=re.match(r'ANIM tick (\d+) board (flipped|unflipped)',l)
        if m: flipped=1 if m.group(2)=='flipped' else 0
        m=re.match(r'ANIM tick (\d+) phys \d+ .*?(Trick\.\w+\.\w+\.Takeoff\.\w+)',l)
        if m: take.append((int(m.group(1)),m.group(2),flipped))
        m=re.match(r'GRAPH_SKATER pop at tick (\d+): strength ([-\de.]+) velocity y ([-\de.]+)',l)
        if m: pops.append((int(m.group(1)),float(m.group(3))))
        m=re.match(r'STATE tick (\d+): 201 KnownAir -> (\d+)',l)
        if m: lands.append(int(m.group(1)))
        if l.startswith('SCRIPT_DONE'): done=l
    if not take or not pops: rows[n]=None;continue
    t0,node,fl=take[-1];tp=pops[-1][0]
    tl=[x for x in lands if x>tp];tl=tl[0] if tl else None
    def hs(t):
        v=pos.get(t);return math.hypot(v[0],v[1]) if v else float('nan')
    # push direction: change of deck horizontal velocity along/against deck forward between launch-1 and launch+3
    rows[n]=dict(node=node[6:],flip=fl,s0=hs(t0-1),sl=hs(tl+10) if tl else float('nan'),vy=pops[-1][1],
                 s_air=hs(tp+3),s_pre=hs(tp-1),land=tl,launches=len(pops))
for n,r in rows.items():
    if r is None: print('%-26s NO POP'%n);continue
    base=rows.get(n.replace('lsfwd','ls0'))
    d=r['sl']-base['sl'] if base and n.endswith('lsfwd') else float('nan')
    print('%-26s %-40s flip %d | speed before trick %.3f, at pop %.3f, air+3 %.3f, landing+10 %.3f | vy %.2f | fwd-vs-neutral %+.3f'%(n,r['node'],r['flip'],r['s0'],r['s_pre'],r['s_air'],r['sl'],r['vy'],d))
