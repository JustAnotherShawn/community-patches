-- Singapore's jump from UTC+07:30 to UTC+09:00 makes the last row's previous
-- civil day 22h30 away. Expected NULL for five rows, then 14. The 23h control is 15.
SELECT m, sum(m) OVER (ORDER BY k RANGE BETWEEN INTERVAL '22 hours 45 minutes' PRECEDING AND INTERVAL '1 day' PRECEDING) AS hit,
 sum(m) OVER (ORDER BY k RANGE BETWEEN INTERVAL '23 hours' PRECEDING AND INTERVAL '1 day' PRECEDING) AS control
FROM (SELECT m, arrow_cast(-879661800000 - minutes * 60000, 'Timestamp(Millisecond, Some("Asia/Singapore"))') AS k
FROM (VALUES (1,1380),(2,1365),(4,1364),(8,1350),(16,1349),(32,0)) t(m,minutes))
ORDER BY m
;;
-- Apia skipped Dec 30 in 2011. Expected 1,3,7,15,28. The 23h control ends in 31.
SELECT m, sum(m) OVER (ORDER BY k RANGE BETWEEN INTERVAL '12 hours' PRECEDING AND INTERVAL '1 day' PRECEDING) AS hit,
 sum(m) OVER (ORDER BY k RANGE BETWEEN INTERVAL '23 hours' PRECEDING AND INTERVAL '1 day' PRECEDING) AS control
FROM (SELECT m, arrow_cast(1325239200000 + hr * 3600000, 'Timestamp(Millisecond, Some("Pacific/Apia"))') AS k
FROM (VALUES (1,1),(2,2),(4,7),(8,13),(16,15)) t(m,hr))
ORDER BY m;
