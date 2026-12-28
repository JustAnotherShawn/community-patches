-- Each final frame consists of two identical values.
-- The input sequence is [2,5,5] in group 1 and [1,2,5,5] in group 2.
-- Group 3 has exact means at every step. The squared terms still round.
-- Group 4 is the control with no expired value.
WITH samples(g, i, x) AS (
    VALUES (1, 1, 2), (1, 2, 5), (1, 3, 5),
           (2, 0, 1), (2, 1, 2), (2, 2, 5), (2, 3, 5),
           (3, 1, 1100000000), (3, 2, 41), (3, 3, 41),
           (4, 2, 41), (4, 3, 41)
), windows AS (
    SELECT g, i, VAR_POP(x) OVER w AS v, STDDEV_POP(x) OVER w AS sd
    FROM samples
    WINDOW w AS (PARTITION BY g ORDER BY i ROWS BETWEEN 1 PRECEDING AND CURRENT ROW)
)
SELECT g, v, sd, CASE WHEN sd = 0 THEN 1 ELSE 0 END AS identical
FROM windows WHERE i = 3 ORDER BY g;
