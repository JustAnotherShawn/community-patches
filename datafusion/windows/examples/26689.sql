@nested s 1 0 3 4 list 1 0 1 k
;;
SELECT i, c, rank() OVER (ORDER BY k), dense_rank() OVER (ORDER BY k),
 count(*) OVER (ORDER BY k GROUPS BETWEEN CURRENT ROW AND CURRENT ROW)
FROM s
;;
SELECT i, c, rank() OVER (ORDER BY k), dense_rank() OVER (ORDER BY k),
 count(*) OVER (ORDER BY k GROUPS BETWEEN CURRENT ROW AND CURRENT ROW),
 percent_rank() OVER (ORDER BY k)
FROM s
