-- Valid frames that lie between two steps of the key: every count is 0, and 2 for the two NULL keys.
-- Stock: 1 to 3 run with wrong counts, 4 is refused. The package with patch 10: 1 to 4 are refused.
-- With your 19 and 20: 1 and 2 are right, 3 and 4 are refused. With patch 22: all right.
-- 1. Expected 0 0 0 2 2 in each column
SELECT i, count(*) OVER (ORDER BY k RANGE BETWEEN 1.9 PRECEDING AND 1.5 PRECEDING) a, count(*) OVER (ORDER BY k RANGE BETWEEN 1.5 FOLLOWING AND 1.9 FOLLOWING) b
FROM (SELECT column1 i, arrow_cast(column2, 'Decimal128(5, 0)') k FROM (VALUES (1, 1), (2, 2), (3, 3), (4, NULL), (5, NULL)) t) ORDER BY i
;;
-- 2. Expected 0 0 0
SELECT i, count(*) OVER (ORDER BY k RANGE BETWEEN INTERVAL '1.9 seconds' PRECEDING AND INTERVAL '1.5 seconds' PRECEDING) n
FROM (SELECT column1 i, arrow_cast(column1, 'Timestamp(Second, None)') k FROM (VALUES (1), (2), (3)) t) ORDER BY i
;;
-- 3. The same distance in two spellings. Expected 0 0 0
SELECT i, count(*) OVER (ORDER BY k RANGE BETWEEN '0.5 seconds' PRECEDING AND '500 milliseconds' PRECEDING) n
FROM (SELECT column1 i, arrow_cast(column1, 'Timestamp(Second, None)') k FROM (VALUES (1), (2), (3)) t) ORDER BY i
;;
-- 4. 36 hours and 30 hours. Expected 0 0 0
SELECT i, count(*) OVER (ORDER BY k RANGE BETWEEN INTERVAL '36 hours' PRECEDING AND INTERVAL '1 day 6 hours' PRECEDING) n
FROM (SELECT column1 i, arrow_cast(column1, 'Date32') k FROM (VALUES (1), (2), (3)) t) ORDER BY i
;;
-- 5. Written in the wrong order: an error on stock and with patch 21. With your 15 to 20 alone, every row gets 0
SELECT i, count(*) OVER (ORDER BY k RANGE BETWEEN INTERVAL '1 day' PRECEDING AND INTERVAL '2 days' PRECEDING) n
FROM (SELECT column1 i, arrow_cast(column1, 'Timestamp(Second, Some("Europe/Berlin"))') k FROM (VALUES (1), (2), (3)) t) ORDER BY i
