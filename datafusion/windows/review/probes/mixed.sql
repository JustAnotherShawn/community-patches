SELECT count(*) OVER (ORDER BY t RANGE BETWEEN INTERVAL '1 day 9223372036854775807 nanoseconds' FOLLOWING AND UNBOUNDED FOLLOWING) AS n FROM
    (SELECT arrow_cast(x,'Timestamp(Second, Some("Australia/Melbourne"))') AS t FROM (VALUES (0),(1),(9223372036),(9223372037)) v(x))
;;
SELECT count(*) OVER (ORDER BY t RANGE BETWEEN INTERVAL '1 day -9223372036854775807 nanoseconds' PRECEDING AND UNBOUNDED FOLLOWING) AS n FROM
    (SELECT arrow_cast(x,'Timestamp(Second, Some("Australia/Melbourne"))') AS t FROM (VALUES (0),(1),(9223372036),(9223372037)) v(x))
