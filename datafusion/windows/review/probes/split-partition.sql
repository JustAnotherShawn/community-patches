@nested s 1 0 3 4 list 1 0 1 k
;;
SELECT i, c, count(*) OVER (PARTITION BY k ORDER BY i ROWS UNBOUNDED PRECEDING) n, k FROM s
;;
@nested s 1 1 3 4 list 1 0 1 none
;;
SELECT i, c, count(*) OVER (PARTITION BY k ROWS UNBOUNDED PRECEDING) n, k FROM s
