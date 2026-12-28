//! Random typed RANGE offsets through the DataFrame API, in a debug build, against exact arithmetic.
//! N=queries SEED=seed THREADS=n cargo test -p datafusion --test typed_frames -- --nocapture
use datafusion::arrow::array::{ArrayRef, Int64Array, RecordBatch};
use datafusion::arrow::datatypes::{DataType as T, TimeUnit as U, i256};
use datafusion::common::ScalarValue as V;
use datafusion::functions_aggregate::sum::sum_udaf;
use datafusion::logical_expr::expr::{WindowFunction, WindowFunctionDefinition};
use datafusion::logical_expr::{Expr, ExprFunctionExt, WindowFrame, WindowFrameBound as B, WindowFrameUnits};
use datafusion::prelude::*;
use std::collections::BTreeMap;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::sync::{Arc, Mutex};

const S: i128 = 1_000_000_000;
const DAY: i128 = 86_400 * S;
struct R(u64);
impl R {
    fn n(&mut self, n: usize) -> usize { self.0 ^= self.0 << 13; self.0 ^= self.0 >> 7; self.0 ^= self.0 << 17; (self.0.wrapping_mul(0x2545F4914F6CDD1D) >> 33) as usize % n }
    fn of<X: Clone>(&mut self, x: &[X]) -> X { x[self.n(x.len())].clone() }
    fn int(&mut self, min: i128, max: i128) -> i128 {
        let near = [0_i128, 0, 0, 1, 1, -1, 2, -2, 3, 5, 10];
        let v = match self.n(6) { 0 => min + self.of(&near).abs(), 1 => max - self.of(&near).abs(), _ => self.of(&near) };
        v.clamp(min, max)
    }
}
fn unit(u: &U) -> i128 { match u { U::Second => S, U::Millisecond => 1_000_000, U::Microsecond => 1000, U::Nanosecond => 1 } }
fn p10(n: i32) -> i128 { 10_i128.pow(n as u32) }
fn text(v: i128, s: i32) -> String { // v / 10^s
    let sign = if v < 0 { "-" } else { "" };
    if s <= 0 { return format!("{sign}{}", v.abs() * p10(-s)); }
    format!("{sign}{}.{:0w$}", v.abs() / p10(s), v.abs() % p10(s), w = s as usize)
}
fn dec(t: &T, v: i128) -> Option<V> {
    Some(match *t {
        T::Decimal32(p, s) => V::Decimal32(Some(i32::try_from(v).ok().filter(|_| v.abs() < p10(p as i32))?), p, s),
        T::Decimal64(p, s) => V::Decimal64(Some(i64::try_from(v).ok().filter(|_| v.abs() < p10(p as i32))?), p, s),
        T::Decimal128(p, s) => V::Decimal128(Some(v).filter(|v| v.abs() < p10(p as i32)), p, s),
        T::Decimal256(p, s) => V::Decimal256(Some(i256::from_i128(v)), p, s),
        _ => return None,
    })
}
/// A float for v / 10^s, with the noise that a calculation leaves
fn float_offset(r: &mut R, v: i128, s: i32) -> Option<V> {
    if v.abs() >= p10(12) { return None; }
    let f: f64 = text(v, s).parse().unwrap();
    if v.abs() < p10(6) && s <= 3 && r.n(4) == 0 {
        let f = f as f32;
        let k = r.of(&[0.0_f32, 0.0, 1.0, 1.1]);
        return Some(V::Float32(Some(if f.abs() < 1000.0 { (f + k) - k } else { f })));
    }
    if v == 0 { return Some(V::Float64(Some(f))); }
    let k = r.of(&[1.0, 3.3, 7.7, 100.1]);
    let n = r.of(&[3, 7, 10, 60]);
    Some(V::Float64(Some(match r.n(6) {
        0 => f.next_up(), 1 => f.next_down(), 2 if f.abs() < 1e4 => (f + k) - k, 3 if f.abs() < 1e4 => (0..n).map(|_| f / n as f64).sum(), 4 => f * 10.0 / 10.0, _ => f,
    })))
}
/// m / 2^20 in any type that holds it, with its value in scale 9. Its order is exact, and it is never within 1e-9 of a step that it does not hit.
fn tail(r: &mut R, m: i128) -> (V, i128) {
    use datafusion::arrow::datatypes::{ArrowPrimitiveType, Float16Type};
    type Half = <Float16Type as ArrowPrimitiveType>::Native;
    let v = m as f64 / 1048576.0;
    let e = (m * S).div_euclid(1 << 20);
    let single = v as f32;
    // A Float32 stands for a decimal within a millionth of it, so only take one with a short tail
    let plain = m % 1024 == 0 && v.abs() < 8.0;
    let o = match r.n(8) {
        0 | 1 if f64::from(single) == v && plain => V::Float32(Some(single)),
        2 if Half::from_f64(v).to_f64() == v => V::Float16(Some(Half::from_f64(v))),
        3 => V::Utf8(Some(format!("{v:.20}"))),
        6 | 7 => V::Utf8(Some(v.to_string())), // the text that is printed for the float
        _ => V::Float64(Some(v)),
    };
    (o, e)
}
/// A decimal offset near `x` (scale 9), with its exact value
fn decimal_offset(r: &mut R, x: i128) -> (V, i128) {
    loop {
        if std::env::var("FLOATS").is_ok() && r.n(4) == 0 { // a float with an exact binary tail
            let whole = (x / S).clamp(-p10(13), p10(13)) + r.of(&[0, 0, 100_000, 10_000, p10(12), 123_456_789_012]);
            let eighths = whole * 8 + r.n(8) as i128;
            if eighths.abs() < 1 << 23 && r.n(2) == 0 { let f = eighths as f32 / 8.0; if f.abs() < 1e5 { return (V::Float32(Some(f)), eighths * S / 8); } }
            if whole.abs() < p10(13) { return (V::Float64(Some(eighths as f64 / 8.0)), eighths * S / 8); }
        }
        let s = r.of(&[0, 1, 1, 2, 2, 3, 6]);
        let v = x.div_euclid(p10(9 - s)) + r.of(&[0, 0, 0, 1]);
        let e = v * p10(9 - s);
        let s8 = s as i8;
        let o = match if std::env::var("FLOATS").is_ok() && r.n(2) == 0 { 9 } else { r.n(10) } {
            0 | 1 => Some(V::Utf8(Some(text(v, s)))),
            2 => Some(V::LargeUtf8(Some(format!("{v}e-{s}")))),
            3 => dec(&T::Decimal32(9, s8), v), 4 => dec(&T::Decimal64(18, s8), v),
            5 | 6 => dec(&T::Decimal128(r.of(&[30, 38]), s8), v).filter(|d| !d.is_null()), 7 => dec(&T::Decimal256(76, s8), v),
            8 if s == 0 => i64::try_from(v).ok().map(|v| V::Int64(Some(v))),
            9 if std::env::var("FLOATS").is_ok() => float_offset(r, v, s),
            _ => None,
        };
        if let Some(o) = o { return (o, e); }
    }
}
fn time_offset(r: &mut R, x: i128, date: bool, durations: bool) -> (V, i128) {
    loop {
        let x = x + r.of(&[0, 0, 0, 1, -1, 500, 500_000, 500_000_000, -500_000_000, DAY / 2]);
        let days = (x / DAY + r.of(&[0, 0, 0, 1, -1])).clamp(i32::MIN as i128, i32::MAX as i128);
        let rest = x - days * DAY;
        let ms = |v: i128| i32::try_from(v / 1_000_000).ok();
        let o = match r.n(if durations { 8 } else { 5 }) {
            0..3 => i64::try_from(rest).ok().map(|n| (V::new_interval_mdn(0, days as i32, n), x)),
            3 => i64::try_from(x).ok().map(|n| (V::new_interval_mdn(0, 0, n), x)),
            4 => ms(rest).map(|n| (V::new_interval_dt(days as i32, n), days * DAY + n as i128 * 1_000_000)),
            5 => i64::try_from(x / S).ok().map(|n| (V::DurationSecond(Some(n)), n as i128 * S)),
            6 => i64::try_from(x / 1_000_000).ok().map(|n| (V::DurationMillisecond(Some(n)), n as i128 * 1_000_000)),
            _ => i64::try_from(x / 1000).ok().map(|n| (V::DurationMicrosecond(Some(n)), n as i128 * 1000)),
        };
        if let Some(o) = o { return o; }
        if date { return (V::new_interval_mdn(0, 1, 0), DAY); }
    }
}
fn integer_offset(r: &mut R, x: i128) -> (V, i128) {
    loop {
        let v = x + r.of(&[0, 0, 0, 1, -1, 2]);
        let o = match r.n(8) {
            0 => i8::try_from(v).ok().map(V::from), 1 => i64::try_from(v).ok().map(V::from), 2 => u64::try_from(v).ok().map(V::from), 3 => i32::try_from(v).ok().map(V::from), 4 => u8::try_from(v).ok().map(V::from),
            5 => dec(&T::Decimal128(38, 0), v), _ => Some(V::Utf8(Some(v.to_string()))),
        };
        if let Some(o) = o { return (o, v * S); }
    }
}
struct Case { key: T, keys: Vec<Option<(V, i128)>>, start: (bool, V, i128), end: (bool, V, i128), desc: bool, first: bool }
fn case(r: &mut R, durations: bool) -> Case {
    let kind = std::env::var("KIND").ok().map_or_else(|| r.n(4), |k| k.parse().unwrap());
    let key = if kind == 3 {
        r.of(&[T::Int8, T::Int16, T::Int32, T::Int64, T::UInt8, T::UInt32, T::UInt64])
    } else if kind == 4 {
        T::Duration(r.of(&[U::Second, U::Millisecond, U::Microsecond, U::Nanosecond]))
    } else if kind == 0 {
        let s = if std::env::var("PAIRS").is_ok() { r.of(&[0i8, 0, 1, 2, -1, -2, -4, -8]) } else { r.of(&[0i8, 0, 1, 2]) };
        r.of(&[T::Decimal32(6, s), T::Decimal64(12, s), T::Decimal128(6, s), T::Decimal128(if s < 0 { 20 } else { 28 }, s), T::Decimal256(if s < 0 { 20 } else { 28 }, s)])
    } else {
        let u = r.of(&[U::Second, U::Second, U::Millisecond, U::Microsecond, U::Nanosecond]);
        let z = r.of(&[None, None, Some("UTC"), Some("+05:30")]).map(Arc::from);
        if kind == 1 && !durations { r.of(&[T::Date32, T::Date32, T::Date64]) } else { T::Timestamp(u, z) }
    };
    let mut keys = vec![None, None, None];
    let near = |r: &mut R| -> i128 { match &key { // key as (coefficient, exact value)
        T::Decimal32(p, _) | T::Decimal64(p, _) | T::Decimal128(p, _) | T::Decimal256(p, _) => r.int(1 - p10(*p as i32), p10(*p as i32) - 1),
        T::Int8 => r.int(-128, 127), T::Int16 => r.int(-32768, 32767), T::Int32 => r.int(i32::MIN as i128, i32::MAX as i128), T::UInt8 => r.int(0, 255), T::UInt32 => r.int(0, u32::MAX as i128), T::UInt64 => r.int(0, u64::MAX as i128),
        T::Date32 => r.int(i32::MIN as i128, i32::MAX as i128), T::Date64 => r.int(-(1 << 40), 1 << 40) * 86_400_000,
        _ => r.int(i64::MIN as i128, i64::MAX as i128),
    }};
    for _ in 0..7 {
        let v = near(r);
        let k = match &key {
            T::Date32 => (V::Date32(Some(v as i32)), v * DAY),
            T::Date64 => (V::Date64(Some(v as i64)), v * 1_000_000),
            T::Timestamp(u, z) => { let (n, z) = (Some(v as i64), z.clone()); (match u { U::Second => V::TimestampSecond(n, z), U::Millisecond => V::TimestampMillisecond(n, z), U::Microsecond => V::TimestampMicrosecond(n, z), U::Nanosecond => V::TimestampNanosecond(n, z) }, v * unit(u)) }
            T::Int8 => (V::Int8(Some(v as i8)), v * S), T::Int16 => (V::Int16(Some(v as i16)), v * S), T::Int32 => (V::Int32(Some(v as i32)), v * S), T::Int64 => (V::Int64(Some(v as i64)), v * S),
            T::UInt8 => (V::UInt8(Some(v as u8)), v * S), T::UInt32 => (V::UInt32(Some(v as u32)), v * S), T::UInt64 => (V::UInt64(Some(v as u64)), v * S),
            T::Duration(u) => { let n = Some(v as i64); (match u { U::Second => V::DurationSecond(n), U::Millisecond => V::DurationMillisecond(n), U::Microsecond => V::DurationMicrosecond(n), U::Nanosecond => V::DurationNanosecond(n) }, v * unit(u)) }
            t => (dec(t, v).unwrap(), v * p10(9 - match t { T::Decimal32(_, s) | T::Decimal64(_, s) | T::Decimal128(_, s) | T::Decimal256(_, s) => *s as i32, _ => 0 })),
        };
        keys.push(Some(k));
    }
    let (desc, first) = (r.n(2) == 0, r.n(2) == 0);
    keys.sort_by_key(|k| match k { None => (first != true) as i32 * 2, Some(_) => 1 });
    let mut v: Vec<_> = keys.iter().flatten().cloned().collect();
    v.sort_by_key(|k| if desc { -k.1 } else { k.1 });
    let mut v = v.into_iter();
    for k in keys.iter_mut().filter(|k| k.is_some()) { *k = v.next(); }
    let focus = std::env::var("FOCUS").is_ok();
    let x = if kind == 3 { let v = near(r) * S; if r.n(2) == 0 { v } else { -v } } else if focus { r.of(&[i32::MIN, i32::MIN, i32::MIN + 1, i32::MAX]) as i128 * DAY + r.of(&[0, S / 2, S, DAY / 2, DAY - S / 2, 1]) } else if kind == 0 { r.int(-p10(28), p10(28)).clamp(-p10(28) + 1, p10(28) - 1) * r.of(&[1, 1, 100_000_000, 500_000_000, S]) } else { // exact, in scale 9
        match r.n(4) { 0 => r.int(i32::MIN as i128, i32::MAX as i128) * DAY, 1 => r.int(i64::MIN as i128, i64::MAX as i128), 2 => r.int(i64::MIN as i128, i64::MAX as i128) * 1000, _ => r.int(-10, 10) * r.of(&[S, 1_000_000, DAY]) }
    };
    let x = if kind == 0 || kind == 3 { x.clamp(-p10(36), p10(36)) } else { x.clamp((i32::MIN as i128) * DAY, (i32::MAX as i128) * DAY) };
    let date = matches!(key, T::Date32 | T::Date64);
    let offset = |r: &mut R| if kind == 3 { integer_offset(r, x / S) } else if kind == 0 { let y = x + r.of(&[0, 0, S / 10, S / 5, S / 2, -S / 10, S]); decimal_offset(r, y) } else { time_offset(r, x, date, durations) };
    let p = r.n(2) == 0;
    let q = if p && r.n(5) == 0 { false } else { p };
    let (mut a, mut b) = (offset(r), offset(r));
    if kind == 0 && std::env::var("PAIRS").is_ok() && r.n(3) > 0 { // two exact offsets that are nearly equal, or close to a step
        let step = match &key { T::Decimal32(_, s) | T::Decimal64(_, s) | T::Decimal128(_, s) | T::Decimal256(_, s) => 10f64.powi(-*s as i32), _ => 1.0 };
        let whole = if step > 1.0 { r.of(&[0.0, 0.0, 1.0, 3.0]) * step } else { r.n(1000) as f64 };
        let m = (whole * 1048576.0) as i128 + r.of(&[0, 0, 1, 209_715, 524_288, 1_048_575, 1_310_720, 2_097_152]) + r.n(3) as i128;
        let sign = r.of(&[1, 1, 1, -1]);
        let old = (a, b);
        a = tail(r, sign * m);
        let n = m + r.of(&[0, 1, 1, 2, 40, 1000, 1_048_576]) * r.of(&[1, 1, -1]);
        b = tail(r, sign * n);
        // A float that is within its noise of a step counts as that step. Leave those out.
        let step = (step * S as f64).round() as i128;
        let noise = |o: &(V, i128)| { let d = o.1.rem_euclid(step); let d = d.min(step - d); d != 0 && d * if matches!(o.0, V::Float32(_)) || matches!(o.0, V::Float64(Some(v)) if f64::from(v as f32) == v) { 100_000 } else { 10_000_000_000 } < o.1.abs() };
        if noise(&a) || noise(&b) { (a, b) = old; }
    }
    let step = match &key { T::Date32 | T::Date64 => DAY, T::Timestamp(u, _) => unit(u), _ => 1 };
    // Equal months change nothing where no key can lie between the offsets
    if focus && p == q && a.1.min(b.1).div_euclid(step) == a.1.max(b.1).div_euclid(step) && a.1 % step != 0 && b.1 % step != 0 {
        let m = r.of(&[0, i32::MIN, i32::MIN + 1, i32::MAX, 5, -1]);
        let months = |v: &V| match v { V::IntervalMonthDayNano(Some(i)) => Some(V::new_interval_mdn(m, i.days, i.nanoseconds)), _ => None };
        if let (Some(x), Some(y)) = (months(&a.0), months(&b.0)) { a.0 = x; b.0 = y; }
    }
    Case { key, keys, start: (p, a.0, a.1), end: (q, b.0, b.1), desc, first }
}
async fn run(c: &Case) -> datafusion::error::Result<Vec<Option<i64>>> {
    let ctx = SessionContext::new_with_config(SessionConfig::new().with_batch_size(4).with_target_partitions(1));
    let m: ArrayRef = Arc::new(Int64Array::from_iter_values((0..c.keys.len()).map(|i| 1 << i)));
    let null = V::try_from(&c.key)?;
    let k = V::iter_to_array(c.keys.iter().map(|k| k.as_ref().map_or(null.clone(), |k| k.0.clone())))?;
    let df = ctx.read_batch(RecordBatch::try_from_iter_with_nullable([("m", m, true), ("k", k, true)])?)?;
    let bound = |b: &(bool, V, i128)| if b.0 { B::Preceding(b.1.clone()) } else { B::Following(b.1.clone()) };
    let w = Expr::from(WindowFunction::new(WindowFunctionDefinition::AggregateUDF(sum_udaf()), vec![col("m")]))
        .order_by(vec![col("k").sort(!c.desc, c.first)])
        .window_frame(WindowFrame::new_bounds(WindowFrameUnits::Range, bound(&c.start), bound(&c.end))).build()?.alias("s");
    let bs = df.window(vec![w])?.select(vec![col("m"), col("s")])?.sort(vec![col("m").sort(true, true)])?.collect().await?;
    let mut out = vec![];
    for b in bs { for i in 0..b.num_rows() { let V::Int64(v) = V::try_from_array(b.column(1), i)? else { unreachable!() }; out.push(v); } }
    Ok(out)
}
#[test]
fn typed_frames() {
    let env = |k: &str, d: u64| std::env::var(k).ok().and_then(|v| v.parse().ok()).unwrap_or(d);
    let (n, seed, threads) = (env("N", 2000), env("SEED", 1), env("THREADS", 6));
    let durations = std::env::var("DURATIONS").is_ok();
    let tally: Mutex<BTreeMap<String, (usize, String)>> = Mutex::default();
    std::panic::set_hook(Box::new(|_| {}));
    std::thread::scope(|s| for t in 0..threads { let tally = &tally; s.spawn(move || {
        let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
        let mut r = R(seed * 1_000_003 + t * 7919 + 88_172_645_463_325_252);
        for i in 0..n / threads {
            let c = case(&mut r, durations);
            let sign = |p: bool| if p != c.desc { -1 } else { 1 };
            let ends = [sign(c.start.0) * c.start.2, sign(c.end.0) * c.end.2];
            let (lo, hi) = if c.desc { (ends[1], ends[0]) } else { (ends[0], ends[1]) };
            let same = c.start.0 == c.end.0;
            let reversed = same && lo > hi;
            let want: Vec<Option<i64>> = c.keys.iter().map(|x| {
                let v: i64 = c.keys.iter().enumerate().filter(|(_, y)| match (x, y) { (None, None) => true, (Some(x), Some(y)) => (lo..=hi).contains(&(y.1 - x.1)), _ => false }).map(|(i, _)| 1 << i).sum();
                Some(v).filter(|v| *v != 0)
            }).collect();
            let got = catch_unwind(AssertUnwindSafe(|| rt.block_on(run(&c))));
            let kind = if matches!(c.key, T::Timestamp(..) | T::Date32 | T::Date64) { "time" } else if c.key.is_integer() { "integer" } else if c.key.is_decimal() { "decimal" } else { "duration" };
            let what = match &got {
                Err(p) => format!("PANIC {kind} {}", p.downcast_ref::<String>().cloned().or(p.downcast_ref::<&str>().map(|s| s.to_string())).unwrap_or_default().chars().take(90).collect::<String>()),
                Ok(Ok(g)) if reversed => format!("ACCEPTED REVERSED {kind}, rows {}", if *g == want { "right" } else { "WRONG" }),
                Ok(Ok(g)) if *g == want => "right".into(), Ok(Ok(_)) => format!("WRONG {kind}"),
                Ok(Err(e)) => { let e = e.to_string(); let m = e.split(['(', ':', '-', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9']).next().unwrap().to_string() + if e.contains("Invalid window frame") { " Invalid window frame" } else { "" };
                    if e.contains("Overflowing on") || e.contains("does not fit") || e.contains("Can't cast value") || e.contains("too large to store") { format!("offset larger than the key type {kind}") } else if reversed && e.contains("Invalid window frame") { "right (reversed, refused)".into() } else if reversed { format!("other error, reversed {kind}: {m}") } else { format!("REFUSED VALID {kind}: {m}") } }
            };
            let id = t;
            if let Ok(only) = std::env::var("ONLY") { if only.split(',').any(|o| o == format!("{t}:{i}")) { println!("@{t}:{i} {:?} {} {}{:?} .. {}{:?} keys {:?}\n   want {want:?}\n   got  {:?}", c.key, if c.desc { "desc" } else { "asc" }, if c.start.0 { "P" } else { "F" }, c.start.1, if c.end.0 { "P" } else { "F" }, c.end.1, c.keys.iter().map(|k| k.as_ref().map(|k| k.0.to_string())).collect::<Vec<_>>(), got.as_ref().map(|g| g.as_ref().map_err(|e| e.to_string().chars().take(220).collect::<String>())).map_err(|_| "panic")); } }
            let mut t = tally.lock().unwrap();
            if let Ok(f) = std::env::var("LOG") { use std::io::Write; writeln!(std::fs::OpenOptions::new().append(true).create(true).open(f).unwrap(), "{id} {i} {}", what.replace('\n', " ")).unwrap(); }
            let x = t.entry(what).or_insert_with(|| (0, format!("{:?} {} {:?}{:?} .. {:?}{:?}\n      keys {:?}\n      want {want:?}\n      got  {:?}", c.key, if c.desc { "desc" } else { "asc" }, if c.start.0 { "P" } else { "F" }, c.start.1, if c.end.0 { "P" } else { "F" }, c.end.1, c.keys.iter().map(|k| k.as_ref().map(|k| k.0.to_string())).collect::<Vec<_>>(), got.as_ref().map(|g| g.as_ref().map_err(|e| e.to_string().chars().take(300).collect::<String>())).map_err(|_| "panic"))));
            x.0 += 1;
        }
    }); });
    for (k, (n, e)) in tally.lock().unwrap().iter() { println!("{n:7} {k}"); if !k.starts_with("right") { println!("      {e}"); } }
}
