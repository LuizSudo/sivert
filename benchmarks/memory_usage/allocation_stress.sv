// Benchmark: Memory allocation stress test
// Tests allocator performance and memory usage

import collections::*

struct LargeStruct {
    data: Vec<int>,
    name: string,
    id: int
}

impl LargeStruct {
    function new(size: int, id: int) -> LargeStruct {
        let mut data = Vec::with_capacity(size)
        for i in 0..size {
            data.push(i)
        }
        
        LargeStruct {
            data,
            name: "Object_" + id.to_string(),
            id
        }
    }
}

function allocate_many(count: int, size: int) -> Vec<LargeStruct> {
    let mut objects = Vec::with_capacity(count)
    
    for i in 0..count {
        objects.push(LargeStruct::new(size, i))
    }
    
    objects
}

function main() -> int {
    let object_count = 1000
    let object_size = 1000
    
    println("Allocating " + object_count.to_string() + " objects...")
    let objects = allocate_many(object_count, object_size)
    
    println("Allocated: " + objects.len().to_string() + " objects")
    
    // Access to prevent optimization
    let mut sum = 0
    for obj in &objects {
        sum += obj.id
    }
    
    println("Sum of IDs: " + sum.to_string())
    
    return 0
}
