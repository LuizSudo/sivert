// Sivert Standard Library - Core Module
// Provides fundamental types, traits, and utilities

// ============================================================================
// PRIMITIVE TYPE ALIASES
// ============================================================================

type byte = u8
type short = i16
type int = i32
type long = i64
type float = f32
type double = f64
type char = u32  // Unicode code point
type size = usize
type ssize = isize

// ============================================================================
// OPTION TYPE (Maybe/Optional)
// ============================================================================

enum Option<T> {
    Some(T),
    None
}

impl<T> Option<T> {
    function is_some(&self) -> bool {
        match self {
            Some(_) => true,
            None => false
        }
    }
    
    function is_none(&self) -> bool {
        !self.is_some()
    }
    
    function unwrap(self) -> T {
        match self {
            Some(value) => value,
            None => panic("Called unwrap() on None value")
        }
    }
    
    function unwrap_or(self, default: T) -> T {
        match self {
            Some(value) => value,
            None => default
        }
    }
    
    function unwrap_or_else<F>(self, f: F) -> T where F: FnOnce() -> T {
        match self {
            Some(value) => value,
            None => f()
        }
    }
    
    function map<U, F>(self, f: F) -> Option<U> where F: FnOnce(T) -> U {
        match self {
            Some(value) => Some(f(value)),
            None => None
        }
    }
    
    function map_or<U, F>(self, default: U, f: F) -> U where F: FnOnce(T) -> U {
        match self {
            Some(value) => f(value),
            None => default
        }
    }
    
    function and_then<U, F>(self, f: F) -> Option<U> where F: FnOnce(T) -> Option<U> {
        match self {
            Some(value) => f(value),
            None => None
        }
    }
    
    function filter<F>(self, predicate: F) -> Option<T> where F: FnOnce(&T) -> bool {
        match self {
            Some(ref value) if predicate(value) => self,
            _ => None
        }
    }
    
    function ok_or<E>(self, err: E) -> Result<T, E> {
        match self {
            Some(value) => Ok(value),
            None => Err(err)
        }
    }
}

// ============================================================================
// RESULT TYPE (Error Handling)
// ============================================================================

enum Result<T, E> {
    Ok(T),
    Err(E)
}

impl<T, E> Result<T, E> {
    function is_ok(&self) -> bool {
        match self {
            Ok(_) => true,
            Err(_) => false
        }
    }
    
    function is_err(&self) -> bool {
        !self.is_ok()
    }
    
    function ok(self) -> Option<T> {
        match self {
            Ok(value) => Some(value),
            Err(_) => None
        }
    }
    
    function err(self) -> Option<E> {
        match self {
            Ok(_) => None,
            Err(error) => Some(error)
        }
    }
    
    function unwrap(self) -> T {
        match self {
            Ok(value) => value,
            Err(_) => panic("Called unwrap() on Err value")
        }
    }
    
    function unwrap_or(self, default: T) -> T {
        match self {
            Ok(value) => value,
            Err(_) => default
        }
    }
    
    function unwrap_or_else<F>(self, op: F) -> T where F: FnOnce(E) -> T {
        match self {
            Ok(value) => value,
            Err(error) => op(error)
        }
    }
    
    function expect(self, msg: string) -> T {
        match self {
            Ok(value) => value,
            Err(_) => panic(msg)
        }
    }
    
    function map<U, F>(self, op: F) -> Result<U, E> where F: FnOnce(T) -> U {
        match self {
            Ok(value) => Ok(op(value)),
            Err(error) => Err(error)
        }
    }
    
    function map_err<F, O>(self, op: O) -> Result<T, F> where O: FnOnce(E) -> F {
        match self {
            Ok(value) => Ok(value),
            Err(error) => Err(op(error))
        }
    }
    
    function and_then<U, F>(self, op: F) -> Result<U, E> where F: FnOnce(T) -> Result<U, E> {
        match self {
            Ok(value) => op(value),
            Err(error) => Err(error)
        }
    }
}

// ============================================================================
// TRAITS (Interfaces)
// ============================================================================

trait Clone {
    function clone(&self) -> Self
}

trait Copy : Clone {}

trait Default {
    function default() -> Self
}

trait Eq {
    function eq(&self, other: &Self) -> bool
    
    function ne(&self, other: &Self) -> bool {
        !self.eq(other)
    }
}

trait Ord : Eq {
    function cmp(&self, other: &Self) -> Ordering
    
    function lt(&self, other: &Self) -> bool {
        self.cmp(other) == Ordering::Less
    }
    
    function le(&self, other: &Self) -> bool {
        let ord = self.cmp(other)
        ord == Ordering::Less || ord == Ordering::Equal
    }
    
    function gt(&self, other: &Self) -> bool {
        self.cmp(other) == Ordering::Greater
    }
    
    function ge(&self, other: &Self) -> bool {
        let ord = self.cmp(other)
        ord == Ordering::Greater || ord == Ordering::Equal
    }
}

enum Ordering {
    Less,
    Equal,
    Greater
}

trait Display {
    function fmt(&self) -> string
}

trait Debug {
    function debug(&self) -> string
}

trait Iterator<T> {
    function next(&mut self) -> Option<T>
    
    function collect<B>(mut self) -> B where B: FromIterator<T> {
        B::from_iter(self)
    }
    
    function count(mut self) -> size {
        let mut count = 0
        while self.next().is_some() {
            count += 1
        }
        count
    }
    
    function for_each<F>(mut self, f: F) where F: FnMut(T) {
        while let Some(item) = self.next() {
            f(item)
        }
    }
    
    function filter<F>(self, predicate: F) -> Filter<Self, F> where F: FnMut(&T) -> bool {
        Filter::new(self, predicate)
    }
    
    function map<U, F>(self, f: F) -> Map<Self, F> where F: FnMut(T) -> U {
        Map::new(self, f)
    }
}

trait FromIterator<T> {
    function from_iter<I>(iter: I) -> Self where I: Iterator<T>
}

trait IntoIterator {
    type Item
    type IntoIter: Iterator<Self::Item>
    
    function into_iter(self) -> Self::IntoIter
}

// ============================================================================
// INTRINSIC FUNCTIONS (Implemented by compiler)
// ============================================================================

@intrinsic
function print(value: string) -> void

@intrinsic
function println(value: string) -> void

@intrinsic
function panic(message: string) -> never

@intrinsic
function assert(condition: bool, message: string) -> void

@intrinsic
function allocate<T>(count: size) -> *mut T

@intrinsic
function deallocate<T>(ptr: *mut T) -> void

@intrinsic
function memcpy<T>(dest: *mut T, src: *const T, count: size) -> void

@intrinsic
function memset<T>(dest: *mut T, value: T, count: size) -> void

@intrinsic
function size_of<T>() -> size

@intrinsic
function align_of<T>() -> size

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

function min<T>(a: T, b: T) -> T where T: Ord {
    if a.lt(&b) { a } else { b }
}

function max<T>(a: T, b: T) -> T where T: Ord {
    if a.gt(&b) { a } else { b }
}

function clamp<T>(value: T, min_val: T, max_val: T) -> T where T: Ord {
    if value.lt(&min_val) {
        min_val
    } else if value.gt(&max_val) {
        max_val
    } else {
        value
    }
}

function swap<T>(a: &mut T, b: &mut T) -> void {
    let temp = *a
    *a = *b
    *b = temp
}

function abs(x: int) -> int {
    if x < 0 { -x } else { x }
}

function abs(x: float) -> float {
    if x < 0.0 { -x } else { x }
}

// ============================================================================
// RANGE TYPE
// ============================================================================

struct Range {
    start: int,
    end: int
}

impl Range {
    function new(start: int, end: int) -> Range {
        Range { start, end }
    }
    
    function contains(&self, value: int) -> bool {
        value >= self.start && value < self.end
    }
}

impl Iterator<int> for Range {
    let mut current: int
    
    function next(&mut self) -> Option<int> {
        if self.current < self.end {
            let value = self.current
            self.current += 1
            Some(value)
        } else {
            None
        }
    }
}

struct RangeInclusive {
    start: int,
    end: int
}

impl RangeInclusive {
    function new(start: int, end: int) -> RangeInclusive {
        RangeInclusive { start, end }
    }
    
    function contains(&self, value: int) -> bool {
        value >= self.start && value <= self.end
    }
}

// ============================================================================
// EXPORTS
// ============================================================================

export *
