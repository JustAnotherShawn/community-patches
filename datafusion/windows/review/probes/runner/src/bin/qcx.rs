//! Streaming QC driver: qcx FILE [batch] [partitions]
//! Statements are separated by a line ";;". Directive:
//!   @stream NAME BATCH INFINITE(0/1) ORDER-EXPRS | SELECT ...
//! runs the SELECT, slices it to BATCH rows and registers an ordered (optionally unbounded) stream.
//! Output rows end with the number of input batches read when the row was emitted.
use datafusion::arrow::array::*;
use datafusion::arrow::compute::{concat_batches, take_record_batch};
use datafusion::arrow::datatypes::SchemaRef;
use datafusion::arrow::util::display::array_value_to_string;
use datafusion::catalog::streaming::StreamingTable;
use datafusion::error::Result;
use datafusion::execution::{SendableRecordBatchStream, TaskContext};
use datafusion::physical_plan::displayable;
use datafusion::physical_plan::stream::RecordBatchStreamAdapter;
use datafusion::physical_plan::streaming::PartitionStream;
use datafusion::prelude::*;
use std::sync::{Arc, atomic::{AtomicUsize, Ordering}};

static READ: AtomicUsize = AtomicUsize::new(0);
#[derive(Debug)]
struct Src { schema: SchemaRef, batches: Vec<RecordBatch> }
impl PartitionStream for Src {
    fn schema(&self) -> &SchemaRef { &self.schema }
    fn execute(&self, _: Arc<TaskContext>) -> SendableRecordBatchStream {
        READ.store(0, Ordering::SeqCst);
        let it = self.batches.clone().into_iter().map(|b| { READ.fetch_add(1, Ordering::SeqCst); Ok(b) });
        Box::pin(RecordBatchStreamAdapter::new(Arc::clone(&self.schema), futures_iter(it)))
    }
}
struct It<I>(I);
impl<I: Iterator + Unpin> futures_core::Stream for It<I> {
    type Item = I::Item;
    fn poll_next(mut self: std::pin::Pin<&mut Self>, _: &mut std::task::Context<'_>) -> std::task::Poll<Option<I::Item>> {
        std::task::Poll::Ready(self.0.next())
    }
}
fn futures_iter<I: Iterator + Unpin>(i: I) -> It<I> { It(i) }
fn cell(a: &ArrayRef, r: usize) -> String {
    if a.is_null(r) { return "null".into(); }
    if let Some(v) = a.as_any().downcast_ref::<Float64Array>() {
        let v = v.value(r);
        return if v.is_nan() { "nan".into() } else { format!("{v:?}") };
    }
    array_value_to_string(a.as_ref(), r).unwrap_or_else(|e| format!("<{e}>"))
}
async fn stream(c: &SessionContext, d: &str) -> Result<()> {
    let (head, sql) = d.split_once('|').unwrap();
    let mut h = head.trim().splitn(5, ' ');
    h.next();
    let (name, size, inf, order) = (h.next().unwrap(), h.next().unwrap().parse::<usize>().unwrap(), h.next().unwrap() == "1", h.next().unwrap_or(""));
    let m = SessionContext::new_with_config(SessionConfig::new().with_target_partitions(1));
    let df = m.sql(sql).await?;
    let schema: SchemaRef = Arc::new(df.schema().as_arrow().clone());
    let bs = df.collect().await?;
    let all = concat_batches(&bs.first().map_or(Arc::clone(&schema), |b| b.schema()), &bs)?;
    let schema = all.schema();
    let mut out = vec![];
    let mut i = 0;
    while i < all.num_rows() {
        let n = size.min(all.num_rows() - i);
        let idx = UInt32Array::from_iter_values(i as u32..(i + n) as u32);
        out.push(take_record_batch(&all, &idx)?);
        i += n;
    }
    let mut keys = vec![];
    for k in order.split(',').map(str::trim).filter(|k| !k.is_empty()) {
        let u = k.to_uppercase();
        keys.push(col(k.split(' ').next().unwrap()).sort(!u.contains(" DESC"), u.contains("NULLS FIRST")));
    }
    let mut t = StreamingTable::try_new(Arc::clone(&schema), vec![Arc::new(Src { schema, batches: out })])?.with_infinite_table(inf);
    if !keys.is_empty() { t = t.with_sort_order(keys); }
    c.deregister_table(name)?;
    c.register_table(name, Arc::new(t))?;
    Ok(())
}
struct Rng(u64);
impl Rng { fn n(&mut self, k: usize) -> usize { self.0 ^= self.0 << 13; self.0 ^= self.0 >> 7; self.0 ^= self.0 << 17; (self.0 % k as u64) as usize } }
/// `@nested NAME BATCH INFINITE SEED ROWS KIND PARTS DESC NULLSFIRST DECLARE`: columns i, p, k (nested dictionary key), c (dense logical class).
/// The same logical NULL child is randomly a null key or a key to a null value; dictionaries are rotated per batch.
fn nested(c: &SessionContext, d: &str) -> Result<()> {
    use datafusion::arrow::{buffer::*, compute::*, datatypes::*, row::{RowConverter, SortField}};
    let h: Vec<&str> = d.split_whitespace().collect();
    let (name, size, inf) = (h[1], h[2].parse::<usize>().unwrap(), h[3] == "1");
    let mut r = Rng(h[4].parse::<u64>().unwrap() * 7919 + 12345);
    for _ in 0..9 { r.n(2); }
    let (n, kind, parts) = (h[5].parse::<usize>().unwrap(), h[6], h[7].parse::<usize>().unwrap());
    let (desc, nf, declare) = (h[8] == "1", h[9] == "1", h[10]);
    type L = Option<Vec<Option<i32>>>;
    let fixed = matches!(kind, "fsl" | "struct");
    let mut rows: Vec<(i64, L)> = (0..n).map(|_| {
        let l = if r.n(7) == 0 { None } else { let m = if kind == "struct" { 1 } else if fixed { 2 } else { r.n(3) }; Some((0..m).map(|_| if r.n(2) == 0 { None } else { Some(r.n(2) as i32) }).collect()) };
        (r.n(parts) as i64, l)
    }).collect();
    let build = |ls: &[L], enc: &mut Option<&mut Rng>| -> ArrayRef {
        let width = if kind == "struct" { 1 } else { 2 };
        let mut child: Vec<Option<i32>> = vec![]; let mut lens = vec![];
        for l in ls { let v = l.clone().unwrap_or_else(|| if fixed { vec![None; width] } else { vec![] }); lens.push(v.len()); child.extend(v); }
        let nulls = NullBuffer::from(ls.iter().map(|l| l.is_some()).collect::<Vec<_>>());
        let vals: ArrayRef = match enc {
            None => Arc::new(Int32Array::from(child)),
            Some(r) => {
                let rot = r.n(6);
                let mut table = vec![None, Some(0), Some(1), None, Some(0), Some(1)]; table.rotate_left(rot);
                let keys: Vec<Option<i8>> = child.iter().map(|v| {
                    let slots: Vec<i8> = (0..6).filter(|&s| table[s as usize] == *v).collect();
                    if v.is_none() && r.n(2) == 0 { None } else { Some(slots[r.n(slots.len())]) }
                }).collect();
                Arc::new(DictionaryArray::<Int8Type>::try_new(Int8Array::from(keys), Arc::new(Int32Array::from(table))).unwrap())
            }
        };
        let f = Arc::new(Field::new("item", vals.data_type().clone(), true));
        match kind {
            "list" | "dlist" | "slist" => {
                let l: ArrayRef = Arc::new(ListArray::new(Arc::clone(&f), OffsetBuffer::from_lengths(lens), vals, if kind == "slist" { None } else { Some(nulls.clone()) }));
                if kind == "slist" { let f = Arc::new(Field::new("a", l.data_type().clone(), true)); Arc::new(StructArray::new(vec![f].into(), vec![l], Some(nulls))) } else { l }
            }
            "large" => Arc::new(LargeListArray::new(f, OffsetBuffer::from_lengths(lens), vals, Some(nulls))),
            "fsl" => Arc::new(FixedSizeListArray::new(f, 2, vals, Some(nulls))),
            "view" => { let mut o = 0i32; let of: Vec<i32> = lens.iter().map(|l| { let x = o; o += *l as i32; x }).collect(); Arc::new(ListViewArray::new(f, of.into(), lens.iter().map(|l| *l as i32).collect::<Vec<_>>().into(), vals, Some(nulls))) }
            "struct" => Arc::new(StructArray::new(vec![Arc::new(Field::new("a", vals.data_type().clone(), true))].into(), vec![vals], Some(nulls))),
            _ => panic!("kind"),
        }
    };
    let opt = SortOptions { descending: desc, nulls_first: nf };
    let plain = build(&rows.iter().map(|x| x.1.clone()).collect::<Vec<_>>(), &mut None);
    let conv = RowConverter::new(vec![SortField::new_with_options(plain.data_type().clone(), opt)])?;
    let enc = conv.convert_columns(&[plain])?;
    let mut order: Vec<usize> = (0..n).collect();
    let bypart = declare.starts_with('p');
    order.sort_by(|&a, &b| if bypart { rows[a].0.cmp(&rows[b].0) } else { std::cmp::Ordering::Equal }.then(enc.row(a).cmp(&enc.row(b))));
    let mut cls: Vec<_> = (0..n).map(|i| enc.row(i).owned()).collect::<Vec<_>>(); cls.sort(); cls.dedup();
    let id: Vec<i64> = order.iter().map(|&i| cls.iter().position(|c| *c == enc.row(i).owned()).unwrap() as i64).collect();
    rows = order.iter().map(|&i| rows[i].clone()).collect();
    let mut bs = vec![]; let mut s = 0;
    while s < n {
        let e = (s + size).min(n);
        let ls: Vec<L> = rows[s..e].iter().map(|x| x.1.clone()).collect();
        let k = build(&ls, &mut Some(&mut r));
        bs.push(RecordBatch::try_from_iter_with_nullable([
            ("i", Arc::new(Int64Array::from_iter_values(s as i64..e as i64)) as ArrayRef, true),
            ("p", Arc::new(Int64Array::from_iter_values(rows[s..e].iter().map(|x| x.0))) as ArrayRef, true),
            ("k", k, true), ("c", Arc::new(Int64Array::from(id[s..e].to_vec())) as ArrayRef, true)])?);
        s = e;
    }
    let schema = bs[0].schema();
    let mut keys = vec![];
    if bypart { keys.push(col("p").sort(true, false)); }
    if declare.contains('k') { keys.push(col("k").sort(!desc, nf)); }
    let mut t = StreamingTable::try_new(Arc::clone(&schema), vec![Arc::new(Src { schema, batches: bs })])?.with_infinite_table(inf);
    if !keys.is_empty() { t = t.with_sort_order(keys); }
    c.deregister_table(name)?;
    c.register_table(name, Arc::new(t))?;
    Ok(())
}
async fn query(c: &SessionContext, q: &str) -> Result<()> {
    let plan = c.sql(q).await?.create_physical_plan().await?;
    let text = displayable(plan.as_ref()).indent(true).to_string();
    let modes: Vec<String> = text.lines().filter_map(|l| {
        let t = l.trim();
        let op = t.split(':').next().unwrap().to_string();
        if op == "BoundedWindowAggExec" { Some(format!("B{}", t.rsplit("mode=").next().unwrap())) }
        else if op == "WindowAggExec" { Some("W".into()) }
        else if op.contains("TopK") || op.contains("SortExec") { Some(op.replace(' ', "")) } else { None }
    }).collect();
    println!("# {}", modes.join(" "));
    if std::env::var("PLAN").is_ok() { println!("{text}"); }
    let mut s = datafusion::physical_plan::execute_stream(plan, c.task_ctx())?;
    while let Some(b) = std::future::poll_fn(|cx| s.as_mut().poll_next(cx)).await {
        let b = b?;
        let read = READ.load(Ordering::SeqCst);
        for r in 0..b.num_rows() {
            println!("{}\t@{read}", b.columns().iter().map(|a| cell(a, r)).collect::<Vec<_>>().join("\t"));
        }
    }
    Ok(())
}
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let a: Vec<String> = std::env::args().collect();
    let b = a.get(2).map_or(8192, |v| v.parse().unwrap());
    let p = a.get(3).map_or(1, |v| v.parse().unwrap());
    let c = SessionContext::new_with_config(SessionConfig::new().with_batch_size(b).with_target_partitions(p).with_information_schema(true));
    let text = std::fs::read_to_string(&a[1]).unwrap();
    for q in text.split("\n;;\n").map(str::trim).filter(|q| !q.is_empty()) {
        let r = if q.starts_with("@nested") { nested(&c, q) } else if q.starts_with("@stream") { stream(&c, q).await } else { query(&c, q).await };
        if let Err(e) = r { println!("# ERROR {}", e.to_string().replace('\n', " | ")); }
        println!("==");
    }
}
