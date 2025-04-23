// Benchmark: Vec growth and reallocation
// Tests dynamic array growth performance

import collections::*

function test_vec_growth(initial_capacity: size, final_size: size) -> void {
    let mut vec = Vec::with_capacity(initial_capacity)
    
    for i in 0..final_size {
        vec.push(i as int)
    }
    
    println("Vec size: " + vec.len().to_string())
    println("Vec capacity: " + vec.capacity().to_string())
}

function test_vec_without_capacity(size: size) -> void {
    let mut vec = Vec::new()
    
    for i in 0..size {
        vec.push(i as int)
    }
    
    println("Vec size: " + vec.len().to_string())
    println("Vec capacity: " + vec.capacity().to_string())
}

function main() -> int {
    let size = 1000000
    
    println("Testing with initial capacity...")
    test_vec_growth(size, size)
    
    println("\nTesting without initial capacity...")
    test_vec_without_capacity(size)
    
    return 0
}
