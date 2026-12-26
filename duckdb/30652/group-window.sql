-- Run in a fresh in-memory session. Each g represents eight consecutive IDs.
-- The final ID has a different string, so its group splits into seven plus one.
SET threads = 1;
SET memory_limit = '1200MB';
SET explain_output = 'optimized_only';
CREATE TEMP TABLE shared_keys AS
SELECT i::INTEGER AS b, (i // 8)::INTEGER AS g,
       IF(i = 4915199, 'aaaaaaaaaaaaAxxx', 'aaaaaaaaaaaaBxxx') AS varied
FROM range(4915200) t(i);

-- Expected 614401,4915200,1,8,0. Check each group size as well as the totals.
SELECT count(*), sum(n), min(n), max(n),
       count(*) FILTER (WHERE n <> IF(g < 614399, 8, IF(varied = 'aaaaaaaaaaaaAxxx', 1, 7)))
FROM (SELECT varied, g, count(*) AS n FROM shared_keys GROUP BY varied, g);

-- Expected 4915200,0. Check every row number, including the final singleton.
SELECT count(*), count(*) FILTER (WHERE rn <> IF(b = 4915199, 1, b % 8 + 1))
FROM (SELECT b, row_number() OVER (PARTITION BY varied, g ORDER BY b) AS rn FROM shared_keys);

EXPLAIN SELECT count(*), sum(n), min(n), max(n),
       count(*) FILTER (WHERE n <> IF(g < 614399, 8, IF(varied = 'aaaaaaaaaaaaAxxx', 1, 7)))
FROM (SELECT varied, g, count(*) AS n FROM shared_keys GROUP BY varied, g);
EXPLAIN SELECT count(*), count(*) FILTER (WHERE rn <> IF(b = 4915199, 1, b % 8 + 1))
FROM (SELECT b, row_number() OVER (PARTITION BY varied, g ORDER BY b) AS rn FROM shared_keys);
