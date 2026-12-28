// All four distances have the same nearest binary float in their source
// precision. Only exactly one unit is a possible distance in these frames.
use datafusion::arrow::datatypes::DataType;
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range,
};
use datafusion::prelude::*;
async fn frame(ctx: &SessionContext, pre: bool, far: V, near: V) -> Result<Vec<V>> {
    let (first, last) = if pre {
        (B::Preceding(far), B::Preceding(near))
    } else {
        (B::Following(near), B::Following(far))
    };
    let w = Expr::from(WindowFunction::new(
        D::AggregateUDF(sum_udaf()),
        vec![col("m")],
    ))
    .order_by(vec![col("k").sort(true, false)])
    .window_frame(WindowFrame::new_bounds(Range, first, last))
    .build()?
    .alias("members");
    let mut out = vec![];
    for b in ctx.sql("SELECT column1 m, arrow_cast(column2, 'Decimal128(20, 0)') k FROM (VALUES (1,0),(2,1),(4,2),(8,NULL),(16,NULL))").await?
        .window(vec![w])?.select(vec![col("m"),col("members")])?.sort(vec![col("m").sort(true,true)])?.collect().await? {
        for i in 0..b.num_rows() {out.push(V::try_from_array(b.column(1),i)?);}
    }
    Ok(out)
}
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let (mut count, mut bad) = (0, 0);
    for batch in [1, 32] {
        let ctx = SessionContext::new_with_config(
            SessionConfig::new()
                .with_batch_size(batch)
                .with_target_partitions(1),
        );
        for (fp, lo, hi) in [
            (
                V::from(1.0_f64),
                "0.99999999999999999",
                "1.00000000000000001",
            ),
            (V::from(1.0_f32), "0.99999999", "1.00000001"),
        ] {
            for pre in [true, false] {
                let want = if pre {
                    [None, Some(1), Some(2), Some(24), Some(24)]
                } else {
                    [Some(2), Some(4), None, Some(24), Some(24)]
                }
                .map(V::Int64);
                for (x, more) in [(lo, false), (hi, true)] {
                    let text = V::from(x);
                    for other in [
                        text.clone(),
                        text.cast_to(&DataType::Decimal128(38, 20)).unwrap(),
                    ] {
                        for ordered in [true, false] {
                            let (far, near) = if ordered == more {
                                (other.clone(), fp.clone())
                            } else {
                                (fp.clone(), other.clone())
                            };
                            let got = frame(&ctx, pre, far, near).await.map_err(|e| {
                                e.strip_backtrace().lines().next().unwrap().to_owned()
                            });
                            let ok = if ordered {
                                matches!(&got,Ok(v) if *v==want)
                            } else {
                                matches!(&got,Err(e) if e.contains("Invalid window frame"))
                            };
                            bad += usize::from(!ok);
                            count += 1;
                            println!(
                                "{} batch={batch} pre={pre} ordered={ordered} {fp:?} {other:?} {got:?}",
                                if ok { "OK" } else { "BAD" }
                            );
                        }
                    }
                }
            }
        }
    }
    println!("trials={count} bad={bad}");
    assert_eq!((count, bad), (64, 0));
}
