// Sivert Standard Library - String Module
// String manipulation, formatting, and parsing

import core::*
import collections::Vec

// ============================================================================
// STRING TYPE EXTENSIONS
// ============================================================================

impl string {
    // Length and capacity
    function len(&self) -> size {
        @intrinsic("string_len")
    }
    
    function is_empty(&self) -> bool {
        self.len() == 0
    }
    
    function capacity(&self) -> size {
        @intrinsic("string_capacity")
    }
    
    // Character access
    function chars(&self) -> Chars {
        Chars { string: self, pos: 0 }
    }
    
    function bytes(&self) -> &[u8] {
        @intrinsic("string_as_bytes")
    }
    
    function char_at(&self, index: size) -> Option<char> {
        @intrinsic("string_char_at")
    }
    
    // Substrings
    function slice(&self, start: size, end: size) -> string {
        @intrinsic("string_slice")
    }
    
    function substring(&self, start: size, len: size) -> string {
        self.slice(start, start + len)
    }
    
    // Search operations
    function contains(&self, pattern: string) -> bool {
        self.find(pattern).is_some()
    }
    
    function starts_with(&self, prefix: string) -> bool {
        if prefix.len() > self.len() {
            return false
        }
        self.slice(0, prefix.len()) == prefix
    }
    
    function ends_with(&self, suffix: string) -> bool {
        if suffix.len() > self.len() {
            return false
        }
        let start = self.len() - suffix.len()
        self.slice(start, self.len()) == suffix
    }
    
    function find(&self, pattern: string) -> Option<size> {
        @intrinsic("string_find")
    }
    
    function rfind(&self, pattern: string) -> Option<size> {
        @intrinsic("string_rfind")
    }
    
    function find_char(&self, ch: char) -> Option<size> {
        @intrinsic("string_find_char")
    }
    
    // Case operations
    function to_lowercase(&self) -> string {
        @intrinsic("string_to_lowercase")
    }
    
    function to_uppercase(&self) -> string {
        @intrinsic("string_to_uppercase")
    }
    
    // Trimming
    function trim(&self) -> string {
        self.trim_start().trim_end()
    }
    
    function trim_start(&self) -> string {
        @intrinsic("string_trim_start")
    }
    
    function trim_end(&self) -> string {
        @intrinsic("string_trim_end")
    }
    
    function trim_matches<F>(&self, predicate: F) -> string where F: Fn(char) -> bool {
        let start = self.chars()
            .position(|c| !predicate(c))
            .unwrap_or(self.len())
        
        let end = self.chars()
            .rev()
            .position(|c| !predicate(c))
            .map(|i| self.len() - i)
            .unwrap_or(0)
        
        if start >= end {
            return ""
        }
        
        self.slice(start, end)
    }
    
    // Splitting
    function split(&self, delimiter: string) -> Split {
        Split::new(self, delimiter)
    }
    
    function split_whitespace(&self) -> SplitWhitespace {
        SplitWhitespace::new(self)
    }
    
    function lines(&self) -> Lines {
        Lines::new(self)
    }
    
    function split_at(&self, mid: size) -> (string, string) {
        (self.slice(0, mid), self.slice(mid, self.len()))
    }
    
    // Replacement
    function replace(&self, from: string, to: string) -> string {
        @intrinsic("string_replace")
    }
    
    function replace_n(&self, from: string, to: string, count: size) -> string {
        @intrinsic("string_replace_n")
    }
    
    // Repetition and padding
    function repeat(&self, n: size) -> string {
        let mut result = String::with_capacity(self.len() * n)
        for _ in 0..n {
            result.push_str(self)
        }
        result
    }
    
    function pad_left(&self, width: size, fill: char) -> string {
        if self.len() >= width {
            return *self
        }
        
        let padding = width - self.len()
        let mut result = String::with_capacity(width)
        
        for _ in 0..padding {
            result.push(fill)
        }
        result.push_str(self)
        result
    }
    
    function pad_right(&self, width: size, fill: char) -> string {
        if self.len() >= width {
            return *self
        }
        
        let mut result = String::from(*self)
        let padding = width - self.len()
        
        for _ in 0..padding {
            result.push(fill)
        }
        result
    }
    
    // Parsing
    function parse<T>(&self) -> Result<T, ParseError> where T: FromStr {
        T::from_str(self)
    }
}

// ============================================================================
// STRING BUILDER
// ============================================================================

struct StringBuilder {
    buffer: Vec<u8>,
    length: size
}

impl StringBuilder {
    function new() -> StringBuilder {
        StringBuilder::with_capacity(16)
    }
    
    function with_capacity(capacity: size) -> StringBuilder {
        StringBuilder {
            buffer: Vec::with_capacity(capacity),
            length: 0
        }
    }
    
    function append(&mut self, s: string) -> &mut Self {
        let bytes = s.bytes()
        self.buffer.extend_from_slice(bytes)
        self.length += s.len()
        self
    }
    
    function append_char(&mut self, c: char) -> &mut Self {
        @intrinsic("stringbuilder_append_char")
        self.length += 1
        self
    }
    
    function append_line(&mut self, s: string) -> &mut Self {
        self.append(s)
        self.append_char('\n')
        self
    }
    
    function clear(&mut self) {
        self.buffer.clear()
        self.length = 0
    }
    
    function len(&self) -> size {
        self.length
    }
    
    function is_empty(&self) -> bool {
        self.length == 0
    }
    
    function to_string(self) -> string {
        String::from_utf8_unchecked(self.buffer)
    }
}

impl Display for StringBuilder {
    function fmt(&self) -> string {
        String::from_utf8_lossy(&self.buffer)
    }
}

// ============================================================================
// ITERATORS
// ============================================================================

struct Chars {
    string: &string,
    pos: size
}

impl Iterator<char> for Chars {
    function next(&mut self) -> Option<char> {
        if self.pos >= self.string.len() {
            return None
        }
        
        let ch = self.string.char_at(self.pos)?  
        self.pos += 1
        Some(ch)
    }
}

struct Split {
    string: string,
    delimiter: string,
    pos: size,
    finished: bool
}

impl Split {
    function new(string: &string, delimiter: string) -> Split {
        Split {
            string: *string,
            delimiter,
            pos: 0,
            finished: false
        }
    }
}

impl Iterator<string> for Split {
    function next(&mut self) -> Option<string> {
        if self.finished {
            return None
        }
        
        match self.string.slice(self.pos, self.string.len()).find(&self.delimiter) {
            Some(i) => {
                let result = self.string.slice(self.pos, self.pos + i)
                self.pos += i + self.delimiter.len()
                Some(result)
            },
            None => {
                self.finished = true
                Some(self.string.slice(self.pos, self.string.len()))
            }
        }
    }
}

struct SplitWhitespace {
    string: string,
    pos: size
}

impl SplitWhitespace {
    function new(string: &string) -> SplitWhitespace {
        SplitWhitespace {
            string: *string,
            pos: 0
        }
    }
}

impl Iterator<string> for SplitWhitespace {
    function next(&mut self) -> Option<string> {
        while self.pos < self.string.len() {
            let ch = self.string.char_at(self.pos)?
            if !ch.is_whitespace() {
                break
            }
            self.pos += 1
        }
        
        if self.pos >= self.string.len() {
            return None
        }
        
        let start = self.pos
        while self.pos < self.string.len() {
            let ch = self.string.char_at(self.pos)?
            if ch.is_whitespace() {
                break
            }
            self.pos += 1
        }
        
        Some(self.string.slice(start, self.pos))
    }
}

struct Lines {
    string: string,
    pos: size,
    finished: bool
}

impl Lines {
    function new(string: &string) -> Lines {
        Lines {
            string: *string,
            pos: 0,
            finished: false
        }
    }
}

impl Iterator<string> for Lines {
    function next(&mut self) -> Option<string> {
        if self.finished {
            return None
        }
        
        let remaining = self.string.slice(self.pos, self.string.len())
        match remaining.find_char('\n') {
            Some(i) => {
                let line = self.string.slice(self.pos, self.pos + i)
                self.pos += i + 1
                Some(line)
            },
            None => {
                self.finished = true
                if remaining.is_empty() {
                    None
                } else {
                    Some(remaining)
                }
            }
        }
    }
}

// ============================================================================
// FORMATTING
// ============================================================================

enum ParseError {
    InvalidFormat(string),
    InvalidValue(string),
    Overflow,
    Underflow
}

impl Display for ParseError {
    function fmt(&self) -> string {
        match self {
            ParseError::InvalidFormat(s) => "Invalid format: " + s,
            ParseError::InvalidValue(s) => "Invalid value: " + s,
            ParseError::Overflow => "Value overflow",
            ParseError::Underflow => "Value underflow"
        }
    }
}

trait FromStr {
    function from_str(s: &string) -> Result<Self, ParseError>
}

impl FromStr for int {
    function from_str(s: &string) -> Result<int, ParseError> {
        @intrinsic("parse_int")
    }
}

impl FromStr for float {
    function from_str(s: &string) -> Result<float, ParseError> {
        @intrinsic("parse_float")
    }
}

impl FromStr for bool {
    function from_str(s: &string) -> Result<bool, ParseError> {
        match s.to_lowercase().as_str() {
            "true" | "1" | "yes" | "on" => Ok(true),
            "false" | "0" | "no" | "off" => Ok(false),
            _ => Err(ParseError::InvalidValue(*s))
        }
    }
}

// Format trait
trait Format {
    function format(&self, spec: &FormatSpec) -> string
}

struct FormatSpec {
    width: Option<size>,
    precision: Option<size>,
    fill: char,
    align: Alignment,
    sign: Sign
}

enum Alignment {
    Left,
    Right,
    Center
}

enum Sign {
    Plus,
    Minus,
    Space
}

// String formatting function
function format(template: string, args: ...any) -> string {
    @intrinsic("format_string")
}

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

function join<I>(iter: I, separator: string) -> string where I: Iterator<string> {
    let mut result = StringBuilder::new()
    let mut first = true
    
    for item in iter {
        if !first {
            result.append(separator)
        }
        result.append(item)
        first = false
    }
    
    result.to_string()
}

function concat<I>(iter: I) -> string where I: Iterator<string> {
    let mut result = StringBuilder::new()
    for item in iter {
        result.append(item)
    }
    result.to_string()
}

// String comparison ignoring case
function eq_ignore_case(a: &string, b: &string) -> bool {
    a.to_lowercase() == b.to_lowercase()
}

// Levenshtein distance
function levenshtein_distance(a: &string, b: &string) -> size {
    let len_a = a.len()
    let len_b = b.len()
    
    if len_a == 0 { return len_b }
    if len_b == 0 { return len_a }
    
    let mut matrix = Vec::with_capacity((len_a + 1) * (len_b + 1))
    
    for i in 0..=len_a {
        matrix.push(i)
    }
    
    for j in 1..=len_b {
        matrix[j * (len_a + 1)] = j
        
        for i in 1..=len_a {
            let cost = if a.char_at(i - 1) == b.char_at(j - 1) { 0 } else { 1 }
            
            let deletion = matrix[(j - 1) * (len_a + 1) + i] + 1
            let insertion = matrix[j * (len_a + 1) + (i - 1)] + 1
            let substitution = matrix[(j - 1) * (len_a + 1) + (i - 1)] + cost
            
            matrix[j * (len_a + 1) + i] = min(min(deletion, insertion), substitution)
        }
    }
    
    matrix[len_b * (len_a + 1) + len_a]
}

// ============================================================================
// EXPORTS
// ============================================================================

export *
