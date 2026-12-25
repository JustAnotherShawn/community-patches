import csv,statistics as st,sys
rows=list(csv.DictReader(open(sys.argv[1])))
for n in range(2,11):
 d={(int(r['round']),int(r['offset']),int(r['stride'])):int(r['elapsed_ns']) for r in rows if int(r['workers'])==n}
 assert len(d)==120
 print(n, 'threads: median microseconds for 256,64,shifted 64,128', [round(st.median(d[i,o,s] for i in range(30))/1000,1) for o,s in ((0,256),(0,64),(64,64),(0,128))])
 print('paired 128 speedup over 64 (%) quartiles',list(map(lambda x:round(x,2),st.quantiles([100*(d[i,0,64]/d[i,0,128]-1) for i in range(30)]))))
 savings=[100*(1-d[i,0,128]/d[i,0,64]) for i in range(30)]
 print('median time saved (%)',round(st.median(savings),1),'128 B wins',sum(x>0 for x in savings),'of',len(savings))
