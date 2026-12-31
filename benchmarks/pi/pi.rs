// Midpoint Riemann sum: pi = integral from 0 to 1 of 4 / (1 + x^2) dx
// Same algorithm as pi.c and pi.mtm for fair performance comparison.

fn compute_pi(n: i64) -> f64 {
    let step = 1.0_f64 / (n as f64);
    let mut sum = 0.0_f64;
    let mut i: i64 = 0;
    while i < n {
        let x = ((i as f64) + 0.5_f64) * step;
        sum = sum + 4.0_f64 / (1.0_f64 + x * x);
        i = i + 1;
    }
    step * sum
}

fn main() {
    let n: i64 = 100_000_000;
    let pi = compute_pi(n);
    println!("{:.12}", pi);
}
