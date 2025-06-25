// Ownership and memory management example
// Demonstrates automatic memory management without GC

struct Buffer {
    data: int[],
    size: int
}

function create_buffer(size: int) -> Buffer {
    let data = allocate_array(size)
    return Buffer { data: data, size: size }
}

function process_buffer(buffer: Buffer) {
    // Ownership transferred here
    println("Processing buffer of size: " + buffer.size.to_string())
    
    for i in 0..buffer.size {
        buffer.data[i] = i * 2
    }
    // Buffer automatically cleaned up when going out of scope
}

function borrow_example(buffer: &Buffer) {
    // Borrowed reference - no ownership transfer
    println("Reading buffer: " + buffer.size.to_string())
    // Cannot modify buffer through immutable reference
}

function main() -> int {
    // Create buffer - 'buf' owns it
    let buf = create_buffer(100)
    
    // Borrow buffer (read-only)
    borrow_example(&buf)
    
    // Transfer ownership to process_buffer
    process_buffer(buf)
    // buf is no longer valid here - moved
    
    // Create another buffer
    let buf2 = create_buffer(50)
    
    // Borrow mutably
    fill_buffer(&mut buf2, 42)
    
    println("Program complete - all memory automatically freed")
    return 0
}

function fill_buffer(buffer: &mut Buffer, value: int) {
    // Mutable borrow - can modify
    for i in 0..buffer.size {
        buffer.data[i] = value
    }
}
