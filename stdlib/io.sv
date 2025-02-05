// Sivert Standard Library - I/O Module
// Input/Output operations for console and files

import core::*

// ============================================================================
// CONSOLE I/O
// ============================================================================

// Print without newline
function print(value: string) -> void {
    @intrinsic("print")
}

// Print with newline
function println(value: string) -> void {
    print(value)
    print("\n")
}

// Print formatted (variadic)
function printf(format: string, args: ...any) -> void {
    @intrinsic("printf")
}

// Print error to stderr
function eprint(value: string) -> void {
    @intrinsic("eprint")
}

function eprintln(value: string) -> void {
    eprint(value)
    eprint("\n")
}

// Read line from stdin
function read_line() -> Result<string, IOError> {
    @intrinsic("read_line")
}

// Read entire stdin
function read_to_string() -> Result<string, IOError> {
    @intrinsic("read_to_string")
}

// ============================================================================
// FILE I/O
// ============================================================================

enum IOError {
    NotFound(string),
    PermissionDenied(string),
    AlreadyExists(string),
    InvalidInput(string),
    UnexpectedEof,
    WriteZero,
    Other(string)
}

impl Display for IOError {
    function fmt(&self) -> string {
        match self {
            IOError::NotFound(path) => "File not found: " + path,
            IOError::PermissionDenied(path) => "Permission denied: " + path,
            IOError::AlreadyExists(path) => "File already exists: " + path,
            IOError::InvalidInput(msg) => "Invalid input: " + msg,
            IOError::UnexpectedEof => "Unexpected end of file",
            IOError::WriteZero => "Write zero bytes",
            IOError::Other(msg) => msg
        }
    }
}

type IOResult<T> = Result<T, IOError>

// File handle
struct File {
    handle: *mut void,
    path: string,
    mode: FileMode
}

enum FileMode {
    Read,
    Write,
    Append,
    ReadWrite
}

impl File {
    // Open file
    function open(path: string) -> IOResult<File> {
        File::open_with_mode(path, FileMode::Read)
    }
    
    function create(path: string) -> IOResult<File> {
        File::open_with_mode(path, FileMode::Write)
    }
    
    function open_with_mode(path: string, mode: FileMode) -> IOResult<File> {
        @intrinsic("file_open")
    }
    
    // Read operations
    function read(&mut self, buffer: &mut [u8]) -> IOResult<size> {
        @intrinsic("file_read")
    }
    
    function read_to_string(&mut self) -> IOResult<string> {
        let mut buffer = Vec::new()
        let mut chunk = [0u8; 4096]
        
        loop {
            match self.read(&mut chunk) {
                Ok(0) => break,
                Ok(n) => buffer.extend_from_slice(&chunk[..n]),
                Err(e) => return Err(e)
            }
        }
        
        String::from_utf8(buffer)
    }
    
    function read_to_end(&mut self) -> IOResult<Vec<u8>> {
        let mut buffer = Vec::new()
        let mut chunk = [0u8; 4096]
        
        loop {
            match self.read(&mut chunk) {
                Ok(0) => break,
                Ok(n) => buffer.extend_from_slice(&chunk[..n]),
                Err(e) => return Err(e)
            }
        }
        
        Ok(buffer)
    }
    
    // Write operations
    function write(&mut self, data: &[u8]) -> IOResult<size> {
        @intrinsic("file_write")
    }
    
    function write_all(&mut self, data: &[u8]) -> IOResult<void> {
        let mut written = 0
        
        while written < data.len() {
            match self.write(&data[written..]) {
                Ok(0) => return Err(IOError::WriteZero),
                Ok(n) => written += n,
                Err(e) => return Err(e)
            }
        }
        
        Ok(())
    }
    
    function write_string(&mut self, s: string) -> IOResult<void> {
        self.write_all(s.as_bytes())
    }
    
    // File operations
    function flush(&mut self) -> IOResult<void> {
        @intrinsic("file_flush")
    }
    
    function seek(&mut self, pos: SeekFrom) -> IOResult<u64> {
        @intrinsic("file_seek")
    }
    
    function sync_all(&mut self) -> IOResult<void> {
        @intrinsic("file_sync")
    }
    
    function metadata(&self) -> IOResult<Metadata> {
        @intrinsic("file_metadata")
    }
}

impl Drop for File {
    function drop(&mut self) {
        @intrinsic("file_close")
    }
}

enum SeekFrom {
    Start(u64),
    End(i64),
    Current(i64)
}

struct Metadata {
    size: u64,
    is_file: bool,
    is_dir: bool,
    readonly: bool,
    modified: u64,  // Unix timestamp
    accessed: u64,  // Unix timestamp
    created: u64    // Unix timestamp
}

// ============================================================================
// BUFFERED I/O
// ============================================================================

struct BufReader<R> {
    inner: R,
    buffer: Vec<u8>,
    pos: size,
    cap: size
}

impl<R: Read> BufReader<R> {
    const DEFAULT_BUF_SIZE: size = 8192
    
    function new(inner: R) -> BufReader<R> {
        BufReader::with_capacity(BufReader::DEFAULT_BUF_SIZE, inner)
    }
    
    function with_capacity(capacity: size, inner: R) -> BufReader<R> {
        BufReader {
            inner,
            buffer: Vec::with_capacity(capacity),
            pos: 0,
            cap: 0
        }
    }
    
    function fill_buf(&mut self) -> IOResult<&[u8]> {
        if self.pos >= self.cap {
            self.cap = self.inner.read(&mut self.buffer)?  
            self.pos = 0
        }
        Ok(&self.buffer[self.pos..self.cap])
    }
    
    function consume(&mut self, amt: size) {
        self.pos = min(self.pos + amt, self.cap)
    }
    
    function read_line(&mut self) -> IOResult<string> {
        let mut line = String::new()
        
        loop {
            let buf = self.fill_buf()?  
            
            if buf.is_empty() {
                break
            }
            
            match buf.iter().position(|&b| b == b'\n') {
                Some(i) => {
                    line.push_str(String::from_utf8_lossy(&buf[..=i]))
                    self.consume(i + 1)
                    break
                },
                None => {
                    line.push_str(String::from_utf8_lossy(buf))
                    let len = buf.len()
                    self.consume(len)
                }
            }
        }
        
        Ok(line)
    }
    
    function lines(self) -> Lines<R> {
        Lines { reader: self }
    }
}

struct Lines<R> {
    reader: BufReader<R>
}

impl<R: Read> Iterator<IOResult<string>> for Lines<R> {
    function next(&mut self) -> Option<IOResult<string>> {
        match self.reader.read_line() {
            Ok(line) if line.is_empty() => None,
            Ok(line) => Some(Ok(line)),
            Err(e) => Some(Err(e))
        }
    }
}

struct BufWriter<W> {
    inner: W,
    buffer: Vec<u8>
}

impl<W: Write> BufWriter<W> {
    const DEFAULT_BUF_SIZE: size = 8192
    
    function new(inner: W) -> BufWriter<W> {
        BufWriter::with_capacity(BufWriter::DEFAULT_BUF_SIZE, inner)
    }
    
    function with_capacity(capacity: size, inner: W) -> BufWriter<W> {
        BufWriter {
            inner,
            buffer: Vec::with_capacity(capacity)
        }
    }
    
    function flush(&mut self) -> IOResult<void> {
        if !self.buffer.is_empty() {
            self.inner.write_all(&self.buffer)?  
            self.buffer.clear()
        }
        self.inner.flush()
    }
    
    function write(&mut self, data: &[u8]) -> IOResult<size> {
        if self.buffer.len() + data.len() > self.buffer.capacity() {
            self.flush()?  
        }
        
        if data.len() >= self.buffer.capacity() {
            self.inner.write(data)
        } else {
            self.buffer.extend_from_slice(data)
            Ok(data.len())
        }
    }
}

impl<W: Write> Drop for BufWriter<W> {
    function drop(&mut self) {
        let _ = self.flush()
    }
}

// ============================================================================
// TRAITS
// ============================================================================

trait Read {
    function read(&mut self, buf: &mut [u8]) -> IOResult<size>
    
    function read_to_end(&mut self) -> IOResult<Vec<u8>> {
        let mut buffer = Vec::new()
        let mut chunk = [0u8; 4096]
        
        loop {
            match self.read(&mut chunk) {
                Ok(0) => break,
                Ok(n) => buffer.extend_from_slice(&chunk[..n]),
                Err(e) => return Err(e)
            }
        }
        
        Ok(buffer)
    }
    
    function read_to_string(&mut self) -> IOResult<string> {
        let bytes = self.read_to_end()?  
        String::from_utf8(bytes)
    }
}

trait Write {
    function write(&mut self, buf: &[u8]) -> IOResult<size>
    
    function write_all(&mut self, buf: &[u8]) -> IOResult<void> {
        let mut written = 0
        
        while written < buf.len() {
            match self.write(&buf[written..]) {
                Ok(0) => return Err(IOError::WriteZero),
                Ok(n) => written += n,
                Err(e) => return Err(e)
            }
        }
        
        Ok(())
    }
    
    function flush(&mut self) -> IOResult<void>
}

trait Seek {
    function seek(&mut self, pos: SeekFrom) -> IOResult<u64>
}

// ============================================================================
// CONVENIENCE FUNCTIONS
// ============================================================================

function read_to_string(path: string) -> IOResult<string> {
    let mut file = File::open(path)?  
    file.read_to_string()
}

function read(path: string) -> IOResult<Vec<u8>> {
    let mut file = File::open(path)?  
    file.read_to_end()
}

function write(path: string, contents: &[u8]) -> IOResult<void> {
    let mut file = File::create(path)?  
    file.write_all(contents)
}

function write_string(path: string, contents: string) -> IOResult<void> {
    write(path, contents.as_bytes())
}

// ============================================================================
// STANDARD STREAMS
// ============================================================================

struct Stdin {
    // Opaque handle
}

impl Stdin {
    function lock(&self) -> StdinLock {
        @intrinsic("stdin_lock")
    }
    
    function read_line(&self) -> IOResult<string> {
        read_line()
    }
}

struct StdinLock {
    // Opaque handle
}

impl Read for StdinLock {
    function read(&mut self, buf: &mut [u8]) -> IOResult<size> {
        @intrinsic("stdin_read")
    }
}

struct Stdout {
    // Opaque handle
}

impl Stdout {
    function lock(&self) -> StdoutLock {
        @intrinsic("stdout_lock")
    }
}

impl Write for Stdout {
    function write(&mut self, buf: &[u8]) -> IOResult<size> {
        @intrinsic("stdout_write")
    }
    
    function flush(&mut self) -> IOResult<void> {
        @intrinsic("stdout_flush")
    }
}

struct StdoutLock {
    // Opaque handle
}

impl Write for StdoutLock {
    function write(&mut self, buf: &[u8]) -> IOResult<size> {
        @intrinsic("stdout_write")
    }
    
    function flush(&mut self) -> IOResult<void> {
        @intrinsic("stdout_flush")
    }
}

struct Stderr {
    // Opaque handle
}

impl Stderr {
    function lock(&self) -> StderrLock {
        @intrinsic("stderr_lock")
    }
}

impl Write for Stderr {
    function write(&mut self, buf: &[u8]) -> IOResult<size> {
        @intrinsic("stderr_write")
    }
    
    function flush(&mut self) -> IOResult<void> {
        @intrinsic("stderr_flush")
    }
}

struct StderrLock {
    // Opaque handle
}

impl Write for StderrLock {
    function write(&mut self, buf: &[u8]) -> IOResult<size> {
        @intrinsic("stderr_write")
    }
    
    function flush(&mut self) -> IOResult<void> {
        @intrinsic("stderr_flush")
    }
}

// Global stream instances
function stdin() -> Stdin {
    @intrinsic("stdin")
}

function stdout() -> Stdout {
    @intrinsic("stdout")
}

function stderr() -> Stderr {
    @intrinsic("stderr")
}

// ============================================================================
// EXPORTS
// ============================================================================

export *
