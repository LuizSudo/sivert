// Ownership and borrow-checking example.
// Memory safety is enforced at compile time: each value has a single owner,
// values can be moved or borrowed, and analysis rejects invalid programs
// before code generation. Generated code does not rely on a runtime garbage
// collector or reference counting.

struct Buffer {
    size: int,
    mark: int
}

function create_buffer(size: int) -> Buffer {
    return Buffer { size: size, mark: 0 }
}

function read_buffer(buffer: &Buffer) {
    // Immutable borrow - read only.
    println("Reading buffer:")
    println(buffer.size.to_string())
}

function mark_buffer(buffer: &mut Buffer, value: int) {
    // Mutable borrow - may modify the referenced value.
    buffer.mark = value
}

function process_buffer(buffer: Buffer) {
    // Ownership is transferred here; `buffer` is released when this
    // function returns.
    println("Processing buffer:")
    println(buffer.size.to_string())
}

function main() -> int {
    let mut buf = create_buffer(100)

    // A temporary immutable borrow; it ends before the mutable borrow below.
    read_buffer(&buf)

    // Mutable borrow of buf, then read the value again from main.
    mark_buffer(&mut buf, 42)
    println("Marked:")
    println(buf.mark.to_string())

    // Ownership is moved into process_buffer; buf is no longer usable here.
    process_buffer(buf)

    // Local values are released when they go out of scope.
    let mut total = 0
    for i in 0..10 {
        total = total + i
    }
    println("Total:")
    println(total.to_string())

    return 0
}