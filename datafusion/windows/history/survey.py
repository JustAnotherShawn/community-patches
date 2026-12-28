import datafusion, pyarrow as pa, math, collections
from importlib.metadata import version
ctx=datafusion.SessionContext()
table=pa.table({k:pa.array(c,type=pa.int64()) for k,c in zip(('p','i','q'),zip(*[(100*(a-1)+b, i, q) for a in range(1,101) for b in range(1,101) for i,q in enumerate((a,b,b))]))})
ctx.register_record_batches("t",[table.to_batches()])
def last(sql):
 return {row['p']:(row['v'],row['sd']) for batch in ctx.sql(sql).collect() for row in batch.to_pylist() if row['i']==2}
q='SELECT p,i,VAR_POP(q) OVER (PARTITION BY p ORDER BY i ROWS BETWEEN 1 PRECEDING AND CURRENT ROW) AS v, STDDEV_POP(q) OVER (PARTITION BY p ORDER BY i ROWS BETWEEN 1 PRECEDING AND CURRENT ROW) AS sd FROM t'
r=last(q)
control=last(q+' WHERE i>0')
assert len(r)==len(control)==10000 and set(control.values())=={(0.,0.)}
assert all(math.isnan(sd) if v<0 else math.sqrt(v)==sd for v,sd in r.values())
print('DF Python',version('datafusion'), 'control',len(control),'all zero. Sliding',collections.Counter('zero' if v==0 else 'negative' if v<0 else 'positive' for v,s in r.values()))
print('NaN sd',sum(math.isnan(s) for v,s in r.values()),'max sd',max(s for v,s in r.values() if math.isfinite(s)))
print('examples',sorted(((p-1)//100+1,(p-1)%100+1,v,s) for p,(v,s) in r.items() if v!=0)[:4])
