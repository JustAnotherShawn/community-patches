use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range,
};
use datafusion::prelude::*;
async fn answer(ctx: &SessionContext, a: V, b: V, pre: bool, scale: i8) -> Result<Vec<V>> {
    let (first, last) = if pre {
        (B::Preceding(a), B::Preceding(b))
    } else {
        (B::Following(b), B::Following(a))
    };
    let w = Expr::from(WindowFunction::new(
        D::AggregateUDF(sum_udaf()),
        vec![col("m")],
    ))
    .order_by(vec![col("k").sort(true, false)])
    .window_frame(WindowFrame::new_bounds(Range, first, last))
    .build()?
    .alias("members");
    let table = format!(
        "SELECT column1 m,arrow_cast(column2,'Decimal128(30, {scale})') k FROM (VALUES (1,'0'),(2,'791'),(4,'792'),(8,NULL),(16,NULL))"
    );
    let mut out = vec![];
    for batch in ctx
        .sql(&table)
        .await?
        .window(vec![w])?
        .select(vec![col("m"), col("members")])?
        .sort(vec![col("m").sort(true, true)])?
        .collect()
        .await?
    {
        for i in 0..batch.num_rows() {
            out.push(V::try_from_array(batch.column(1), i)?);
        }
    }
    Ok(out)
}
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let mut total = 0;
    let mut failed = 0;
    for batch in [1, 32] {
        let ctx = SessionContext::new_with_config(
            SessionConfig::new()
                .with_batch_size(batch)
                .with_target_partitions(1),
        );
        for sign in [1.0_f64, -1.0] {
            for (tag, x, frac, scale) in [
                ("large", 791.0 + 3.0 / 1048576.0, 20, 1),
                ("tail", 3.0 / 1048576.0, 20, 0),
                ("small", 1.0 / 2_f64.powi(60), 60, 0),
                ("quarter", 0.25, 2, 0),
            ] {
                // Integer multiples of 2^-k have an exact representation with k decimal places.
                let x = x * sign;
                let exact = V::from(format!("{x:.frac$}"));
                let typed = V::from(x);
                for pre in [true, false] {
                    for (first, last) in [
                        (exact.clone(), typed.clone()),
                        (typed.clone(), exact.clone()),
                    ] {
                        let got = answer(&ctx, first, last, pre, scale).await;
                        // Each target is strictly between representable keys. Only NULL peers match.
                        let ok = matches!(&got,Ok(v) if *v==[V::Int64(None),V::Int64(None),V::Int64(None),V::Int64(Some(24)),V::Int64(Some(24))]);
                        total += 1;
                        failed += usize::from(!ok);
                        println!(
                            "{} {tag} {x} pre={pre} batch={batch} {:?}",
                            if ok { "OK" } else { "BAD" },
                            got.map_err(|e| e.to_string().lines().next().unwrap().to_owned())
                        );
                    }
                }
            }
        }
    }
    println!("total={total} failed={failed}");
}
