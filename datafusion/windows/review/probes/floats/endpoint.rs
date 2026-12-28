// The two finite rows carry tags 1 and 2. Their distance is the endpoint,
// with no key after the last row or before the first. Rewriting the opposite
// CURRENT ROW as either zero or widening it must leave both members in place.
use datafusion::common::{Result, ScalarValue as V};
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition as D};
use datafusion::logical_expr::{
    Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits::Range,
};
use datafusion::prelude::*;
async fn members(ctx: &SessionContext, table: &str, asc: bool, pre: bool, v: V, b: B) -> Result<V> {
    let (first, last) = if pre {
        (B::Preceding(v), b)
    } else {
        (b, B::Following(v))
    };
    let target = if pre == asc { 2 } else { 1 };
    let w = Expr::from(WindowFunction::new(
        D::AggregateUDF(sum_udaf()),
        vec![col("m")],
    ))
    .order_by(vec![col("k").sort(asc, false)])
    .window_frame(WindowFrame::new_bounds(Range, first, last))
    .build()?
    .alias("members");
    let got = ctx
        .sql(table)
        .await?
        .window(vec![w])?
        .filter(col("m").eq(lit(target)))?
        .select(vec![col("members")])?
        .collect()
        .await?;
    assert_eq!(got.iter().map(|b| b.num_rows()).sum::<usize>(), 1);
    V::try_from_array(got.iter().find(|b| b.num_rows() == 1).unwrap().column(0), 0)
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let mut trials = 0;
    let mut bad = 0;
    let mut changes = 0;
    for batch in [1, 32] {
        let ctx = SessionContext::new_with_config(
            SessionConfig::new()
                .with_batch_size(batch)
                .with_target_partitions(1),
        );
        for (x, scale) in [("0.7", 1), ("0.1", 1), ("0.29", 2), ("0.25", 2)] {
            let single = x.parse::<f32>().unwrap();
            let table = format!(
                "SELECT column1 m,arrow_cast(column2,'Decimal128(20, {scale})') k FROM (VALUES (1,'0'),(2,'{x}'))"
            );
            for (name, v) in [
                ("widened", V::from(f64::from(single))),
                ("single", V::from(single)),
                ("double", V::from(x.parse::<f64>().unwrap())),
                ("text", V::from(x)),
            ] {
                for asc in [true, false] {
                    for pre in [true, false] {
                        let mut current = None;
                        let wider = if pre {
                            B::Following(V::from(0.05_f64))
                        } else {
                            B::Preceding(V::from(0.05_f64))
                        };
                        for (op, b) in [
                            ("current", B::CurrentRow),
                            ("zeroP", B::Preceding(V::from(0.0_f64))),
                            ("zeroF", B::Following(V::from(0.0_f64))),
                            ("wider", wider),
                        ] {
                            let got = members(&ctx, &table, asc, pre, v.clone(), b).await;
                            let ok = matches!(got, Ok(V::Int64(Some(3))));
                            let value = got.map(|v| v.to_string()).unwrap_or_else(|e| {
                                e.to_string().lines().next().unwrap().to_owned()
                            });
                            if let Some(c) = &current {
                                changes += usize::from(c != &value)
                            } else {
                                current = Some(value.clone())
                            }
                            println!(
                                "{} {name} {x} batch={batch} asc={asc} pre={pre} op={op} got={value}",
                                if ok { "OK" } else { "BAD" }
                            );
                            trials += 1;
                            bad += usize::from(!ok);
                        }
                    }
                }
            }
        }
    }
    println!("trials={trials} bad={bad} changes={changes}");
    assert_eq!((trials, bad, changes), (512, 0, 0));
}
