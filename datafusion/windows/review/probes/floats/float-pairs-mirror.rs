//! Two typed offsets on a decimal key, through the DataFrame API: printed numbers and widened Float32 values.
//! Copy to datafusion/core/tests/ and run `cargo test -p datafusion --test float-pairs -- --nocapture`
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range};
use datafusion::prelude::*;

/// The keys 0.0, 0.1 .. 3.0 (in tenths); the answer for the last row: how far back the first and last row in its frame are, in tenths
async fn frame(scale: i8, far: V, near: Option<V>) -> Result<String> {
    let ctx = SessionContext::new_with_config(SessionConfig::new().with_batch_size(1).with_target_partitions(1));
    let df = ctx.sql(&format!("SELECT value m, power(2.0::double, value::double) p, arrow_cast(value / 10.0, 'Decimal128(20, {scale})') k FROM generate_series(0, 30, {})", 10_i32.pow(1 - scale as u32))).await?;
    let w = Expr::from(WindowFunction::new(D::AggregateUDF(sum_udaf()), vec![col("p")])).order_by(vec![col("k").sort(false, false)]).window_frame(WindowFrame::new_bounds(Range, near.map_or(B::CurrentRow, B::Following), B::Following(far))).build()?.alias("s");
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
    // Another text that reads as the same float: the key that is exactly at the float stays in the frame
    for (v, text, want) in [(V::from(0.1), "0.10000000000000001", "1 to 1"), (V::from(0.1), "0.1000000000000000055511151231257827", "1 to 1"), (V::from(0.2), "0.20000000000000001", "2 to 2"), (V::from(0.1_f32), "0.10000000149011612", "1 to 1"), (V::from(1.0), "1.00000000000000001", "10 to 10"), (V::from(1.0_f32), "1.00000001", "10 to 10")] {
        show(&format!("{text} as text to {v:?}"), 1, V::from(text), v, &format!("{want} tenths back")).await;
    }
    // A float that means exactly the key k / 10, and text just beside it. The answer comes from the digits alone, 60 places each.
    for single in [false, true] {
        let (mut right, mut wrong, mut first, mut r) = (0, 0, String::new(), 362_436_069_362_436_069_u64);
        for i in 0..400 {
            r ^= r << 13; r ^= r >> 7; r ^= r << 17;
            let k = 1 + r % 29;
            let x = k as f64 / 10.0;
            let s = x as f32;
            let fixed = |digits: &str| { let (a, b) = digits.split_once('.').unwrap(); format!("{a}.{b:0<60}") };
            let (key, exact) = (fixed(&format!("{x:.1}")), if single { format!("{:.60}", f64::from(s)) } else { format!("{x:.60}") });
            let text = match (r >> 32) % 4 {
                0 => format!("{x:.*}", 14 + (r >> 40) as usize % 24),                // the exact value, cut off somewhere
                1 => if single { f64::from(s).to_string() } else { format!("{}", V::from(format!("{x:.16e}")).cast_to(&"Decimal128(38, 25)".parse()?)?.cast_to(&"Utf8".parse()?)?) },
                n => { // the key and one digit more or less, 8 to 27 places behind the point
                    let places = if single { 8 } else { 17 } + (r >> 40) as u32 % 11;
                    let all = u128::from(k) * 10_u128.pow(places - 1);
                    let all = if n == 2 { all + 1 } else { all - 1 };
                    format!("{}.{:0>width$}", all / 10_u128.pow(places), all % 10_u128.pow(places), width = places as usize)
                }
            };
            let text = if text.contains('.') { text } else { format!("{text}.0") };
            let (t, float) = (fixed(&text), if single { V::from(s) } else { V::from(x) });
            // Every reading of the float: the key, the exact value and, for a Float32, its text as Float64
            let mut readings = vec![key.clone(), exact];
            if single { let wide = f64::from(s).to_string(); readings.push(fixed(&if wide.contains('.') { wide } else { format!("{wide}.0") })); }
            let text_is_far = i % 2 == 0;
            let ordered = |float: &String| if text_is_far { t >= *float } else { *float >= t };
            let want = if ordered(&key) { format!("{k} to {k} tenths back") } else if readings.iter().any(ordered) { "no rows".into() } else { "error".into() };
            let text = V::from(text);
            let (far, near) = if text_is_far { (text, float) } else { (float, text) };
            let got = match frame(1, far.clone(), Some(near.clone())).await { Ok(s) => s, Err(e) if e.to_string().contains("Invalid window frame") => "error".into(), Err(e) => return Err(e) };
            if got == want { right += 1 } else { wrong += 1; if first.is_empty() { first = format!("{far:?} to {near:?}: want {want}, got {got}"); } }
        }
        println!("{} {} on a key and text beside it: {right} of 400 right. {first}", if wrong == 0 { "ok   " } else { "WRONG" }, if single { "Float32" } else { "Float64" });
    }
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
