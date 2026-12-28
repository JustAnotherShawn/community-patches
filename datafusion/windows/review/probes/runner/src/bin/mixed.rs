// Every row owns one bit. ASC PRECEDING and DESC FOLLOWING both subtract.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits,
};
use datafusion::prelude::*;

async fn run(
    ctx: &SessionContext, zone: &str, keys: &[i64], asc: bool, far: V, near: V,
) -> Result<Vec<V>> {
    let rows = keys.iter().enumerate()
        .map(|(i, x)| format!("({x},{})", 1_i64 << i))
        .collect::<Vec<_>>().join(",");
    let df = ctx.sql(&format!(
        "SELECT bit, arrow_cast(x,'Timestamp(Millisecond, {zone})') k FROM (VALUES {rows}) t(x,bit)"
    )).await?;
    let (start, end) = if asc {
        (B::Preceding(far), B::Preceding(near))
    } else {
        (B::Following(near), B::Following(far))
    };
    let w = Expr::from(WindowFunction::new(
        WindowFunctionDefinition::AggregateUDF(sum_udaf()), vec![col("bit")],
    ))
    .order_by(vec![col("k").sort(asc, false)])
    .window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, start, end))
    .build()?.alias("members");
    let batches = df.window(vec![w])?.select(vec![col("bit"), col("members")])?
        .sort(vec![col("bit").sort(true, true)])?.collect().await?;
    let mut masks = vec![];
    for b in batches {
        for r in 0..b.num_rows() {
            masks.push(V::try_from_array(b.column(1), r)?);
        }
    }
    Ok(masks)
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let ctx = SessionContext::new_with_config(
        SessionConfig::new().with_batch_size(1).with_target_partitions(1),
    );
    let ym = || V::IntervalYearMonth(Some(1));
    let dt = V::new_interval_dt;
    let mdn = V::new_interval_mdn;
    // Feb 28, Feb 29 twice, Mar 1, Mar 2, Mar 31 (2024 UTC midnight).
    // Mar 31 minus one month clamps to Feb 29. Only the last row can see
    // a row at least 30 days before it. The chosen zones keep these dates.
    let leap = [-1_i64, 0, 0, 1, 2, 31].map(|d| 1_709_164_800_000 + 86_400_000 * d);
    let elapsed = [0_i64, 499, 500, 500, 1000, 1500, 1501];
    let masks = |bits: &[i64]| bits.iter().map(|&m| V::Int64((m != 0).then_some(m))).collect::<Vec<_>>();
    let mut counts = [0_usize; 3];
    for zone in ["None", r#"Some("UTC")"#, r#"Some("+10:00")"#, r#"Some("Asia/Singapore")"#] {
        for asc in [true, false] {
            let mut cases = vec![];
            for (name, far, near, last) in [
                ("32d/ym", dt(32, 0), ym(), 7), // Feb 28 through Feb 29
                ("ym/30d", ym(), dt(30, 0), 14), // Feb 29 through Mar 1
                ("ym/mdn", ym(), mdn(1, 0, 0), 6),
                ("mdn/ym", mdn(1, 0, 0), ym(), 6),
                ("32d/mdn", dt(32, 0), mdn(1, 0, 0), 7),
                ("mdn/30d", mdn(1, 0, 0), dt(30, 0), 14),
            ] {
                cases.push((name, leap.as_slice(), far, near, Some(masks(&[0, 0, 0, 0, 0, last]))));
            }
            // At 1500ms the inclusive 500..1500ms distance selects bits
            // 1,2,4,8,16. At 1501ms only bit 1 drops out.
            for (name, far, near) in [
                ("dt/dt", dt(0, 1500), dt(0, 500)),
                ("dt/mdn", dt(0, 1500), mdn(0, 0, 500_000_000)),
                ("mdn/dt", mdn(0, 0, 1_500_000_000), dt(0, 500)),
                ("mdn/mdn", mdn(0, 0, 1_500_000_000), mdn(0, 0, 500_000_000)),
            ] {
                cases.push((name, elapsed.as_slice(), far, near, Some(masks(&[0, 0, 1, 1, 15, 31, 30]))));
            }
            // Calendar exceptions cannot justify reversing two elapsed times,
            // or a 12-hour far bound before a full day in a fixed zone.
            cases.push(("reversed elapsed", elapsed.as_slice(), dt(0, 500), mdn(0, 0, 1_500_000_000), None));
            if !zone.contains("Singapore") {
                cases.push(("reversed fixed", leap.as_slice(), dt(0, 43_200_000), mdn(0, 1, 0), None));
            }
            for (name, keys, far, near, expected) in cases {
                let label = format!("{name} {zone} asc={asc}");
                match run(&ctx, zone, keys, asc, far, near).await {
                    Ok(actual) if expected.as_ref() == Some(&actual) => counts[0] += 1,
                    Err(e) if expected.is_none() && e.to_string().contains("Invalid window frame: start bound") => counts[0] += 1,
                    Err(e) => {counts[1] += 1; println!("REFUSED {label} {e}");}
                    Ok(got) => {counts[2] += 1; println!("BAD {label} expected={expected:?} got={got:?}");}
                }
            }
        }
    }
    let [right, refused, wrong] = counts;
    println!("right={right} refused={refused} wrong={wrong}");
    assert_eq!(counts, [94, 0, 0]);
}
