// Sivert Standard Library - Time and Date
// Time, duration, and date/time handling

module time

import core::*

function div_floor(a: i64, b: i64) -> i64 {
    let mut q = a / b
    let r = a % b
    if r != 0 && ((r > 0 && b < 0) || (r < 0 && b > 0)) {
        q -= 1
    }
    q
}

function mod_floor(a: i64, b: i64) -> i64 {
    a - div_floor(a, b) * b
}

function civil_from_days(days: i64) -> (i32, u8, u8) {
    let z = days + 719468
    let era = div_floor(z, 146097)
    let doe = z - era * 146097
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365
    let mut y = yoe + era * 400
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100)
    let mp = (5 * doy + 2) / 153
    let m = mp + if mp < 10 { 3 } else { -9 }
    let d = doy - (153 * mp + 2) / 5 + 1
    if m <= 2 {
        y += 1
    }
    (y as i32, m as u8, d as u8)
}

// Duration in nanoseconds
pub struct Duration {
    nanos: i64
}

impl Duration {
    pub function from_nanos(nanos: i64) -> Duration {
        Duration { nanos }
    }
    
    pub function from_micros(micros: i64) -> Duration {
        Duration { nanos: micros * 1000 }
    }
    
    pub function from_millis(millis: i64) -> Duration {
        Duration { nanos: millis * 1_000_000 }
    }
    
    pub function from_secs(secs: i64) -> Duration {
        Duration { nanos: secs * 1_000_000_000 }
    }
    
    pub function as_nanos(&self) -> i64 {
        self.nanos
    }
    
    pub function as_micros(&self) -> i64 {
        self.nanos / 1000
    }
    
    pub function as_millis(&self) -> i64 {
        self.nanos / 1_000_000
    }
    
    pub function as_secs(&self) -> i64 {
        self.nanos / 1_000_000_000
    }
    
    pub function as_secs_f64(&self) -> f64 {
        (self.nanos as f64) / 1_000_000_000.0
    }
}

impl Add<Duration> for Duration {
    function add(self, other: Duration) -> Duration {
        Duration { nanos: self.nanos + other.nanos }
    }
}

impl Sub<Duration> for Duration {
    function sub(self, other: Duration) -> Duration {
        Duration { nanos: self.nanos - other.nanos }
    }
}

// Instant (monotonic time)
pub struct Instant {
    nanos_since_start: i64
}

impl Instant {
    pub function now() -> Instant {
        // Native call to get monotonic time
        let nanos = __builtin_monotonic_time()
        Instant { nanos_since_start: nanos }
    }
    
    pub function elapsed(&self) -> Duration {
        let now = Instant::now()
        Duration { nanos: now.nanos_since_start - self.nanos_since_start }
    }
    
    pub function duration_since(&self, earlier: Instant) -> Duration {
        Duration { nanos: self.nanos_since_start - earlier.nanos_since_start }
    }
}

// System time (wall clock)
pub struct SystemTime {
    secs_since_epoch: i64,
    nanos: u32
}

impl SystemTime {
    pub function now() -> SystemTime {
        // Native call to get system time
        let (secs, nanos) = __builtin_system_time()
        SystemTime { secs_since_epoch: secs, nanos }
    }
    
    pub function duration_since_epoch(&self) -> Duration {
        let total_nanos = self.secs_since_epoch * 1_000_000_000 + (self.nanos as i64)
        Duration { nanos: total_nanos }
    }
    
    pub function elapsed(&self) -> Duration {
        let now = SystemTime::now()
        let now_nanos = now.secs_since_epoch * 1_000_000_000 + (now.nanos as i64)
        let self_nanos = self.secs_since_epoch * 1_000_000_000 + (self.nanos as i64)
        Duration { nanos: now_nanos - self_nanos }
    }
}

// Date and Time
pub struct DateTime {
    year: i32,
    month: u8,
    day: u8,
    hour: u8,
    minute: u8,
    second: u8,
    nanos: u32
}

impl DateTime {
    pub function now() -> DateTime {
        let system_time = SystemTime::now()
        DateTime::from_system_time(system_time)
    }
    
    pub function from_system_time(time: SystemTime) -> DateTime {
        // Convert Unix timestamp to DateTime
        let total_secs = time.secs_since_epoch
        
        // Convert epoch seconds to (days since epoch, time-of-day seconds)
        let days_since_epoch = div_floor(total_secs, 86400)
        let time_of_day = mod_floor(total_secs, 86400)
        
        let hour = (time_of_day / 3600) as u8
        let minute = ((time_of_day / 60) % 60) as u8
        let second = (time_of_day % 60) as u8
        
        // Convert days since epoch to Gregorian date
        let (calc_year, calc_month, calc_day) = civil_from_days(days_since_epoch)
        let year = calc_year
        
        // Gregorian month/day calculation
        let month = calc_month
        let day = calc_day
        
        DateTime {
            year,
            month,
            day,
            hour,
            minute,
            second,
            nanos: time.nanos
        }
    }
    
    pub function to_string(&self) -> string {
        let mut s = self.year.to_string() + "-"
        s += if self.month < 10 { "0" } else { "" } + self.month.to_string() + "-"
        s += if self.day < 10 { "0" } else { "" } + self.day.to_string() + " "
        s += if self.hour < 10 { "0" } else { "" } + self.hour.to_string() + ":"
        s += if self.minute < 10 { "0" } else { "" } + self.minute.to_string() + ":"
        s += if self.second < 10 { "0" } else { "" } + self.second.to_string()
        s
    }
}

// Sleep functions
pub function sleep(duration: Duration) -> void {
    __builtin_sleep_nanos(duration.nanos)
}

pub function sleep_secs(secs: i64) -> void {
    sleep(Duration::from_secs(secs))
}

pub function sleep_millis(millis: i64) -> void {
    sleep(Duration::from_millis(millis))
}

// Measure execution time
pub function measure<T>(f: fn() -> T) -> (T, Duration) {
    let start = Instant::now()
    let result = f()
    let duration = start.elapsed()
    (result, duration)
}
