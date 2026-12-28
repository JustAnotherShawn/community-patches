-- slide
SELECT t, sum(x) OVER w AS c0,avg(x) OVER w AS c1,var_pop(x) OVER w AS c2,stddev_pop(x) OVER w AS c3,corr(y,x) OVER w AS c4,covar_pop(y,x) OVER w AS c5,regr_slope(y,x) OVER w AS c6,regr_intercept(y,x) OVER w AS c7,regr_r2(y,x) OVER w AS c8 FROM t WINDOW w AS (order by t rows between 511 preceding and current row) order by t;
-- pair
SELECT t, sum(x) OVER w AS s,avg(x) OVER w AS a FROM t WINDOW w AS (order by t rows between 511 preceding and current row) ORDER BY t;
-- whole
SELECT t, sum(x) OVER w AS c0,avg(x) OVER w AS c1,var_pop(x) OVER w AS c2,stddev_pop(x) OVER w AS c3,corr(y,x) OVER w AS c4,covar_pop(y,x) OVER w AS c5,regr_slope(y,x) OVER w AS c6,regr_intercept(y,x) OVER w AS c7,regr_r2(y,x) OVER w AS c8 FROM t WINDOW w AS () order by t;
-- group
SELECT t%128 AS k,sum(x) AS s,avg(x) AS a FROM t GROUP BY t%128 ORDER BY k;
-- dict_range
WITH d AS (SELECT t,arrow_cast(t,'Dictionary(Int32, Int64)') AS k FROM t)
SELECT t,count(*) over (order by k range between 511 preceding and current row) AS n FROM d ORDER BY t;

-- fixed
SELECT t,count(*) OVER (ORDER BY to_timestamp_seconds(t*3600+1704067200) RANGE BETWEEN INTERVAL '24' HOUR PRECEDING AND CURRENT ROW) AS n FROM t ORDER BY t;
-- month
SELECT t,count(*) OVER (ORDER BY to_timestamp_seconds(t*3600+1704067200) RANGE BETWEEN INTERVAL '1' MONTH PRECEDING AND CURRENT ROW) AS n FROM t ORDER BY t;
