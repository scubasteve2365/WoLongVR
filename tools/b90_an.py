import json, numpy as np
R=[json.loads(l) for l in open('scores.jsonl')]
pr=[r for r in R if r['mode']=='pair']; sq=[r for r in R if r['mode']=='seq']
ctl=[r for r in pr if r['label'].endswith(' ctl')]
print('control max |B-A| dB', max(abs(r['B_'+k]-r['A_'+k]) for r in ctl for k in ('all','char','branch','charedge','branchedge')))
ks=('all','char','branch','charedge','branchedge')
print('PAIRS B-A dB (positive = edge colour better), and off>24 %% A->B')
for grp in ('bal w1','bal w3','up w1','up w3','ALL'):
  rows=[r for r in pr if not r['label'].endswith(' ctl') and (grp=='ALL' or r['label'].startswith(grp))]
  print(grp, len(rows), ' | '.join('%s %+.3f (%.2f->%.2f)'%(k,np.mean([r['B_'+k]-r['A_'+k] for r in rows]),np.mean([r['Aoff_'+k] for r in rows]),np.mean([r['Boff_'+k] for r in rows])) for k in ks))
for m in ('still','sway','spinr','spinl'):
  rows=[r for r in pr if r['label'].endswith(' '+m)]
  print(m, ' | '.join('%s %+.3f min %+.3f'%(k,np.mean([r['B_'+k]-r['A_'+k] for r in rows]),np.min([r['B_'+k]-r['A_'+k] for r in rows])) for k in ks))
print('SEQ branch shimmer (rebuilt/drawn) and detail, e0 vs e1')
for grp in ('bal w1','bal w3','up w1','up w3'):
  for ec in ('e0','e1'):
    rows=[r for r in sq if r['label'].startswith(grp+' '+ec)]
    sh=[r[e]['shimmer'] for r in rows for e in 'LR' if r[e]['shimmer']]; de=[r[e]['detail'] for r in rows for e in 'LR' if r[e]['detail']]
    print(grp,ec,'shimmer %.3f detail %.3f n %d'%(np.mean(sh),np.mean(de),len(rows)))
for ec in ('e0','e1'):
  for m in ('sway','spinr','spinl'):
    rows=[r for r in sq if (' '+ec+' '+m) in r['label']]
    print(ec,m,'shimmer %.3f'%np.mean([r[e]['shimmer'] for r in rows for e in 'LR']))
