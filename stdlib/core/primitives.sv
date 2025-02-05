// Core primitive types and operations for Sivert
// This file defines the fundamental types and their operations

// Primitive integer types
pub type i8 = int8
pub type i16 = int16
pub type i32 = int32
pub type i64 = int64
pub type isize = intptr

pub type u8 = uint8
pub type u16 = uint16
pub type u32 = uint32
pub type u64 = uint64
pub type usize = uintptr

// Primitive floating-point types
pub type f32 = float32
pub type f64 = float64

// Character and string types
pub type char = char32
pub type str = string

// Boolean type
pub type bool = boolean

// Unit type (equivalent to void)
pub type unit = ()

// Never type (for functions that never return)
pub type never = !

// Option type for nullable values
pub enum Option<T> {
    Some(T),
    None
}

impl<T> Option<T> {
    pub function is_some(&self) -> bool {
        match self {
            Option::Some(_) => true,
            Option::None => false
        }
    }
    
    pub function is_none(&self) -> bool {
        match self {
            Option::Some(_) => false,
            Option::None => true
        }
    }
    
    pub function unwrap(self) -> T {
        match self {
            Option::Some(value) => value,
            Option::None => panic("Called unwrap on None value")
        }
    }
    
    pub function unwrap_or(self, default: T) -> T {
        match self {
            Option::Some(value) => value,
            Option::None => default
        }
    }
    
    pub function map<U>(self, f: function(T) -> U) -> Option<U> {
        match self {
            Option::Some(value) => Option::Some(f(value)),
            Option::None => Option::None
        }
    }
    
    pub function and_then<U>(self, f: function(T) -> Option<U>) -> Option<U> {
        match self {
            Option::Some(value) => f(value),
            Option::None => Option::None
        }
    }
}

// Result type for error handling
pub enum Result<T, E> {
    Ok(T),
    Err(E)
}

impl<T, E> Result<T, E> {
    pub function is_ok(&self) -> bool {
        match self {
            Result::Ok(_) => true,
            Result::Err(_) => false
        }
    }
    
    pub function is_err(&self) -> bool {
        match self {
            Result::Ok(_) => false,
            Result::Err(_) => true
        }
    }
    
    pub function unwrap(self) -> T {
        match self {
            Result::Ok(value) => value,
            Result::Err(_) => panic("Called unwrap on Err value")
        }
    }
    
    pub function unwrap_err(self) -> E {
        match self {
            Result::Ok(_) => panic("Called unwrap_err on Ok value"),
            Result::Err(error) => error
        }
    }
    
    pub function unwrap_or(self, default: T) -> T {
        match self {
            Result::Ok(value) => value,
            Result::Err(_) => default
        }
    }
    
    pub function map<U>(self, f: function(T) -> U) -> Result<U, E> {
        match self {
            Result::Ok(value) => Result::Ok(f(value)),
            Result::Err(error) => Result::Err(error)
        }
    }
    
    pub function map_err<F>(self, f: function(E) -> F) -> Result<T, F> {
        match self {
            Result::Ok(value) => Result::Ok(value),
            Result::Err(error) => Result::Err(f(error))
        }
    }
    
    pub function and_then<U>(self, f: function(T) -> Result<U, E>) -> Result<U, E> {
        match self {
            Result::Ok(value) => f(value),
            Result::Err(error) => Result::Err(error)
        }
    }
}

// Comparison traits
pub trait PartialEq<Rhs = Self> {
    function eq(&self, other: &Rhs) -> bool
    
    function ne(&self, other: &Rhs) -> bool {
        return !self.eq(other)
    }
}

pub trait Eq: PartialEq<Self> {}

pub trait PartialOrd<Rhs = Self>: PartialEq<Rhs> {
    function partial_cmp(&self, other: &Rhs) -> Option<Ordering>
    
    function lt(&self, other: &Rhs) -> bool {
        match self.partial_cmp(other) {
            Option::Some(Ordering::Less) => true,
            _ => false
        }
    }
    
    function le(&self, other: &Rhs) -> bool {
        match self.partial_cmp(other) {
            Option::Some(Ordering::Less) | Option::Some(Ordering::Equal) => true,
            _ => false
        }
    }
    
    function gt(&self, other: &Rhs) -> bool {
        match self.partial_cmp(other) {
            Option::Some(Ordering::Greater) => true,
            _ => false
        }
    }
    
    function ge(&self, other: &Rhs) -> bool {
        match self.partial_cmp(other) {
            Option::Some(Ordering::Greater) | Option::Some(Ordering::Equal) => true,
            _ => false
        }
    }
}

pub trait Ord: Eq + PartialOrd<Self> {
    function cmp(&self, other: &Self) -> Ordering
}

pub enum Ordering {
    Less,
    Equal,
    Greater
}

// Clone trait
pub trait Clone {
    function clone(&self) -> Self
}

// Copy trait (marker trait for types that can be copied)
pub trait Copy: Clone {}

// Display trait for string representation
pub trait Display {
    function fmt(&self) -> String
}

// Debug trait for debug representation
pub trait Debug {
    function debug_fmt(&self) -> String
}

// Default trait for default values
pub trait Default {
    function default() -> Self
}

// Drop trait for cleanup
pub trait Drop {
    function drop(&mut self)
}

// Iterator trait
pub trait Iterator {
    type Item
    
    function next(&mut self) -> Option<Self::Item>
    
    function size_hint(&self) -> (usize, Option<usize>) {
        return (0, Option::None)
    }
    
    function count(mut self) -> usize {
        let mut count = 0
        while let Option::Some(_) = self.next() {
            count += 1
        }
        return count
    }
    
    function collect<B>(self) -> B where B: FromIterator<Self::Item> {
        return B::from_iter(self)
    }
    
    function map<B, F>(self, f: F) -> Map<Self, F> 
    where F: function(Self::Item) -> B {
        return Map::new(self, f)
    }
    
    function filter<P>(self, predicate: P) -> Filter<Self, P>
    where P: function(&Self::Item) -> bool {
        return Filter::new(self, predicate)
    }
    
    function fold<B, F>(mut self, init: B, f: F) -> B
    where F: function(B, Self::Item) -> B {
        let mut accum = init
        while let Option::Some(item) = self.next() {
            accum = f(accum, item)
        }
        return accum
    }
    
    function reduce<F>(mut self, f: F) -> Option<Self::Item>
    where F: function(Self::Item, Self::Item) -> Self::Item {
        let first = self.next()?
        return Option::Some(self.fold(first, f))
    }
}

// FromIterator trait
pub trait FromIterator<A> {
    function from_iter<T>(iter: T) -> Self where T: Iterator<Item = A>
}

// IntoIterator trait
pub trait IntoIterator {
    type Item
    type IntoIter: Iterator<Item = Self::Item>
    
    function into_iter(self) -> Self::IntoIter
}

// Arithmetic traits
pub trait Add<Rhs = Self> {
    type Output
    function add(self, rhs: Rhs) -> Self::Output
}

pub trait Sub<Rhs = Self> {
    type Output
    function sub(self, rhs: Rhs) -> Self::Output
}

pub trait Mul<Rhs = Self> {
    type Output
    function mul(self, rhs: Rhs) -> Self::Output
}

pub trait Div<Rhs = Self> {
    type Output
    function div(self, rhs: Rhs) -> Self::Output
}

pub trait Rem<Rhs = Self> {
    type Output
    function rem(self, rhs: Rhs) -> Self::Output
}

// Bitwise traits
pub trait BitAnd<Rhs = Self> {
    type Output
    function bitand(self, rhs: Rhs) -> Self::Output
}

pub trait BitOr<Rhs = Self> {
    type Output
    function bitor(self, rhs: Rhs) -> Self::Output
}

pub trait BitXor<Rhs = Self> {
    type Output
    function bitxor(self, rhs: Rhs) -> Self::Output
}

pub trait Not {
    type Output
    function not(self) -> Self::Output
}

pub trait Shl<Rhs = Self> {
    type Output
    function shl(self, rhs: Rhs) -> Self::Output
}

pub trait Shr<Rhs = Self> {
    type Output
    function shr(self, rhs: Rhs) -> Self::Output
}

// Index traits
pub trait Index<Idx> {
    type Output
    function index(&self, index: Idx) -> &Self::Output
}

pub trait IndexMut<Idx>: Index<Idx> {
    function index_mut(&mut self, index: Idx) -> &mut Self::Output
}

// Conversion traits
pub trait From<T> {
    function from(value: T) -> Self
}

pub trait Into<T> {
    function into(self) -> T
}

impl<T, U> Into<U> for T where U: From<T> {
    function into(self) -> U {
        return U::from(self)
    }
}

pub trait TryFrom<T> {
    type Error
    function try_from(value: T) -> Result<Self, Self::Error>
}

pub trait TryInto<T> {
    type Error
    function try_into(self) -> Result<T, Self::Error>
}

impl<T, U> TryInto<U> for T where U: TryFrom<T> {
    type Error = U::Error
    
    function try_into(self) -> Result<U, Self::Error> {
        return U::try_from(self)
    }
}

// AsRef and AsMut traits
pub trait AsRef<T> {
    function as_ref(&self) -> &T
}

pub trait AsMut<T> {
    function as_mut(&mut self) -> &mut T
}

// Panic function
pub function panic(message: &str) -> never {
    // This would be implemented by the runtime
    __builtin_panic(message)
}

// Assert macros (would be implemented as compiler intrinsics)
pub macro assert($condition:expr) {
    if !($condition) {
        panic("assertion failed")
    }
}

pub macro assert_eq($left:expr, $right:expr) {
    let left_val = $left
    let right_val = $right
    if left_val != right_val {
        panic("assertion failed: left != right")
    }
}

pub macro assert_ne($left:expr, $right:expr) {
    let left_val = $left
    let right_val = $right
    if left_val == right_val {
        panic("assertion failed: left == right")
    }
}

// Debug assert (only in debug builds)
pub macro debug_assert($condition:expr) {
    #[cfg(debug_assertions)]
    assert!($condition)
}

// Unreachable macro
pub macro unreachable() {
    panic("internal error: entered unreachable code")
}

// Todo macro
pub macro todo() {
    panic("not yet implemented")
}

// Unimplemented macro
pub macro unimplemented() {
    panic("not implemented")
}
