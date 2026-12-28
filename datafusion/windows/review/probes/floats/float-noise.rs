//! Computed Float64 offsets on a Decimal(20, 1) key, through the DataFrame API.
//! As a test: copy to datafusion/core/tests/ and run `cargo test -p datafusion --test float-noise -- --nocapture`
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range};
use datafusion::prelude::*;

#[tokio::test]
async fn float_noise() -> Result<()> {
    let sum60 = (0..60).map(|_| 0.1).sum::<f64>();
    // far, near, the rows (a bit each) that row 6.0 must see. Keys: 0.0 is 1, 0.1 is 2, 5.8 is 4, 5.9 is 8, 6.0 is 16
    for (name, far, near, want) in [
        ("1.1 - 1.0 on both sides", 1.1 - 1.0, 1.1 - 1.0, "8"),
        ("60 times 0.1, on both sides", sum60, sum60, "1"),
        ("0.2 to 1.2 - 1.0", 0.2, 1.2 - 1.0, "4"),
        ("1.2 - 1.0 to 0.2", 1.2 - 1.0, 0.2, "4"),
    ] {
        let ctx = SessionContext::new();
        let df = ctx.sql("SELECT column1 m, arrow_cast(column2, 'Decimal128(20, 1)') k FROM (VALUES (1, 0.0), (2, 0.1), (4, 5.8), (8, 5.9), (16, 6.0))").await?;
        let bound = |v: f64| B::Preceding(V::from(v));
        let w = Expr::from(WindowFunction::new(D::AggregateUDF(sum_udaf()), vec![col("m")])).order_by(vec![col("k").sort(true, false)]).window_frame(WindowFrame::new_bounds(Range, bound(far), bound(near))).build()?.alias("s");
        let got = match async { df.window(vec![w])?.filter(col("m").eq(lit(16)))?.select(vec![col("s")])?.collect().await }.await {
            Ok(b) => V::try_from_array(b.iter().find(|b| b.num_rows() > 0).unwrap().column(0), 0)?.to_string(),
            Err(e) => e.strip_backtrace().lines().next().unwrap_or("").to_string(),
        };
        println!("{} {name}: want {want}, got {got}", if got == want { "ok   " } else { "WRONG" });
    }
    Ok(())
}
