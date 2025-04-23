// Benchmark: Array summation
// Tests loop performance and array access

function sum_array(arr: &[int]) -> int {
    let mut total = 0
    for i in 0..arr.len() {
        total += arr[i]
    }
    total
}

function main() -> int {
    let size = 10000000
    let mut arr = Vec::with_capacity(size)
    
    // Initialize array
    for i in 0..size {
        arr.push(i as int)
    }
    
    // Sum array multiple times
    let iterations = 100
    let mut result = 0
    
    for _ in 0..iterations {
        result = sum_array(&arr)
    }
    
    println("Sum: " + result.to_string())
    return 0
}
