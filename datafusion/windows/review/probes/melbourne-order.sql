SELECT i,count(*) OVER (ORDER BY t RANGE BETWEEN INTERVAL '52 days' PRECEDING AND INTERVAL '2 months' PRECEDING) FROM (SELECT i, arrow_cast(i,'Timestamp(Second, Some("Australia/Melbourne"))') t FROM (VALUES(0),(86400)) v(i)) ORDER BY i
;;
SELECT i,count(*) OVER (ORDER BY t RANGE BETWEEN INTERVAL '1 day' PRECEDING AND INTERVAL '2 days' PRECEDING) FROM (SELECT i, arrow_cast(i,'Timestamp(Second, Some("Australia/Melbourne"))') t FROM (VALUES(0),(86400)) v(i)) ORDER BY i
