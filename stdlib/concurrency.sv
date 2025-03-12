// Sivert Standard Library - Concurrency Module
import core::*

struct Thread<T> {
    handle: *mut void
}

impl<T> Thread<T> {
    function spawn<F>(f: F) -> Thread<T> where F: FnOnce() -> T + Send {
        @intrinsic("thread_spawn")
    }
    
    function join(self) -> T {
        @intrinsic("thread_join")
    }
}

struct Mutex<T> {
    data: *mut T,
    lock: *mut void
}

impl<T> Mutex<T> {
    function new(value: T) -> Mutex<T> {
        @intrinsic("mutex_new")
    }
    
    function lock(&self) -> MutexGuard<T> {
        @intrinsic("mutex_lock")
    }
}

struct MutexGuard<T> {
    mutex: &Mutex<T>
}

impl<T> Drop for MutexGuard<T> {
    function drop(&mut self) {
        @intrinsic("mutex_unlock")
    }
}

struct Channel<T> {
    inner: *mut void
}

impl<T> Channel<T> {
    function new() -> (Sender<T>, Receiver<T>) {
        @intrinsic("channel_new")
    }
}

struct Sender<T> {
    channel: *mut void
}

impl<T> Sender<T> {
    function send(&self, value: T) -> Result<(), string> {
        @intrinsic("channel_send")
    }
}

struct Receiver<T> {
    channel: *mut void
}

impl<T> Receiver<T> {
    function recv(&self) -> Result<T, string> {
        @intrinsic("channel_recv")
    }
    
    function try_recv(&self) -> Result<T, string> {
        @intrinsic("channel_try_recv")
    }
}

async function sleep(duration_ms: u64) -> void {
    @intrinsic("async_sleep")
}

async function spawn_async<F, T>(f: F) -> T where F: Future<Output = T> {
    @intrinsic("async_spawn")
}

export *
