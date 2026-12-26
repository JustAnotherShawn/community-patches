-- Run in a fresh in-memory DuckDB session. Only a temporary table is created.
-- Based on 9iang22's report duckdb/duckdb#30652. All optimizers stay enabled.
SET threads = 1;
CREATE TEMP TABLE sort_probe AS
SELECT i::INTEGER AS b,
       IF(i = 4792320, 'aaaaaaaaaaaaAxxx', 'aaaaaaaaaaaaBxxx') AS a
FROM range(4792321) AS r(i);

-- The single-row requests below should return b=33544 and 33545 in order.
-- v2.0.1 returns 33544 and 33546. The second query skips a valid row.
SELECT a,b FROM sort_probe ORDER BY a,b LIMIT 1 OFFSET 33545;
-- Expected ('aaaaaaaaaaaaBxxx', 33544)
SELECT a,b FROM sort_probe ORDER BY a,b LIMIT 1 OFFSET 33546;
-- Expected ('aaaaaaaaaaaaBxxx', 33545), observed (..., 33546).

-- See the plan switch without printing tens of thousands of rows.
EXPLAIN SELECT a,b FROM sort_probe ORDER BY a,b LIMIT 33546;
EXPLAIN SELECT a,b FROM sort_probe ORDER BY a,b LIMIT 33547;
