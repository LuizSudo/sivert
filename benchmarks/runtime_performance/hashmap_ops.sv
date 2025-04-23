// Benchmark: HashMap operations
// Tests hash table performance (insert, lookup, delete)

import collections::*

function benchmark_hashmap(size: int) -> void {
    let mut map = HashMap::new()
    
    // Insert
    for i in 0..size {
        map.insert(i.to_string(), i)
    }
    
    // Lookup
    let mut hits = 0
    for i in 0..size {
        if map.contains_key(&i.to_string()) {
            hits += 1
        }
    }
    
    println("Hits: " + hits.to_string())
    
    // Delete half
    for i in 0..size/2 {
        map.remove(&i.to_string())
    }
    
    println("Final size: " + map.len().to_string())
}

function main() -> int {
    let sizes = vec![1000, 10000, 100000]
    
    for size in sizes {
        println("Benchmarking with size: " + size.to_string())
        benchmark_hashmap(size)
    }
    
    return 0
}
