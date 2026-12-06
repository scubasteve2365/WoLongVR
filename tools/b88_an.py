import json, numpy as np, collections
R=[json.loads(l) for l in open('scores.jsonl')]
seq=[r for r in R if r['mode']=='seq']; pr=[r for r in R if r['mode']=='pair']
print('PULSE (rebuilt/drawn detail, mean of both eyes) and steady (lower better)')
for dl in ('bal','up'):
  for ws in ('1','3'):
    for f in ('0','3','1'):
      rows=[r for r in seq if r['label'].startswith(f'{dl} w{ws} f{f} ')]
      out=[]
      for a in ('ground','foliage','character'):
        p=np.mean([r[e][a]['pulse'] for r in rows for e in 'LR' if a in r[e]]); s=np.mean([r[e][a]['steady'] for r in rows for e in 'LR' if a in r[e]])
        out.append('%s %.3f/%.3f'%(a[:4],p,s))
      sh=np.mean([r[e]['shimmer'] for r in rows for e in 'LR' if r[e]['shimmer']])
      print(dl,'w'+ws,'f'+f,' '.join(out),'shim %.3f'%sh, 'n',len(rows))
print('PER MOTION pulse ground/fol/char, all combos')
for f in ('0','3','1'):
  for m in ('sway','slide','spinr','spinl'):
    rows=[r for r in seq if r['label'].endswith(f' f{f} {m}')]
    print('f'+f,m,' '.join('%.3f'%np.mean([r[e][a]['pulse'] for r in rows for e in 'LR' if a in r[e]]) for a in ('ground','foliage','character')))
print('ERROR GUARD dB: B - A (B filter F, A Soft)')
for f in ('0','3','1'):
  for k in ('all','ground','foliage','character'):
    d=[r['B_'+k]-r['A_'+k] for r in pr if f' f{f} ' in r['label']]
    print('f'+f,k,'mean %+.3f min %+.3f'%(np.mean(d),np.min(d)))
  print('  A_all mean %.2f dB'%np.mean([r['A_all'] for r in pr if f' f{f} ' in r['label']]))
