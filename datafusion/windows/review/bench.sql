-- variance_512
SELECT t,var_pop(x) OVER w AS m2 FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN 511 PRECEDING AND CURRENT ROW) ORDER BY t;
-- pair_512
SELECT t,sum(x) OVER w AS m0,avg(x) OVER w AS m1 FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN 511 PRECEDING AND CURRENT ROW) ORDER BY t;
-- nine_512
SELECT t,sum(x) OVER w AS m0,avg(x) OVER w AS m1,var_pop(x) OVER w AS m2,stddev_pop(x) OVER w AS m3,corr(y,x) OVER w AS m4,covar_pop(y,x) OVER w AS m5,regr_slope(y,x) OVER w AS m6,regr_intercept(y,x) OVER w AS m7,regr_r2(y,x) OVER w AS m8 FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN 511 PRECEDING AND CURRENT ROW) ORDER BY t;
-- variance_8192
SELECT t,var_pop(x) OVER w AS m2 FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN 8191 PRECEDING AND CURRENT ROW) ORDER BY t;
-- pair_8192
SELECT t,sum(x) OVER w AS m0,avg(x) OVER w AS m1 FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN 8191 PRECEDING AND CURRENT ROW) ORDER BY t;
-- nine_8192
SELECT t,sum(x) OVER w AS m0,avg(x) OVER w AS m1,var_pop(x) OVER w AS m2,stddev_pop(x) OVER w AS m3,corr(y,x) OVER w AS m4,covar_pop(y,x) OVER w AS m5,regr_slope(y,x) OVER w AS m6,regr_intercept(y,x) OVER w AS m7,regr_r2(y,x) OVER w AS m8 FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN 8191 PRECEDING AND CURRENT ROW) ORDER BY t;
