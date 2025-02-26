// Sivert Standard Library - Math Module
// Mathematical functions and constants

import core::*

// ============================================================================
// MATHEMATICAL CONSTANTS
// ============================================================================

const PI: float = 3.141592653589793
const E: float = 2.718281828459045
const TAU: float = 6.283185307179586
const PHI: float = 1.618033988749895  // Golden ratio
const SQRT_2: float = 1.414213562373095
const SQRT_3: float = 1.732050807568877
const LN_2: float = 0.693147180559945
const LN_10: float = 2.302585092994046
const LOG2_E: float = 1.442695040888963
const LOG10_E: float = 0.434294481903252

// ============================================================================
// BASIC FUNCTIONS
// ============================================================================

@intrinsic
function abs(x: float) -> float

@intrinsic
function abs(x: int) -> int

@intrinsic
function sqrt(x: float) -> float

@intrinsic
function cbrt(x: float) -> float  // Cube root

@intrinsic
function pow(base: float, exp: float) -> float

function powi(base: int, exp: int) -> int {
    if exp == 0 { return 1 }
    if exp < 0 { return 0 }  // Integer division
    
    let mut result = 1
    let mut b = base
    let mut e = exp
    
    while e > 0 {
        if e % 2 == 1 {
            result *= b
        }
        b *= b
        e /= 2
    }
    
    result
}

@intrinsic
function exp(x: float) -> float  // e^x

@intrinsic
function exp2(x: float) -> float  // 2^x

@intrinsic
function ln(x: float) -> float  // Natural logarithm

@intrinsic
function log2(x: float) -> float

@intrinsic
function log10(x: float) -> float

function log(x: float, base: float) -> float {
    ln(x) / ln(base)
}

// ============================================================================
// TRIGONOMETRIC FUNCTIONS
// ============================================================================

@intrinsic
function sin(x: float) -> float

@intrinsic
function cos(x: float) -> float

@intrinsic
function tan(x: float) -> float

@intrinsic
function asin(x: float) -> float  // Arc sine

@intrinsic
function acos(x: float) -> float  // Arc cosine

@intrinsic
function atan(x: float) -> float  // Arc tangent

@intrinsic
function atan2(y: float, x: float) -> float  // Arc tangent of y/x

// Hyperbolic functions
@intrinsic
function sinh(x: float) -> float

@intrinsic
function cosh(x: float) -> float

@intrinsic
function tanh(x: float) -> float

@intrinsic
function asinh(x: float) -> float

@intrinsic
function acosh(x: float) -> float

@intrinsic
function atanh(x: float) -> float

// ============================================================================
// ROUNDING FUNCTIONS
// ============================================================================

@intrinsic
function floor(x: float) -> float

@intrinsic
function ceil(x: float) -> float

@intrinsic
function round(x: float) -> float

@intrinsic
function trunc(x: float) -> float  // Truncate towards zero

function round_to(x: float, decimals: int) -> float {
    let multiplier = pow(10.0, decimals as float)
    round(x * multiplier) / multiplier
}

// ============================================================================
// COMPARISON AND SIGN
// ============================================================================

function sign(x: float) -> float {
    if x > 0.0 { 1.0 }
    else if x < 0.0 { -1.0 }
    else { 0.0 }
}

function sign(x: int) -> int {
    if x > 0 { 1 }
    else if x < 0 { -1 }
    else { 0 }
}

function copysign(magnitude: float, sign: float) -> float {
    if sign >= 0.0 {
        abs(magnitude)
    } else {
        -abs(magnitude)
    }
}

// ============================================================================
// ANGLE CONVERSION
// ============================================================================

function to_radians(degrees: float) -> float {
    degrees * (PI / 180.0)
}

function to_degrees(radians: float) -> float {
    radians * (180.0 / PI)
}

// ============================================================================
// SPECIAL FUNCTIONS
// ============================================================================

// Factorial
function factorial(n: int) -> int {
    if n < 0 { panic("Factorial of negative number") }
    if n <= 1 { return 1 }
    
    let mut result = 1
    for i in 2..=n {
        result *= i
    }
    result
}

// Greatest Common Divisor
function gcd(a: int, b: int) -> int {
    let mut x = abs(a)
    let mut y = abs(b)
    
    while y != 0 {
        let temp = y
        y = x % y
        x = temp
    }
    
    x
}

// Least Common Multiple
function lcm(a: int, b: int) -> int {
    if a == 0 || b == 0 { return 0 }
    abs(a * b) / gcd(a, b)
}

// Modulo with proper handling of negatives
function modulo(a: int, b: int) -> int {
    let r = a % b
    if r < 0 {
        if b > 0 { r + b } else { r - b }
    } else {
        r
    }
}

// ============================================================================
// INTERPOLATION
// ============================================================================

function lerp(a: float, b: float, t: float) -> float {
    a + (b - a) * t
}

function inverse_lerp(a: float, b: float, value: float) -> float {
    (value - a) / (b - a)
}

function smoothstep(edge0: float, edge1: float, x: float) -> float {
    let t = clamp((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    t * t * (3.0 - 2.0 * t)
}

// ============================================================================
// STATISTICS
// ============================================================================

function sum<I>(iter: I) -> float where I: Iterator<float> {
    let mut total = 0.0
    for value in iter {
        total += value
    }
    total
}

function mean<I>(iter: I) -> Option<float> where I: Iterator<float> {
    let mut sum = 0.0
    let mut count = 0
    
    for value in iter {
        sum += value
        count += 1
    }
    
    if count == 0 {
        None
    } else {
        Some(sum / (count as float))
    }
}

function median(values: &mut [float]) -> Option<float> {
    if values.is_empty() {
        return None
    }
    
    values.sort()
    let len = values.len()
    
    if len % 2 == 0 {
        let mid = len / 2
        Some((values[mid - 1] + values[mid]) / 2.0)
    } else {
        Some(values[len / 2])
    }
}

function variance<I>(iter: I) -> Option<float> where I: Iterator<float> {
    let values: Vec<float> = iter.collect()
    if values.is_empty() {
        return None
    }
    
    let m = mean(values.iter().copied())?
    let mut sum_sq = 0.0
    
    for value in values {
        let diff = value - m
        sum_sq += diff * diff
    }
    
    Some(sum_sq / (values.len() as float))
}

function std_deviation<I>(iter: I) -> Option<float> where I: Iterator<float> {
    variance(iter).map(|v| sqrt(v))
}

// ============================================================================
// RANDOM NUMBERS
// ============================================================================

struct Random {
    state: u64
}

impl Random {
    function new(seed: u64) -> Random {
        Random { state: seed }
    }
    
    function from_time() -> Random {
        @intrinsic("random_from_time")
    }
    
    // Linear Congruential Generator
    function next(&mut self) -> u64 {
        self.state = self.state * 6364136223846793005u64 + 1442695040888963407u64
        self.state
    }
    
    function next_float(&mut self) -> float {
        (self.next() as float) / (u64::MAX as float)
    }
    
    function next_int(&mut self, min: int, max: int) -> int {
        let range = (max - min + 1) as u64
        min + ((self.next() % range) as int)
    }
    
    function next_bool(&mut self) -> bool {
        (self.next() & 1) == 1
    }
    
    function shuffle<T>(&mut self, slice: &mut [T]) {
        let len = slice.len()
        for i in 0..(len - 1) {
            let j = self.next_int(i as int, (len - 1) as int) as size
            slice.swap(i, j)
        }
    }
}

// ============================================================================
// NUMERIC LIMITS
// ============================================================================

const INT_MIN: int = -2147483648
const INT_MAX: int = 2147483647
const FLOAT_MIN: float = 1.175494e-38
const FLOAT_MAX: float = 3.402823e+38
const FLOAT_EPSILON: float = 1.192093e-07
const FLOAT_INFINITY: float = 1.0 / 0.0
const FLOAT_NEG_INFINITY: float = -1.0 / 0.0
const FLOAT_NAN: float = 0.0 / 0.0

function is_nan(x: float) -> bool {
    x != x
}

function is_infinite(x: float) -> bool {
    x == FLOAT_INFINITY || x == FLOAT_NEG_INFINITY
}

function is_finite(x: float) -> bool {
    !is_nan(x) && !is_infinite(x)
}

function is_normal(x: float) -> bool {
    is_finite(x) && abs(x) >= FLOAT_MIN
}

// ============================================================================
// COMPLEX NUMBERS
// ============================================================================

struct Complex {
    real: float,
    imag: float
}

impl Complex {
    function new(real: float, imag: float) -> Complex {
        Complex { real, imag }
    }
    
    function from_polar(r: float, theta: float) -> Complex {
        Complex {
            real: r * cos(theta),
            imag: r * sin(theta)
        }
    }
    
    function magnitude(&self) -> float {
        sqrt(self.real * self.real + self.imag * self.imag)
    }
    
    function phase(&self) -> float {
        atan2(self.imag, self.real)
    }
    
    function conjugate(&self) -> Complex {
        Complex::new(self.real, -self.imag)
    }
    
    function add(&self, other: &Complex) -> Complex {
        Complex::new(self.real + other.real, self.imag + other.imag)
    }
    
    function sub(&self, other: &Complex) -> Complex {
        Complex::new(self.real - other.real, self.imag - other.imag)
    }
    
    function mul(&self, other: &Complex) -> Complex {
        Complex::new(
            self.real * other.real - self.imag * other.imag,
            self.real * other.imag + self.imag * other.real
        )
    }
    
    function div(&self, other: &Complex) -> Complex {
        let denom = other.real * other.real + other.imag * other.imag
        Complex::new(
            (self.real * other.real + self.imag * other.imag) / denom,
            (self.imag * other.real - self.real * other.imag) / denom
        )
    }
}

impl Display for Complex {
    function fmt(&self) -> string {
        if self.imag >= 0.0 {
            self.real.to_string() + "+" + self.imag.to_string() + "i"
        } else {
            self.real.to_string() + self.imag.to_string() + "i"
        }
    }
}

// ============================================================================
// EXPORTS
// ============================================================================

export *
