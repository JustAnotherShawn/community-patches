// Extreme float offsets on decimal keys of many scales: no panic, and the rows by exact rules
use datafusion::common::ScalarValue as V; use datafusion::functions_aggregate::count::count_udaf; use datafusion::arrow::datatypes::DataType as T;
use datafusion::logical_expr::{expr::{WindowFunction, WindowFunctionDefinition}, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits, Expr}; use datafusion::prelude::*; use datafusion::arrow::datatypes::{ArrowPrimitiveType, Float16Type};
type F16 = <Float16Type as ArrowPrimitiveType>::Native;
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let ctx = SessionContext::new_with_config(SessionConfig::new().with_target_partitions(1)); std::panic::set_hook(Box::new(|_| {}));
    let d = [0.0, -0.0, 1e-9, -1e-9, 5e-324, -5e-324, f64::MIN_POSITIVE, 1e300, -1e300, f64::MAX, 1e22, 9007199254740993.0, 0.1 + 0.2, 99.99999999999999, 0.5, 0.005, 0.0049999999, 1e-7, 4e-7, 6e-9, 1e15 + 0.5, 4503599627370495.5, f64::NAN, f64::INFINITY];
    let mut vs: Vec<V> = d.iter().map(|v| V::Float64(Some(*v))).collect(); vs.extend(d.iter().map(|v| V::Float32(Some(*v as f32)))); vs.extend([V::Float64(None), V::Float32(None), V::Float16(Some(F16::from_f64(0.7))), V::Float32(Some(f32::from_bits(1)))]);
    for key in [T::Decimal128(38, 0), T::Decimal128(20, 2), T::Decimal128(38, 38), T::Decimal128(38, 30), T::Decimal256(76, 76), T::Decimal128(9, -2), T::Decimal256(40, -60), T::Decimal32(9, 3), T::Decimal64(18, 9)] {
        let df = ctx.sql("SELECT column1 i, column1 * 1.0 k FROM (VALUES (0),(1),(2),(3))").await.unwrap().select(vec![col("i"), cast(lit(0i64), key.clone()).alias("k")]).unwrap();
        for v in &vs { for (name, a, b) in [("p,p", B::Preceding(v.clone()), B::Preceding(v.clone())), ("p,cur", B::Preceding(v.clone()), B::CurrentRow), ("cur,f", B::CurrentRow, B::Following(v.clone())), ("p,f", B::Preceding(v.clone()), B::Following(v.clone()))] {
            let w = Expr::from(WindowFunction::new(WindowFunctionDefinition::AggregateUDF(count_udaf()), vec![lit(1)])).order_by(vec![col("k").sort(true, false)]).window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, a, b)).build().unwrap().alias("n");
            let df = df.clone(); let r = tokio::spawn(async move { df.window(vec![w])?.collect().await }).await;
            let out = match r { Err(_) => "PANIC".into(), Ok(Err(e)) => format!("error {}", e.to_string().lines().next().unwrap_or("").chars().take(110).collect::<String>()), Ok(Ok(b)) => format!("rows {}", V::try_from_array(b[0].column_by_name("n").unwrap(), 0).unwrap()) };
            println!("{key}\t{v:?}\t{name}\t{out}");
        } }
    }
}
