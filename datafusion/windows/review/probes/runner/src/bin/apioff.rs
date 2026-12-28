//! Offsets that do not come from SQL text: Substrait plans hold UInt64 offsets for every key type.
use datafusion::arrow::util::pretty::pretty_format_batches;
use datafusion::common::ScalarValue;
use datafusion::functions_aggregate::count::count_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits};
use datafusion::prelude::*;

#[tokio::main]
async fn main() {
    for ty in ["Int64", "Int8", "UInt64", "UInt8", "Dictionary(Int8, Int16)", "Float64", "Float32", "Decimal128(10, 2)"] {
        for (desc, nulls) in [(false, true), (true, true), (false, false), (true, false)] {
            for (name, start, end) in [
                ("3 PRECEDING..CURRENT", B::Preceding(ScalarValue::UInt64(Some(3))), B::CurrentRow),
                ("1000 PRECEDING..CURRENT", B::Preceding(ScalarValue::UInt64(Some(1000))), B::CurrentRow),
                ("3 PRECEDING..1 FOLLOWING", B::Preceding(ScalarValue::UInt64(Some(3))), B::Following(ScalarValue::UInt64(Some(1)))),
                ("1 FOLLOWING..200 FOLLOWING", B::Following(ScalarValue::UInt64(Some(1))), B::Following(ScalarValue::UInt64(Some(200)))),
                ("CURRENT..MAX FOLLOWING", B::CurrentRow, B::Following(ScalarValue::UInt64(Some(u64::MAX)))),
            ] {
                let mut keys: Vec<Option<i64>> = if ty.starts_with('U') { vec![Some(0), Some(2), Some(3), Some(3), Some(100), None] } else { vec![Some(-100), Some(-5), Some(-3), Some(-2), Some(0), Some(100), None] };
                if !nulls { keys.pop(); }
                let values = keys.iter().map(|k| k.map_or("(NULL)".to_string(), |k| format!("({k})"))).collect::<Vec<_>>().join(",");
                let ctx = SessionContext::new();
                let df = ctx.sql(&format!("SELECT arrow_cast(column1, '{ty}') k, arrow_cast(column1, 'Int64') i FROM (VALUES {values}) v")).await.unwrap();
                let expr = Expr::from(WindowFunction::new(WindowFunctionDefinition::AggregateUDF(count_udaf()), vec![lit(1_i64)]))
                    .order_by(vec![col("k").sort(!desc, false)])
                    .window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, start.clone(), end.clone()))
                    .build().unwrap().alias("n");
                let result = async { df.window(vec![expr])?.select(vec![col("i"), col("n")])?.collect().await }.await;
                let sign = if desc { -1_i128 } else { 1 };
                let off = |b: &B| match b { B::Preceding(ScalarValue::UInt64(Some(v))) => -(*v as i128), B::Following(ScalarValue::UInt64(Some(v))) => *v as i128, _ => 0 };
                match result {
                    Err(e) => println!("{ty} desc={desc} nulls={nulls} {name}: ERROR {}", e.to_string().chars().take(110).collect::<String>()),
                    Ok(batches) => {
                        let mut bad = vec![];
                        for b in &batches { for r in 0..b.num_rows() {
                            let k = ScalarValue::try_from_array(b.column(0), r).unwrap(); let n = ScalarValue::try_from_array(b.column(1), r).unwrap();
                            let ScalarValue::Int64(k) = k else { panic!() };
                            let want = keys.iter().filter(|x| match (k, x) { (None, None) => true, (Some(k), Some(x)) => { let d = sign * (*x as i128 - k as i128); off(&start) <= d && d <= off(&end) } _ => false }).count() as i64;
                            if n != ScalarValue::Int64(Some(want)) { bad.push(format!("{k:?}: {n} want {want}")); }
                        } }
                        println!("{ty} desc={desc} nulls={nulls} {name}: {}", if bad.is_empty() { "ok".into() } else { format!("BAD {bad:?}\n{}", pretty_format_batches(&batches).unwrap()) });
                    }
                }
            }
        }
    }
}
