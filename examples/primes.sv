// Counts prime numbers in a range using trial division.
// Demonstrates functions, range loops, while loops, if/else, and integer
// arithmetic.

function is_prime(n: int) -> bool {
    if n < 2 {
        return false
    }
    let mut i = 2
    while i * i <= n {
        if n % i == 0 {
            return false
        }
        i = i + 1
    }
    return true
}

function count_primes(limit: int) -> int {
    let mut count = 0
    for n in 0..limit {
        if is_prime(n) {
            count = count + 1
        }
    }
    return count
}

function main() -> int {
    println("Prime count below 100:")
    println(count_primes(100).to_string())
    return 0
}