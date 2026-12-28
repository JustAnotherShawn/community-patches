//! Independent QC driver. Shares no code with the project's shared_sql.rs.
//!   qc sql FILE [batch] [partitions]           run ';' separated statements, bit-exact float output
//!   qc run TABLE.tsv FILE [batch] [partitions] same, with table t(g,t,x,y,f,r) loaded from hex bits
//!   qc bench TABLE.tsv FILE repeats [batch] [partitions]   timing; prints label<TAB>ns per repeat
use datafusion::arrow::array::*;
use datafusion::arrow::record_batch::RecordBatch;
use datafusion::arrow::util::display::array_value_to_string;
use datafusion::error::Result;
use datafusion::prelude::*;
use std::{fs, sync::Arc, time::Instant};

fn cell(a: &ArrayRef, r: usize) -> String {
    if a.is_null(r) { return "null".into(); }
    if let Some(v) = a.as_any().downcast_ref::<Float64Array>() {
        let v = v.value(r);
        return if v.is_nan() { "nan".into() } else { format!("{:?}", v) };
    }
    array_value_to_string(a.as_ref(), r).unwrap()
}
fn load(path: &str) -> RecordBatch {
    let s = fs::read_to_string(path).unwrap();
    let (mut g, mut t, mut x, mut y, mut f, mut r) = (vec![], vec![], vec![], vec![], vec![], vec![]);
    let fl = |s: &str| if s == "null" { None } else { Some(f64::from_bits(u64::from_str_radix(s, 16).unwrap())) };
    for l in s.lines() {
        let c: Vec<_> = l.split('\t').collect();
        g.push(c[0].parse::<i64>().unwrap()); t.push(c[1].parse::<i64>().unwrap());
        x.push(fl(c[2])); y.push(fl(c[3])); f.push(c[4] == "1"); r.push(c[5].parse::<i64>().unwrap());
    }
    RecordBatch::try_from_iter([
        ("g", Arc::new(Int64Array::from(g)) as ArrayRef), ("t", Arc::new(Int64Array::from(t)) as ArrayRef),
        ("x", Arc::new(Float64Array::from(x)) as ArrayRef), ("y", Arc::new(Float64Array::from(y)) as ArrayRef),
        ("f", Arc::new(BooleanArray::from(f)) as ArrayRef), ("r", Arc::new(Int64Array::from(r)) as ArrayRef),
    ]).unwrap()
}
fn ctx(a: &[String], i: usize) -> SessionContext {
    let b = a.get(i).map_or(8192, |v| v.parse().unwrap());
    let p = a.get(i + 1).map_or(1, |v| v.parse().unwrap());
    SessionContext::new_with_config(SessionConfig::new().with_batch_size(b).with_target_partitions(p))
}
async fn run(c: &SessionContext, file: &str) {
    let text = fs::read_to_string(file).unwrap();
    let sep = if text.contains("\n;;\n") { "\n;;\n" } else { ";" };
    for q in text.split(sep).map(str::trim).filter(|q| !q.is_empty()) {
        let q: String = q.lines().filter(|l| !l.trim_start().starts_with("--")).collect::<Vec<_>>().join("\n");
        if q.trim().is_empty() { continue; }
        let r = async { c.sql(&q).await?.collect().await }.await;
        match r {
            Err(e) => println!("# ERROR {}", e.to_string().replace('\n', " | ")),
            Ok(bs) => {
                if let Some(b) = bs.first() {
                    println!("# {}", b.schema().fields().iter().map(|f| f.name().split(" OVER").next().unwrap().to_string()).collect::<Vec<_>>().join("\t"));
                }
                for b in &bs { for r in 0..b.num_rows() {
                    println!("{}", b.columns().iter().map(|a| cell(a, r)).collect::<Vec<_>>().join("\t"));
                }}
            }
        }
    }
}
#[tokio::main]
async fn main() -> Result<()> {
    let a: Vec<String> = std::env::args().skip(1).collect();
    match a[0].as_str() {
        "sql" => { let c = ctx(&a, 2); run(&c, &a[1]).await }
        "run" => { let c = ctx(&a, 3); c.register_batch("t", load(&a[1]))?; run(&c, &a[2]).await }
        "bench" => {
            let c = ctx(&a, 4); c.register_batch("t", load(&a[1]))?;
            let reps: usize = a[3].parse().unwrap();
            for q in fs::read_to_string(&a[2]).unwrap().split(';').map(str::trim).filter(|q| !q.is_empty()) {
                let (label, q) = q.split_once('\n').unwrap();
                c.sql(q).await?.collect().await?;
                let mut v = vec![];
                for _ in 0..reps {
                    let s = Instant::now();
                    std::hint::black_box(c.sql(q).await?.collect().await?);
                    v.push(s.elapsed().as_nanos().to_string());
                }
                println!("{}\t{}", label.trim_start_matches("-- "), v.join("\t"));
            }
        }
        _ => panic!(),
    }
    Ok(())
}
