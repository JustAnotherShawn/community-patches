-- Groups 1 and 2 end in the same five numbers. Group 3 tests [1,2,3,4,5].
-- The two 12s in group 4 have a zero population standard deviation.
WITH input(g,i,x) AS (VALUES
 (1,0,5::DOUBLE),(1,1,5),(1,2,5),(1,3,-1),(1,4,-1),
 (2,0,4294967301),(2,1,4294967301),(2,2,4294967301),(2,3,4294967295),(2,4,4294967295),
 (3,9,1e20),(3,10,1),(3,11,2),(3,12,3),(3,13,4),(3,14,5),
 (4,12,4),(4,13,12),(4,14,12)
), suffix(i,x) AS (VALUES
 (5,4294967301),(6,4294967301),(7,4294967301),(8,4294967295),(9,4294967295),
 (10,4294967301),(11,4294967301),(12,4294967301),(13,4294967295),(14,4294967295)
), combined AS (
 SELECT * FROM input UNION ALL SELECT g,i,x FROM (VALUES (1),(2)) AS gr(g) CROSS JOIN suffix
), result AS (
 SELECT g,i,VAR_POP(x) OVER w5 AS v, STDDEV_POP(x) OVER w2 AS sd
 FROM combined
 WINDOW w5 AS (PARTITION BY g ORDER BY i ROWS BETWEEN 4 PRECEDING AND CURRENT ROW),
        w2 AS (PARTITION BY g ORDER BY i ROWS BETWEEN 1 PRECEDING AND CURRENT ROW)
)
SELECT g, CASE WHEN g=4 THEN sd ELSE v END AS observed FROM result WHERE i=14 ORDER BY g;
