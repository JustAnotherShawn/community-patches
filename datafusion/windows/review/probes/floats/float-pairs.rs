//! Two typed offsets on a decimal key, through the DataFrame API: printed numbers and widened Float32 values.
//! Copy to datafusion/core/tests/ and run `cargo test -p datafusion --test float-pairs -- --nocapture`
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range};
use datafusion::prelude::*;

/// The keys 0.0, 0.1 .. 3.0 (in tenths); the answer for the last row: how far back the first and last row in its frame are, in tenths
async fn frame(scale: i8, far: V, near: Option<V>) -> Result<String> {
    let ctx = SessionContext::new();
    let df = ctx.sql(&format!("SELECT value m, power(2.0::double, value::double) p, arrow_cast(value / 10.0, 'Decimal128(20, {scale})') k FROM generate_series(0, 30, {})", 10_i32.pow(1 - scale as u32))).await?;
    let w = Expr::from(WindowFunction::new(D::AggregateUDF(sum_udaf()), vec![col("p")])).order_by(vec![col("k").sort(true, false)]).window_frame(WindowFrame::new_bounds(Range, B::Preceding(far), near.map_or(B::CurrentRow, B::Preceding))).build()?.alias("s");
    let b = df.window(vec![w])?.filter(col("m").eq(lit(30)))?.select(vec![col("s")])?.collect().await?;
    let v = V::try_from_array(b.iter().find(|b| b.num_rows() > 0).unwrap().column(0), 0)?;
    Ok(match v { V::Float64(Some(v)) => { let v = v as u64; format!("{} to {} tenths back", 30 - v.trailing_zeros(), 30 - (63 - v.leading_zeros())) } _ => "no rows".into() })
}
async fn show(name: &str, scale: i8, far: V, near: impl Into<Option<V>>, want: &str) -> bool {
    let got = match frame(scale, far, near.into()).await { Ok(v) => v, Err(e) => e.strip_backtrace().lines().next().unwrap_or("").chars().take(150).collect() };
    println!("{} {name}: want {want}, got {got}", if got == want { "ok   " } else { "WRONG" });
    got == want
}
#[tokio::test]
async fn float_pairs() -> Result<()> {
    let wide = |v: f32| V::from(f64::from(v));
    show("0.3 to 0.1, Float32", 1, V::from(0.3_f32), V::from(0.1_f32), "3 to 1 tenths back").await;
    show("0.3 to 0.1, Float32 widened to Float64", 1, wide(0.3), wide(0.1), "3 to 1 tenths back").await;
    show("0.3 as Float64 to 0.1 widened", 1, V::from(0.3), wide(0.1), "3 to 1 tenths back").await;
    show("0.9 widened to CURRENT ROW", 1, wide(0.9), None, "9 to 0 tenths back").await;
    show("0.9 widened to 0.5", 1, wide(0.9), V::from(0.5), "9 to 5 tenths back").await;
    show("0.1 to 0.1, widened", 1, wide(0.1), wide(0.1), "1 to 1 tenths back").await;
    // A number and the text that is printed for it; no key is exactly that number
    for kind in ["Float64", "Float32", "Float32 as Float64 text", "Decimal128(38, 20)"] {
        let (mut empty, mut other, mut first, mut r) = (0, 0, String::new(), 88_172_645_463_325_252_u64);
        for i in 0..200 {
            r ^= r << 13; r ^= r >> 7; r ^= r << 17;
            let v = (r >> 11) as f64 / (1_u64 << 53) as f64 * if i % 4 < 2 { 0.9 } else { 2.9 };
            let (a, b) = match kind {
                "Float64" => (V::from(v), V::from(v.to_string())),
                "Float32" => (V::from(v as f32), V::from((v as f32).to_string())),
                "Decimal128(38, 20)" => (V::from(v), V::from(v.to_string()).cast_to(&kind.parse()?)?),
                _ => (V::from(v as f32), V::from(f64::from(v as f32).to_string())),
            };
            let (far, near) = if i % 2 == 0 { (a, b) } else { (b, a) };
            match frame(1, far.clone(), Some(near.clone())).await {
                Ok(s) if s == "no rows" => empty += 1,
                x => { other += 1; if first.is_empty() { first = format!("{far:?} to {near:?}: {}", x.unwrap_or_else(|e| e.strip_backtrace().lines().next().unwrap_or("").into())); } }
            }
        }
        println!("{} {kind} and its printed text: {empty} of 200 right. {first}", if other == 0 { "ok   " } else { "WRONG" });
    }
    Ok(())
}
