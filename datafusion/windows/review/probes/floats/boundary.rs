// The key gap is exactly one stored unit. All inputs in the exact bands
// are binary fractions, strictly positive, with no arithmetic noise.
use datafusion::arrow::datatypes::{ArrowPrimitiveType, Float16Type};
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range,
};
use datafusion::prelude::*;
type F16 = <Float16Type as ArrowPrimitiveType>::Native;

async fn check(ctx: &SessionContext, s: i8, mode: &str, v: V) -> Result<Option<i64>> {
    let key = 10_i64.pow((-s) as u32);
    let frame = match mode {
        "near" => (B::Preceding(V::Null), B::Preceding(v)),
        "far" => (B::Preceding(v), B::CurrentRow),
        "same" => (B::Preceding(v.clone()), B::Preceding(v)),
        _ => unreachable!(),
    };
    let w = Expr::from(WindowFunction::new(
        D::AggregateUDF(sum_udaf()),
        vec![col("m")],
    ))
    .order_by(vec![col("k").sort(true, false)])
    .window_frame(WindowFrame::new_bounds(Range, frame.0, frame.1))
    .build()?
    .alias("s");
    let sql = format!(
        "SELECT column1 m,arrow_cast(column2,'Decimal128(20, {s})') k FROM (VALUES (1,'0'),(2,'{key}'))"
    );
    let out = ctx
        .sql(&sql)
        .await?
        .window(vec![w])?
        .filter(col("m").eq(lit(2)))?
        .select(vec![col("s")])?
        .collect()
        .await?;
    assert_eq!(out.iter().map(|b| b.num_rows()).sum::<usize>(), 1);
    let V::Int64(value) =
        V::try_from_array(out.iter().find(|b| b.num_rows() > 0).unwrap().column(0), 0)?
    else {
        panic!()
    };
    Ok(value)
}
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let mut total = 0;
    let mut wrong = 0;
    for batch in [1, 32] {
        let ctx = SessionContext::new_with_config(
            SessionConfig::new()
                .with_target_partitions(1)
                .with_batch_size(batch),
        );
        for (kind, scale) in [(64, -8), (32, -4), (16, -2)] {
            let cast = |f: f64| match kind {
                64 => V::from(f),
                32 => V::from(f as f32),
                _ => V::Float16(Some(F16::from_f64(f))),
            };
            let delta = 2.0_f64.powi(match kind {
                64 => -25,
                32 => -15,
                _ => -9,
            });
            let mut cases = vec![];
            for f in [1., 1.25, 2.] {
                cases.push((scale, cast(f), f));
            }
            for f in [delta, 1. - delta, 1. + delta, 0.125, 1.125] {
                cases.push((0, cast(f), f));
            }
            for (s, v, f) in cases {
                // Select the row at one key unit. Distances of the two rows
                // are exactly 10^(-s) and zero, with tags 1 and 2.
                let step = 10_f64.powi(-s as i32);
                for mode in ["near", "far", "same"] {
                    let mask = match mode {
                        "near" => i64::from(f <= step),
                        "far" => 2 + i64::from(f >= step),
                        _ => i64::from(f == step),
                    };
                    let want = (mask != 0).then_some(mask);
                    let got = check(&ctx, s, mode, v.clone()).await;
                    let ok = matches!(&got,Ok(x) if *x==want);
                    total += 1;
                    wrong += i32::from(!ok);
                    println!(
                        "{} {batch} f{kind} s={s} {mode} {f} {want:?} {got:?}",
                        if ok { "OK" } else { "BAD" }
                    );
                }
            }
        }
    }
    println!("total={total} bad={wrong}");
}
