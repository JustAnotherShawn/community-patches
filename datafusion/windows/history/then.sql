-- Compatible with the 13.0.0 parser. A following row avoids a singleton at
-- the left edge. At the last row the frame is exactly [1, 2, 3, 4, 5].
-- Change only the expired row to '0' and compare the final result.
SELECT i, VAR_POP(x) OVER (
    ORDER BY i ROWS BETWEEN 4 PRECEDING AND 1 FOLLOWING
) AS v
FROM (VALUES
    (0, CAST('100000000000000000000' AS DOUBLE)),
    (1, CAST('1' AS DOUBLE)),
    (2, CAST('2' AS DOUBLE)),
    (3, CAST('3' AS DOUBLE)),
    (4, CAST('4' AS DOUBLE)),
    (5, CAST('5' AS DOUBLE))
) AS t(i,x)
ORDER BY i;
