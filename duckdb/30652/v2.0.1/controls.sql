-- Keep short VARCHAR keys uncompressed so that the string statistics path is reached.
SET threads = 1;
SET disabled_optimizers = 'compressed_materialization';
SET explain_output = 'optimized_only';
CREATE TEMP TABLE constants AS
SELECT i::INTEGER AS b, 'fixed' AS c5, 'aaaaaaaaaaaa' AS c12, 'aaaaaaaaaaaaBxxx' AS c16,
       42.0::DOUBLE AS cnum
FROM range(4792321) r(i);
SELECT 'five bytes';
EXPLAIN SELECT c5,b FROM constants ORDER BY c5,b;
SELECT 'twelve bytes';
EXPLAIN SELECT c12,b FROM constants ORDER BY c12,b;
SELECT 'sixteen bytes';
EXPLAIN SELECT c16,b FROM constants ORDER BY c16,b;
SELECT 'numeric';
EXPLAIN SELECT cnum,b FROM constants ORDER BY cnum,b;
