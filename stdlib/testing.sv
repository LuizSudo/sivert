// Sivert Standard Library - Testing Framework
// Unit testing and assertion utilities

module testing

import core::*

// Test result
pub enum TestResult {
    Pass,
    Fail(string),
    Skip(string)
}

// Test case
pub struct TestCase {
    name: string,
    function: fn() -> TestResult
}

// Test suite
pub struct TestSuite {
    name: string,
    tests: Vec<TestCase>,
    setup: Option<fn() -> void>,
    teardown: Option<fn() -> void>
}

impl TestSuite {
    pub function new(name: string) -> TestSuite {
        TestSuite {
            name,
            tests: Vec::new(),
            setup: None,
            teardown: None
        }
    }
    
    pub function add_test(&mut self, name: string, test_fn: fn() -> TestResult) -> void {
        self.tests.push(TestCase { name, function: test_fn })
    }
    
    pub function set_setup(&mut self, setup_fn: fn() -> void) -> void {
        self.setup = Some(setup_fn)
    }
    
    pub function set_teardown(&mut self, teardown_fn: fn() -> void) -> void {
        self.teardown = Some(teardown_fn)
    }
    
    pub function run(&self) -> TestSuiteResult {
        let mut passed = 0
        let mut failed = 0
        let mut skipped = 0
        let mut failures = Vec::new()
        
        println("Running test suite: " + self.name)
        
        for test in &self.tests {
            // Run setup
            if let Some(setup) = &self.setup {
                setup()
            }
            
            // Run test
            print("  " + test.name + " ... ")
            let result = (test.function)()
            
            match result {
                TestResult::Pass => {
                    println("✓ PASS")
                    passed += 1
                }
                TestResult::Fail(message) => {
                    println("✗ FAIL")
                    println("    " + message)
                    failed += 1
                    failures.push((test.name.clone(), message))
                }
                TestResult::Skip(reason) => {
                    println("- SKIP (" + reason + ")")
                    skipped += 1
                }
            }
            
            // Run teardown
            if let Some(teardown) = &self.teardown {
                teardown()
            }
        }
        
        TestSuiteResult {
            suite_name: self.name.clone(),
            total: self.tests.len(),
            passed,
            failed,
            skipped,
            failures
        }
    }
}

// Test suite result
pub struct TestSuiteResult {
    suite_name: string,
    total: size,
    passed: size,
    failed: size,
    skipped: size,
    failures: Vec<(string, string)>
}

impl TestSuiteResult {
    pub function is_success(&self) -> bool {
        self.failed == 0
    }
    
    pub function summary(&self) -> string {
        let mut s = "\n"
        s += "Test Results for " + self.suite_name + ":\n"
        s += "  Total:   " + self.total.to_string() + "\n"
        s += "  Passed:  " + self.passed.to_string() + "\n"
        s += "  Failed:  " + self.failed.to_string() + "\n"
        s += "  Skipped: " + self.skipped.to_string() + "\n"
        
        if !self.failures.is_empty() {
            s += "\nFailures:\n"
            for (name, msg) in &self.failures {
                s += "  " + name + ": " + msg + "\n"
            }
        }
        
        s
    }
}

// Assertion functions
pub function assert(condition: bool, message: string) -> TestResult {
    if condition {
        TestResult::Pass
    } else {
        TestResult::Fail("Assertion failed: " + message)
    }
}

pub function assert_eq<T>(left: T, right: T, message: string) -> TestResult where T: Eq + Debug {
    if left == right {
        TestResult::Pass
    } else {
        let msg = message + "\n  left:  " + left.debug() + "\n  right: " + right.debug()
        TestResult::Fail(msg)
    }
}

pub function assert_ne<T>(left: T, right: T, message: string) -> TestResult where T: Eq + Debug {
    if left != right {
        TestResult::Pass
    } else {
        TestResult::Fail(message + " (values are equal)")
    }
}

pub function assert_true(value: bool, message: string) -> TestResult {
    assert(value == true, message)
}

pub function assert_false(value: bool, message: string) -> TestResult {
    assert(value == false, message)
}

pub function assert_some<T>(opt: Option<T>, message: string) -> TestResult {
    match opt {
        Some(_) => TestResult::Pass,
        None => TestResult::Fail(message + " (expected Some, got None)")
    }
}

pub function assert_none<T>(opt: Option<T>, message: string) -> TestResult {
    match opt {
        Some(_) => TestResult::Fail(message + " (expected None, got Some)"),
        None => TestResult::Pass
    }
}

pub function assert_ok<T, E>(result: Result<T, E>, message: string) -> TestResult {
    match result {
        Ok(_) => TestResult::Pass,
        Err(_) => TestResult::Fail(message + " (expected Ok, got Err)")
    }
}

pub function assert_err<T, E>(result: Result<T, E>, message: string) -> TestResult {
    match result {
        Ok(_) => TestResult::Fail(message + " (expected Err, got Ok)"),
        Err(_) => TestResult::Pass
    }
}

// Benchmark support
pub struct Benchmark {
    name: string,
    iterations: size,
    function: fn() -> void
}

impl Benchmark {
    pub function new(name: string, iterations: size, bench_fn: fn() -> void) -> Benchmark {
        Benchmark {
            name,
            iterations,
            function: bench_fn
        }
    }
    
    pub function run(&self) -> BenchmarkResult {
        println("Running benchmark: " + self.name)
        
        // Warmup
        for _ in 0..10 {
            (self.function)()
        }
        
        // Measure
        let start = time::now()
        for _ in 0..self.iterations {
            (self.function)()
        }
        let end = time::now()
        
        let total_time = end - start
        let avg_time = total_time / (self.iterations as float)
        
        BenchmarkResult {
            name: self.name.clone(),
            iterations: self.iterations,
            total_time,
            avg_time
        }
    }
}

pub struct BenchmarkResult {
    name: string,
    iterations: size,
    total_time: float,
    avg_time: float
}

impl BenchmarkResult {
    pub function summary(&self) -> string {
        let mut s = "\n"
        s += "Benchmark: " + self.name + "\n"
        s += "  Iterations: " + self.iterations.to_string() + "\n"
        s += "  Total time: " + self.total_time.to_string() + " s\n"
        s += "  Avg time:   " + self.avg_time.to_string() + " s/iter\n"
        s
    }
}
