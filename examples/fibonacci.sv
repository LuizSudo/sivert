// Fibonacci sequence calculator
// Demonstrates functions, recursion, and basic control flow

function fibonacci(n: int) -> int {
    if n <= 1 {
        return n
    }
    return fibonacci(n - 1) + fibonacci(n - 2)
}

function main() -> int {
    return fibonacci(10)
}
