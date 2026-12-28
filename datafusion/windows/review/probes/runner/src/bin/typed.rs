// Typed RANGE offsets. Every row has its own bit, even when timestamps tie.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits,
};
use datafusion::prelude::*;

async fn members(
    ctx: &SessionContext,
    zone: &str,
    keys: &[i64],
    asc: bool,
    bounds: (B, B),
) -> Result<Vec<V>> {
    let rows = keys.iter().enumerate()
        .map(|(i, x)| format!("({i},{x},{})", 1_i64 << i))
        .collect::<Vec<_>>().join(",");
    let input = ctx.sql(&format!(
        "SELECT id,arrow_cast(x,'Timestamp(Millisecond, {zone})') k,mask FROM (VALUES {rows}) t(id,x,mask)"
    )).await?;
    let window = Expr::from(WindowFunction::new(
        WindowFunctionDefinition::AggregateUDF(sum_udaf()),
        vec![col("mask")],
    ))
    .order_by(vec![col("k").sort(asc, false)])
    .window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, bounds.0, bounds.1))
    .build()?
    .alias("members");
    let batches = input.window(vec![window])?
        .select(vec![col("id"), col("members")])?
        .sort(vec![col("id").sort(true, true)])?
        .collect().await?;
    let mut values = vec![];
    for b in batches {
        for r in 0..b.num_rows() {
            values.push(V::try_from_array(b.column(1), r)?);
        }
    }
    Ok(values)
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let ctx = SessionContext::new_with_config(
        SessionConfig::new().with_batch_size(1).with_target_partitions(1),
    );
    let (mut right, mut refused, mut wrong) = (0, 0, 0);
    let dt = V::new_interval_dt;
    let mdn = |day, ms: i32| V::new_interval_mdn(0, day, i64::from(ms) * 1_000_000);
    let mut cases = vec![];
    let keys = vec![0_i64, 499, 500, 501, 999, 1000, 1499, 1500, 1500, 1501, 2000];
    for (a, far) in [("dt", dt(0, 1500)), ("mdn", mdn(0, 1500))] {
        for (b, near) in [("dt", dt(1, -86_399_500)), ("mdn", mdn(1, -86_399_500))] {
            for subtract in [true, false] {
                cases.push((format!("{a}/{b}"), "None", keys.clone(), subtract,
                            far.clone(), near.clone(), 1500_i64, 500_i64));
            }
        }
    }
    // Fixed UTC transition instants and offsets from chrono-tz 0.10.4.
    // Singapore jumped from +07:30 to +09:00. One day back from the
    // final row is exactly 22h30 earlier. No earlier row has an older day.
    const H: i64 = 3_600_000;
    let end = -879_665_400_000_i64 + H;
    let singapore = [1380_i64, 1365, 1364, 1350, 1349, 0].map(|min| end - min * 60_000);
    // Apia skipped 30 December 2011. Subtracting one civil day on the 31st
    // keeps the pre-gap offset at the missing wall time, landing at the same instant.
    let apia = [1, 2, 7, 13, 15].map(|h| 1_325_239_200_000_i64 + h * H);
    for far_min in [1380_i32, 1365] {
        cases.push((format!("Singapore-{far_min}m"), r#"Some("Asia/Singapore")"#,
                    singapore.to_vec(), true, mdn(0, far_min*60_000), mdn(1, 0),
                    i64::from(far_min)*60_000, 1350*60_000));
    }
    for far_h in [23_i32, 12] {
        cases.push((format!("Apia-{far_h}h"), r#"Some("Pacific/Apia")"#,
                    apia.to_vec(), true, mdn(0, far_h*3_600_000), mdn(1, 0),
                    i64::from(far_h)*H, 0));
    }
    for (name, zone, keys, subtract, far, near, high, low) in cases {
        let expected = keys.iter().map(|x| {
            let mask: i64 = keys.iter().enumerate().filter_map(|(j, y)| {
                let d = if subtract { x-y } else { y-x };
                (low..=high).contains(&d).then_some(1_i64 << j)
            }).sum();
            V::Int64((mask != 0).then_some(mask))
        }).collect::<Vec<_>>();
        for asc in [true, false] {
            let preceding = asc == subtract;
            let bounds = if preceding {
                (B::Preceding(far.clone()), B::Preceding(near.clone()))
            } else {
                (B::Following(near.clone()), B::Following(far.clone()))
            };
            let label = format!("{name} asc={asc} preceding={preceding}");
            match members(&ctx, zone, &keys, asc, bounds).await {
                Ok(actual) if actual == expected => {right+=1; println!("OK {label}");}
                Ok(actual) => {wrong+=1; println!("BAD {label} expected={expected:?} got={actual:?}");}
                Err(e) => {refused+=1; println!("REFUSED {label} {e}");}
            }
        }
    }
    println!("right={right} refused={refused} wrong={wrong}");
    assert_eq!(right + refused + wrong, 24);
    assert_eq!((wrong, refused), (0, 0));
}
