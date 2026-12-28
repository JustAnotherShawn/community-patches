// Typed RANGE controls for patch 27. All reference distances are in thousandths
// of a physical unit, independent of the key scale and float formatting.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits,
};
use datafusion::prelude::*;

type Bound = (V, i128);

async fn run(ctx: &SessionContext, source: &str, far: V, near: V, preceding: bool) -> Result<Vec<V>> {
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
    let batches = ctx.sql(source).await?.window(vec![w])?
        .select(vec![col("m"), col("members")])?
        .sort(vec![col("m").sort(true, true)])?.collect().await?;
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
    let ctx = SessionContext::new_with_config(
        SessionConfig::new().with_batch_size(1).with_target_partitions(1),
    );
    let (mut right, mut bad, mut refused) = (0, 0, 0);
    for (bits, n) in [(32, 1_000_001_i128), (64, 1_000_000_000_000_001_i128)] {
        let float = |x: f64| if bits == 32 {
            V::Float32(Some(x as f32))
        } else {
            V::Float64(Some(x))
        };
        // n and each quarter step are exact for the selected input width.
        let q = |quarters: i128| {
            let x = n as f64 + quarters as f64 / 4.0;
            assert!(bits == 64 || f64::from(x as f32) == x);
            (float(x), 1000*n + 250*quarters)
        };
        let smaller = n/10;
        let eighths = |e: i128| {
            let x = smaller as f64 + e as f64 / 8.0;
            assert!(bits == 64 || f64::from(x as f32) == x);
            (float(x), 1000*smaller + 125*e)
        };
        let decimal = |c: i128| (V::Decimal128(Some(c), 24, 2), 10*c);
        // Ordinary decimal intent for 0.7. This is distinct from the
        // exact-integer and exact-binary controls above.
        let seven = || (float(0.7), 700);
        let cases: Vec<(&str,i8,i128,Bound,Bound)> = vec![
            ("integer", 0, n, q(0), q(0)),
            ("integer-gap", -1, n, q(0), q(0)),
            ("integer-lower", -1, n, decimal(100*(n+9)), q(0)),
            ("integer-upper", -1, n, q(0), decimal(100*(n-1))),
            ("integer-mixed-valid", -1, n, q(0), decimal(100*n-25)),
            ("integer-mixed-reversed", -1, n, decimal(100*n-25), q(0)),
            ("quarter", 0, n, q(1), q(1)),
            ("three-quarters", 0, n, q(3), q(3)),
            ("half", 0, n, q(2), q(2)),
            ("quarter-gap", 0, n, q(3), q(1)),
            ("quarter-reversed", 0, n, q(1), q(3)),
            ("quarter-mixed-valid", 0, n, decimal(100*n+40), q(1)),
            ("quarter-mixed-reversed", 0, n, q(1), decimal(100*n+40)),
            ("quarter-hit", 0, n, q(4), q(1)),
            ("negative-gap", 0, n, (float(-(n as f64)-0.25),-1000*n-250),
                                  (float(-(n as f64)-0.75),-1000*n-750)),
            ("eighth", 0, smaller, eighths(1), eighths(1)),
            ("six-eighths", 0, smaller, eighths(6), eighths(6)),
            ("eighth-gap", 0, smaller, eighths(6), eighths(1)),
            ("eighth-reversed", 0, smaller, eighths(1), eighths(6)),
            ("eighth-lower", 0, smaller, eighths(8), eighths(1)),
            ("six-eighths-upper", 0, smaller, eighths(6), eighths(0)),
            ("ordinary-tenth", 1, 1, seven(), seven()),
            ("ordinary-mixed-valid", 0, 2, seven(), decimal(30)),
            ("ordinary-mixed-reversed", 0, 2, decimal(30), seven()),
        ];
        for (tag, scale, center, (far, hi), (near, lo)) in cases {
            let step = 10_i128.pow((3 - scale) as u32);
            let base = if tag=="ordinary-tenth" { 700 } else { center*1000 / step * step };
            let keys = [None, Some(0), Some(0), Some(base-step), Some(base),
                        Some(base+step), Some(base+step), Some(base+2*step), None];
            let rows = keys.iter().enumerate().map(|(i,k)| {
                let x = k.map_or("NULL".to_owned(), |c| format!("'{}.{:03}'", c/1000,c%1000));
                format!("({},{x})", 1_i64<<i)
            }).collect::<Vec<_>>().join(",");
            let sql = format!("SELECT m,arrow_cast(x,'Decimal128(24, {scale})') k FROM (VALUES {rows}) t(m,x)");
            for preceding in [true, false] {
                let want = keys.iter().map(|x| {
                    let mut mask = 0_i64;
                    for (j,y) in keys.iter().enumerate() {
                        let hit = match (x,y) {
                            (None,None) => true,
                            (Some(x),Some(y)) => (lo..=hi).contains(&if preceding {x-y} else {y-x}),
                            _ => false,
                        };
                        if hit { mask |= 1_i64<<j; }
                    }
                    V::Int64((mask != 0).then_some(mask))
                }).collect::<Vec<_>>();
                let label = format!("f{bits} {tag} scale={scale} preceding={preceding} reversal={}",lo>hi);
                match run(&ctx,&sql,far.clone(),near.clone(),preceding).await {
                    Ok(actual) if lo<=hi && actual==want => right+=1,
                    Err(e) if lo>hi && e.to_string().contains("Invalid window frame: start bound") => right+=1,
                    Ok(actual) => {bad+=1; println!("BAD {label} want={want:?} actual={actual:?}");}
                    Err(e) => {refused+=1; println!("REFUSED {label} {e}");}
                }
            }
        }
    }
    println!("right={right} refused={refused} wrong={bad}");
    assert_eq!(right,96);
}
