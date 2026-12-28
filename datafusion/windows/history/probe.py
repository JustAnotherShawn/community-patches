import datafusion as df, json
from importlib.metadata import version
ctx=df.SessionContext()
print('Package',version('datafusion'))
def run(query):
 return [row for batch in ctx.sql(query).collect() for row in batch.to_pylist()]
try: print(run('select version() as version'))
except Exception as e: print('no version function')
base=[4294967301]*3+[4294967295]*2
sets=[('small',[4,12,12],2),('same',[12,12,12],2),('clean',[12,12],2),('large',[1e20,1,2,3,4,5],5),('clean5',[1,2,3,4,5],5),('main',[5,5,5,-1,-1]+base*2,5),('ctrl',base*3,5)]
for name,vals,width in sets:
 rows=', '.join(f'({i}, CAST({v} AS DOUBLE))' for i,v in enumerate(vals))
 frame=f'OVER (ORDER BY i ROWS BETWEEN {width-1} PRECEDING AND CURRENT ROW)'
 q=f'SELECT i, VAR_POP(q) {frame} AS v, STDDEV_POP(q) {frame} AS sd FROM (VALUES {rows}) AS s(i,q) ORDER BY i'
 try: print(name,run(q)[-1])
 except Exception as e: print(name,str(e)[:200])
for func in ['corr','covar_pop','regr_slope']:
 for name,rows in [('with_prefix','(0, CAST(1e9 AS DOUBLE), CAST(1e9 AS DOUBLE)), '),('fresh','')]:
  q=f'SELECT i,{func}(y,x) OVER (ORDER BY i ROWS BETWEEN 1 PRECEDING AND CURRENT ROW) AS m FROM (VALUES {rows}(1,CAST(1 AS DOUBLE),CAST(4 AS DOUBLE)), (2,CAST(2 AS DOUBLE),CAST(2 AS DOUBLE))) AS t(i,x,y) ORDER BY i'
  try: print(name,func,run(q)[-1])
  except Exception as e: print(func,str(e)[:160]);break
