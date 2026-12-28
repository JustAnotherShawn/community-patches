// The two supported spellings of a fractional time at minimum day must
// retain the NULL peer group and exclude all non-NULL integral-second keys.
// Last test is a deliberately mismatched typed plan. It may return an error,
// but the analyzer must not negate i64::MIN unchecked before validation.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits,
};
use datafusion::prelude::*;

async fn members(ctx: &SessionContext, far: V, near: V) -> Result<Vec<V>> {
    let df = ctx.sql(
        "SELECT m,arrow_cast(x,'Timestamp(Second, None)') k
         FROM (VALUES (1,NULL),(2,0),(4,0),(8,1),(16,NULL),(32,NULL)) t(m,x)"
    ).await?;
    let w = Expr::from(WindowFunction::new(
        WindowFunctionDefinition::AggregateUDF(sum_udaf()), vec![col("m")],
    ))
    .order_by(vec![col("k").sort(true, true)])
    .window_frame(WindowFrame::new_bounds(
        WindowFrameUnits::Range, B::Preceding(far), B::Preceding(near),
    ))
    .build()?.alias("members");
    let df = df.window(vec![w])?.select(vec![col("m"), col("members")])?
        .sort(vec![col("m").sort(true, true)])?;
    println!("{}", df.clone().into_optimized_plan()?.display_indent());
    let mut result = vec![];
    for batch in df.collect().await? {
        for i in 0..batch.num_rows() {
            result.push(V::try_from_array(batch.column(1), i)?);
        }
    }
    Ok(result)
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let ctx = SessionContext::new_with_config(
        SessionConfig::new().with_batch_size(1).with_target_partitions(1),
    );
    let expected = [Some(49),None,None,None,Some(49),Some(49)].map(V::Int64);
    let mut failures = 0;
    for d in [i32::MIN + 1, i32::MIN] {
        for v in [V::new_interval_dt(d,500), V::new_interval_mdn(0,d,500_000_000)] {
            println!("Same offset {v:?}");
            match members(&ctx,v.clone(),v).await {
                Ok(actual) if actual == expected => println!("OK"),
                r => {println!("BAD {r:?}"); failures+=1;}
            }
        }
    }
    // One nanosecond wider than i64::MIN microseconds. Both lie between
    // integer seconds. Only the far interval gets rounded by the analyzer.
    const DAY: i128 = 86_400_000_000_000;
    for us in [i64::MIN + 1, i64::MIN] {
        let ns = i128::from(us)*1000 + 1;
        let far = V::new_interval_mdn(0, i32::try_from(ns/DAY).unwrap(), i64::try_from(ns%DAY).unwrap());
        let near = V::DurationMicrosecond(Some(us));
        println!("Mixed-resolution control {far:?} {near:?}");
        match members(&ctx,far,near).await {
            Err(e) => println!("REJECTED {e}"),
            Ok(actual) if actual == expected => println!("OK"),
            Ok(actual) => {println!("BAD {actual:?}"); failures+=1;}
        }
    }
    assert_eq!(failures,0);
}
