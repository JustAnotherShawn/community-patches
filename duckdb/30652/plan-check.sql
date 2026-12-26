-- Inspect the plan used for each offset. Look for Top N, Union and Order By.
SET threads=1;
SET explain_output='optimized_only';
CREATE TEMP TABLE exceptional AS
SELECT i::INTEGER b, 'aaaaaaaaaaaaBxxx' AS fixed,
       IF(i=4915199, 'aaaaaaaaaaaaAxxx', 'aaaaaaaaaaaaBxxx') AS varied
FROM range(4915200) AS r(i);
SELECT 'offset 34405';
EXPLAIN SELECT b FROM exceptional ORDER BY varied,b LIMIT 1 OFFSET 34405;
SELECT 'offset 34406';
EXPLAIN SELECT b FROM exceptional ORDER BY varied,b LIMIT 1 OFFSET 34406;
