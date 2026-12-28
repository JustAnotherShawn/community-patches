use datafusion::arrow::array::Float64Array;
use datafusion::prelude::SessionContext;
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let ctx = SessionContext::new();
    let samples=["1 2 2","2 2 2","4 12 12","12 12 12","100000000000000000000 1 2 3 4 5","0 1 2 3 4 5","5 5 5 -1 -1 4294967301 4294967301 4294967301 4294967295 4294967295 4294967301 4294967301 4294967301 4294967295 4294967295"];
    for (test, s) in samples.iter().enumerate() {
        let vals = s
            .split(' ')
            .enumerate()
            .map(|(i, q)| format!("({i},CAST('{q}' AS DOUBLE))"))
            .collect::<Vec<_>>()
            .join(",");
        for frame in [
            "1 PRECEDING AND 1 FOLLOWING",
            "1 PRECEDING AND CURRENT ROW",
            "4 PRECEDING AND 1 FOLLOWING",
            "4 PRECEDING AND CURRENT ROW",
        ] {
            if (test < 4) != frame.starts_with('1') {
                continue;
            }
            let q=format!("SELECT i, VAR_POP(x) OVER (ORDER BY i ROWS BETWEEN {frame}) AS v FROM (VALUES {vals}) AS t(i,x) ORDER BY i");
            let run = async { ctx.sql(&q).await?.collect().await }.await;
            match run {
                Ok(batches) => {
                    let b = batches.last().unwrap();
                    let v = b.column(1).as_any().downcast_ref::<Float64Array>().unwrap();
                    println!(
                        "test {test}, {frame}, variance: {:?}",
                        v.value(b.num_rows() - 1)
                    )
                }
                Err(e) => println!("test {test}, {frame}, {:?}", e),
            }
        }
    }
}
