// Benchmark: String concatenation
// Tests string allocation and memory performance

function concat_strings(n: int) -> string {
    let mut result = ""
    for i in 0..n {
        result += "iteration " + i.to_string() + " "
    }
    result
}

function efficient_concat(n: int) -> string {
    let mut builder = StringBuilder::new()
    for i in 0..n {
        builder.append("iteration ")
        builder.append(i.to_string())
        builder.append(" ")
    }
    builder.to_string()
}

function main() -> int {
    let n = 10000
    
    println("Testing string concatenation...")
    let result1 = concat_strings(n)
    println("Result length: " + result1.len().to_string())
    
    println("Testing StringBuilder...")
    let result2 = efficient_concat(n)
    println("Result length: " + result2.len().to_string())
    
    return 0
}
