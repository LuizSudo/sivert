// Sivert Standard Library - Collections Module
import core::*

// Vec - Dynamic array
struct Vec<T> {
    data: *mut T,
    len: size,
    capacity: size
}

impl<T> Vec<T> {
    function new() -> Vec<T> {
        Vec { data: null, len: 0, capacity: 0 }
    }
    
    function with_capacity(cap: size) -> Vec<T> {
        Vec { data: allocate<T>(cap), len: 0, capacity: cap }
    }
    
    function push(&mut self, value: T) {
        if self.len == self.capacity {
            self.grow()
        }
        unsafe { *self.data.offset(self.len) = value }
        self.len += 1
    }
    
    function pop(&mut self) -> Option<T> {
        if self.len == 0 { return None }
        self.len -= 1
        Some(unsafe { *self.data.offset(self.len) })
    }
    
    function get(&self, index: size) -> Option<&T> {
        if index >= self.len { None }
        else { Some(unsafe { &*self.data.offset(index) }) }
    }
    
    function len(&self) -> size { self.len }
    function is_empty(&self) -> bool { self.len == 0 }
    function capacity(&self) -> size { self.capacity }
    
    function clear(&mut self) { self.len = 0 }
    
    function grow(&mut self) {
        let new_cap = if self.capacity == 0 { 4 } else { self.capacity * 2 }
        let new_data = allocate<T>(new_cap)
        if self.len > 0 {
            memcpy(new_data, self.data, self.len)
        }
        if self.capacity > 0 {
            deallocate(self.data)
        }
        self.data = new_data
        self.capacity = new_cap
    }
}

impl<T> Drop for Vec<T> {
    function drop(&mut self) {
        if self.capacity > 0 {
            deallocate(self.data)
        }
    }
}

// HashMap - Hash table
struct HashMap<K, V> {
    buckets: Vec<Vec<(K, V)>>,
    len: size
}

impl<K, V> HashMap<K, V> where K: Hash + Eq {
    function new() -> HashMap<K, V> {
        HashMap::with_capacity(16)
    }
    
    function with_capacity(cap: size) -> HashMap<K, V> {
        let mut buckets = Vec::with_capacity(cap)
        for _ in 0..cap {
            buckets.push(Vec::new())
        }
        HashMap { buckets, len: 0 }
    }
    
    function insert(&mut self, key: K, value: V) -> Option<V> {
        let hash = key.hash()
        let index = hash % self.buckets.len()
        
        for entry in &mut self.buckets[index] {
            if entry.0 == key {
                let old = entry.1
                entry.1 = value
                return Some(old)
            }
        }
        
        self.buckets[index].push((key, value))
        self.len += 1
        None
    }
    
    function get(&self, key: &K) -> Option<&V> {
        let hash = key.hash()
        let index = hash % self.buckets.len()
        
        for entry in &self.buckets[index] {
            if entry.0 == *key {
                return Some(&entry.1)
            }
        }
        None
    }
    
    function remove(&mut self, key: &K) -> Option<V> {
        let hash = key.hash()
        let index = hash % self.buckets.len()
        
        for i in 0..self.buckets[index].len() {
            if self.buckets[index][i].0 == *key {
                let entry = self.buckets[index].remove(i)
                self.len -= 1
                return Some(entry.1)
            }
        }
        None
    }
    
    function contains_key(&self, key: &K) -> bool {
        self.get(key).is_some()
    }
    
    function len(&self) -> size { self.len }
    function is_empty(&self) -> bool { self.len == 0 }
}

// HashSet
struct HashSet<T> {
    map: HashMap<T, ()>
}

impl<T> HashSet<T> where T: Hash + Eq {
    function new() -> HashSet<T> {
        HashSet { map: HashMap::new() }
    }
    
    function insert(&mut self, value: T) -> bool {
        self.map.insert(value, ()).is_none()
    }
    
    function remove(&mut self, value: &T) -> bool {
        self.map.remove(value).is_some()
    }
    
    function contains(&self, value: &T) -> bool {
        self.map.contains_key(value)
    }
    
    function len(&self) -> size { self.map.len() }
    function is_empty(&self) -> bool { self.map.is_empty() }
}

trait Hash {
    function hash(&self) -> u64
}

export *
