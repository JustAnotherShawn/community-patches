-- DuckDB 2.0.1, standalone demonstration. Use a fresh connection.
-- Both columns have an estimated distinct count of 1 on the tested build.
SET threads=1;
CREATE TEMP TABLE exceptional AS
SELECT i::INTEGER b, 'aaaaaaaaaaaaBxxx' AS fixed,
       IF(i=4915199, 'aaaaaaaaaaaaAxxx', 'aaaaaaaaaaaaBxxx') AS varied
FROM range(4915200) AS r(i);

SELECT stats(fixed), stats(varied) FROM exceptional LIMIT 1;
SELECT count(DISTINCT fixed), count(DISTINCT varied) FROM exceptional;
-- The first result must have ID 4915199. After that, position j has ID j-1.
-- The correct pair is 34404, 34405. Stock returned 34404, 34406 in the captured run.
SELECT b FROM exceptional ORDER BY varied,b LIMIT 1 OFFSET 34405;
SELECT b FROM exceptional ORDER BY varied,b LIMIT 1 OFFSET 34406;
