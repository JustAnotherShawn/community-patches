// Same exact pair expressed with either equal or different source scales.
// A gap can round past the next tick, but a reversed pair must still fail.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits,
};
use datafusion::prelude::*;

async fn run(ctx: &SessionContext, far: V, near: V, preceding: bool) -> Result<Vec<V>> {
    let df = ctx.sql(
        "SELECT m,arrow_cast(x,'Decimal128(6,0)') k
         FROM (VALUES (1,NULL),(2,0),(4,0),(8,1),(16,NULL),(32,NULL)) t(m,x)"
    ).await?;
    let (start, end) = if preceding {
        (B::Preceding(far), B::Preceding(near))
    } else {
        (B::Following(near), B::Following(far))
    };
    let w = Expr::from(WindowFunction::new(
        WindowFunctionDefinition::AggregateUDF(sum_udaf()), vec![col("m")],
    ))
    .order_by(vec![col("k").sort(true, false)])
    .window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, start, end))
    .build()?.alias("members");
    let batches = df.window(vec![w])?.select(vec![col("m"), col("members")])?
        .sort(vec![col("m").sort(true, true)])?.collect().await?;
    let mut values = vec![];
    for b in batches {
        for r in 0..b.num_rows() {
            values.push(V::try_from_array(b.column(1),r)?);
        }
    }
    Ok(values)
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let ctx = SessionContext::new();
    let expected = [Some(49),None,None,None,Some(49),Some(49)].map(V::Int64);
    let mut right = 0;
    for sign in [-1_i128, 1] {
        let a = V::Decimal128(Some(sign), 6, 1);
        for b in [V::Decimal128(Some(2*sign),6,1), V::Decimal128(Some(20*sign),6,2)] {
            for preceding in [true,false] {
                for reversed in [true,false] {
                    let (far,near) = if reversed == (sign > 0) {
                        (a.clone(), b.clone())
                    } else {
                        (b.clone(), a.clone())
                    };
                    let label = format!("far={far:?} near={near:?} preceding={preceding} reversed={reversed}");
                    match run(&ctx,far,near,preceding).await {
                        Ok(actual) if !reversed && actual==expected => right+=1,
                        Err(e) if reversed && e.to_string().contains("Invalid window frame: start bound") => right+=1,
                        r => println!("BAD {label} {r:?}"),
                    }
                }
            }
        }
    }
    println!("right={right} total=16");
    assert_eq!(right,16);
}
