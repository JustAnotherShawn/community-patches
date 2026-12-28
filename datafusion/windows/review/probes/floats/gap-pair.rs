// Typed RANGE controls for patch 27. All reference distances are in thousandths
// of a physical unit, independent of the key scale and float formatting.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits,
};
use datafusion::prelude::*;

async fn run(
    ctx: &SessionContext,
    source: &str,
    far: V,
    near: V,
    preceding: bool,
) -> Result<Vec<V>> {
    let (start, end) = if preceding {
        (B::Preceding(far), B::Preceding(near))
    } else {
        (B::Following(near), B::Following(far))
    };
    let w = Expr::from(WindowFunction::new(
        WindowFunctionDefinition::AggregateUDF(sum_udaf()),
        vec![col("m")],
    ))
    .order_by(vec![col("k").sort(true, false)])
    .window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, start, end))
    .build()?
    .alias("members");
    let batches = ctx
        .sql(source)
        .await?
        .window(vec![w])?
        .select(vec![col("m"), col("members")])?
        .sort(vec![col("m").sort(true, true)])?
        .collect()
        .await?;
    let mut out = vec![];
    for b in batches {
        for i in 0..b.num_rows() {
            out.push(V::try_from_array(b.column(1), i)?);
        }
    }
    Ok(out)
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let mut failed = 0;
    let mut total = 0;
    for batch in [1, 32] {
        let ctx = SessionContext::new_with_config(
            SessionConfig::new()
                .with_target_partitions(1)
                .with_batch_size(batch),
        );
        for raw in [0.1_f32, 0.2, 0.3, 0.7] {
            let wide = f64::from(raw);
            let base = (wide * 10.).round() / 10.;
            let side = (wide - base).signum();
            let close = wide - side * 2_f64.powi(-30);
            assert!(close.min(wide) > 0. && close.max(wide) < 1. && close != wide);
            for (far, near) in [(wide, close), (close, wide)] {
                for preceding in [true, false] {
                    let r=run(&ctx,"SELECT column1 m,arrow_cast(column2,'Decimal128(20, 0)') k FROM (VALUES (1,0),(2,1),(4,NULL),(8,NULL))",V::from(far),V::from(near),preceding).await;
                    let ok = match &r {
                        Ok(got) => {
                            far >= near
                                && got
                                    == &vec![
                                        V::Int64(None),
                                        V::Int64(None),
                                        V::Int64(Some(12)),
                                        V::Int64(Some(12)),
                                    ]
                        }
                        Err(e) => far < near && e.to_string().contains("Invalid window frame"),
                    };
                    total += 1;
                    failed += i32::from(!ok);
                    println!(
                        "{} batch={batch} preceding={preceding} far={far} near={near} want_ordered={} got={:?}",
                        if ok { "OK" } else { "BAD" },
                        far >= near,
                        r.map_err(|e| e.to_string().lines().next().unwrap_or("").to_owned())
                    );
                }
            }
        }
    }
    println!("total={total} failed={failed}");
}
