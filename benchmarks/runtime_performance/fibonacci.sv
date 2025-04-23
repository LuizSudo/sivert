// Benchmark: Fibonacci (recursive)
// Tests function call overhead and recursion

function fib(n: int) -> int {
    if n <= 1 {
        return n
    }
    return fib(n - 1) + fib(n - 2)
}

function main() -> int {
    let n = 35
    let result = fib(n)
    println("fib(" + n.to_string() + ") = " + result.to_string())
    return 0
}
