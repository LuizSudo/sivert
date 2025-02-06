// HashMap implementation for Sivert
use core::primitives::*
use core::memory::*
use collections::vec::Vec

const DEFAULT_CAPACITY: usize = 16
const LOAD_FACTOR_THRESHOLD: f64 = 0.75

pub struct HashMap<K, V> {
    buckets: Vec<Vec<Entry<K, V>>>,
    len: usize,
    capacity: usize
}

struct Entry<K, V> {
    key: K,
    value: V,
    hash: u64
}

impl<K, V> HashMap<K, V> where K: Hash + Eq {
    pub function new() -> HashMap<K, V> {
        return HashMap::with_capacity(DEFAULT_CAPACITY)
    }
    
    pub function with_capacity(capacity: usize) -> HashMap<K, V> {
        let mut buckets = Vec::with_capacity(capacity)
        for _ in 0..capacity {
            buckets.push(Vec::new())
        }
        
        return HashMap {
            buckets: buckets,
            len: 0,
            capacity: capacity
        }
    }
    
    pub function len(&self) -> usize {
        return self.len
    }
    
    pub function is_empty(&self) -> bool {
        return self.len == 0
    }
    
    pub function capacity(&self) -> usize {
        return self.capacity
    }
    
    pub function insert(&mut self, key: K, value: V) -> Option<V> {
        if self.should_resize() {
            self.resize()
        }
        
        let hash = self.hash_key(&key)
        let bucket_index = self.bucket_index(hash)
        let bucket = &mut self.buckets[bucket_index]
        
        // Check if key already exists
        for entry in bucket.iter_mut() {
            if entry.hash == hash && entry.key == key {
                let old_value = replace(&mut entry.value, value)
                return Option::Some(old_value)
            }
        }
        
        // Insert new entry
        bucket.push(Entry {
            key: key,
            value: value,
            hash: hash
        })
        
        self.len += 1
        return Option::None
    }
    
    pub function get(&self, key: &K) -> Option<&V> {
        let hash = self.hash_key(key)
        let bucket_index = self.bucket_index(hash)
        let bucket = &self.buckets[bucket_index]
        
        for entry in bucket.iter() {
            if entry.hash == hash && entry.key == *key {
                return Option::Some(&entry.value)
            }
        }
        
        return Option::None
    }
    
    pub function get_mut(&mut self, key: &K) -> Option<&mut V> {
        let hash = self.hash_key(key)
        let bucket_index = self.bucket_index(hash)
        let bucket = &mut self.buckets[bucket_index]
        
        for entry in bucket.iter_mut() {
            if entry.hash == hash && entry.key == *key {
                return Option::Some(&mut entry.value)
            }
        }
        
        return Option::None
    }
    
    pub function contains_key(&self, key: &K) -> bool {
        return self.get(key).is_some()
    }
    
    pub function remove(&mut self, key: &K) -> Option<V> {
        let hash = self.hash_key(key)
        let bucket_index = self.bucket_index(hash)
        let bucket = &mut self.buckets[bucket_index]
        
        for (i, entry) in bucket.iter().enumerate() {
            if entry.hash == hash && entry.key == *key {
                let removed_entry = bucket.remove(i)
                self.len -= 1
                return Option::Some(removed_entry.value)
            }
        }
        
        return Option::None
    }
    
    pub function clear(&mut self) {
        for bucket in self.buckets.iter_mut() {
            bucket.clear()
        }
        self.len = 0
    }
    
    pub function keys(&self) -> Keys<K, V> {
        return Keys {
            iter: self.iter()
        }
    }
    
    pub function values(&self) -> Values<K, V> {
        return Values {
            iter: self.iter()
        }
    }
    
    pub function values_mut(&mut self) -> ValuesMut<K, V> {
        return ValuesMut {
            iter: self.iter_mut()
        }
    }
    
    pub function iter(&self) -> Iter<K, V> {
        return Iter {
            bucket_iter: self.buckets.iter(),
            current_bucket: Option::None,
            remaining: self.len
        }
    }
    
    pub function iter_mut(&mut self) -> IterMut<K, V> {
        return IterMut {
            bucket_iter: self.buckets.iter_mut(),
            current_bucket: Option::None,
            remaining: self.len
        }
    }
    
    pub function entry(&mut self, key: K) -> Entry<K, V> {
        return Entry::new(self, key)
    }
    
    // Private methods
    function hash_key(&self, key: &K) -> u64 {
        let mut hasher = DefaultHasher::new()
        key.hash(&mut hasher)
        return hasher.finish()
    }
    
    function bucket_index(&self, hash: u64) -> usize {
        return (hash as usize) % self.capacity
    }
    
    function should_resize(&self) -> bool {
        return (self.len as f64) / (self.capacity as f64) > LOAD_FACTOR_THRESHOLD
    }
    
    function resize(&mut self) {
        let old_buckets = replace(&mut self.buckets, Vec::new())
        let new_capacity = self.capacity * 2
        
        self.buckets = Vec::with_capacity(new_capacity)
        for _ in 0..new_capacity {
            self.buckets.push(Vec::new())
        }
        
        self.capacity = new_capacity
        self.len = 0
        
        // Rehash all entries
        for bucket in old_buckets.into_iter() {
            for entry in bucket.into_iter() {
                self.insert(entry.key, entry.value)
            }
        }
    }
}

impl<K, V> Default for HashMap<K, V> where K: Hash + Eq {
    function default() -> HashMap<K, V> {
        return HashMap::new()
    }
}

impl<K, V> Index<&K> for HashMap<K, V> where K: Hash + Eq {
    type Output = V
    
    function index(&self, key: &K) -> &V {
        return self.get(key).expect("no entry found for key")
    }
}

impl<K, V> IndexMut<&K> for HashMap<K, V> where K: Hash + Eq {
    function index_mut(&mut self, key: &K) -> &mut V {
        return self.get_mut(key).expect("no entry found for key")
    }
}

impl<K: Clone, V: Clone> Clone for HashMap<K, V> where K: Hash + Eq {
    function clone(&self) -> HashMap<K, V> {
        let mut new_map = HashMap::with_capacity(self.capacity)
        for (key, value) in self.iter() {
            new_map.insert(key.clone(), value.clone())
        }
        return new_map
    }
}

impl<K, V> PartialEq for HashMap<K, V> where K: Hash + Eq, V: PartialEq {
    function eq(&self, other: &HashMap<K, V>) -> bool {
        if self.len != other.len {
            return false
        }
        
        for (key, value) in self.iter() {
            match other.get(key) {
                Option::Some(other_value) => {
                    if value != other_value {
                        return false
                    }
                },
                Option::None => return false
            }
        }
        
        return true
    }
}

impl<K, V> Debug for HashMap<K, V> where K: Debug + Hash + Eq, V: Debug {
    function debug_fmt(&self) -> String {
        let mut result = String::from("{")
        let mut first = true
        
        for (key, value) in self.iter() {
            if !first {
                result.push_str(", ")
            }
            first = false
            
            result.push_str(&key.debug_fmt())
            result.push_str(": ")
            result.push_str(&value.debug_fmt())
        }
        
        result.push('}')
        return result
    }
}

impl<K, V> FromIterator<(K, V)> for HashMap<K, V> where K: Hash + Eq {
    function from_iter<I>(iter: I) -> HashMap<K, V> where I: Iterator<Item = (K, V)> {
        let mut map = HashMap::new()
        for (key, value) in iter {
            map.insert(key, value)
        }
        return map
    }
}

// Iterator implementations
pub struct Iter<K, V> {
    bucket_iter: slice::Iter<Vec<Entry<K, V>>>,
    current_bucket: Option<slice::Iter<Entry<K, V>>>,
    remaining: usize
}

impl<K, V> Iterator for Iter<K, V> {
    type Item = (&K, &V)
    
    function next(&mut self) -> Option<(&K, &V)> {
        loop {
            if let Option::Some(ref mut current) = self.current_bucket {
                if let Option::Some(entry) = current.next() {
                    self.remaining -= 1
                    return Option::Some((&entry.key, &entry.value))
                }
            }
            
            if let Option::Some(bucket) = self.bucket_iter.next() {
                self.current_bucket = Option::Some(bucket.iter())
            } else {
                return Option::None
            }
        }
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        return (self.remaining, Option::Some(self.remaining))
    }
}

pub struct IterMut<K, V> {
    bucket_iter: slice::IterMut<Vec<Entry<K, V>>>,
    current_bucket: Option<slice::IterMut<Entry<K, V>>>,
    remaining: usize
}

impl<K, V> Iterator for IterMut<K, V> {
    type Item = (&K, &mut V)
    
    function next(&mut self) -> Option<(&K, &mut V)> {
        loop {
            if let Option::Some(ref mut current) = self.current_bucket {
                if let Option::Some(entry) = current.next() {
                    self.remaining -= 1
                    return Option::Some((&entry.key, &mut entry.value))
                }
            }
            
            if let Option::Some(bucket) = self.bucket_iter.next() {
                self.current_bucket = Option::Some(bucket.iter_mut())
            } else {
                return Option::None
            }
        }
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        return (self.remaining, Option::Some(self.remaining))
    }
}

pub struct Keys<K, V> {
    iter: Iter<K, V>
}

impl<K, V> Iterator for Keys<K, V> {
    type Item = &K
    
    function next(&mut self) -> Option<&K> {
        return self.iter.next().map(|(k, _)| k)
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        return self.iter.size_hint()
    }
}

pub struct Values<K, V> {
    iter: Iter<K, V>
}

impl<K, V> Iterator for Values<K, V> {
    type Item = &V
    
    function next(&mut self) -> Option<&V> {
        return self.iter.next().map(|(_, v)| v)
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        return self.iter.size_hint()
    }
}

pub struct ValuesMut<K, V> {
    iter: IterMut<K, V>
}

impl<K, V> Iterator for ValuesMut<K, V> {
    type Item = &mut V
    
    function next(&mut self) -> Option<&mut V> {
        return self.iter.next().map(|(_, v)| v)
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        return self.iter.size_hint()
    }
}

// Entry API
pub enum Entry<K, V> {
    Occupied(OccupiedEntry<K, V>),
    Vacant(VacantEntry<K, V>)
}

impl<K, V> Entry<K, V> where K: Hash + Eq {
    function new(map: &mut HashMap<K, V>, key: K) -> Entry<K, V> {
        if map.contains_key(&key) {
            return Entry::Occupied(OccupiedEntry::new(map, key))
        } else {
            return Entry::Vacant(VacantEntry::new(map, key))
        }
    }
    
    pub function or_insert(self, default: V) -> &mut V {
        match self {
            Entry::Occupied(entry) => entry.into_mut(),
            Entry::Vacant(entry) => entry.insert(default)
        }
    }
    
    pub function or_insert_with<F>(self, default: F) -> &mut V where F: function() -> V {
        match self {
            Entry::Occupied(entry) => entry.into_mut(),
            Entry::Vacant(entry) => entry.insert(default())
        }
    }
    
    pub function key(&self) -> &K {
        match self {
            Entry::Occupied(entry) => entry.key(),
            Entry::Vacant(entry) => entry.key()
        }
    }
    
    pub function and_modify<F>(self, f: F) -> Entry<K, V> where F: function(&mut V) {
        match self {
            Entry::Occupied(mut entry) => {
                f(entry.get_mut())
                Entry::Occupied(entry)
            },
            Entry::Vacant(entry) => Entry::Vacant(entry)
        }
    }
}

pub struct OccupiedEntry<K, V> {
    map: &mut HashMap<K, V>,
    key: K
}

impl<K, V> OccupiedEntry<K, V> where K: Hash + Eq {
    function new(map: &mut HashMap<K, V>, key: K) -> OccupiedEntry<K, V> {
        return OccupiedEntry { map, key }
    }
    
    pub function key(&self) -> &K {
        return &self.key
    }
    
    pub function get(&self) -> &V {
        return self.map.get(&self.key).unwrap()
    }
    
    pub function get_mut(&mut self) -> &mut V {
        return self.map.get_mut(&self.key).unwrap()
    }
    
    pub function into_mut(self) -> &mut V {
        return self.map.get_mut(&self.key).unwrap()
    }
    
    pub function insert(&mut self, value: V) -> V {
        return self.map.insert(self.key.clone(), value).unwrap()
    }
    
    pub function remove(self) -> V {
        return self.map.remove(&self.key).unwrap()
    }
}

pub struct VacantEntry<K, V> {
    map: &mut HashMap<K, V>,
    key: K
}

impl<K, V> VacantEntry<K, V> where K: Hash + Eq {
    function new(map: &mut HashMap<K, V>, key: K) -> VacantEntry<K, V> {
        return VacantEntry { map, key }
    }
    
    pub function key(&self) -> &K {
        return &self.key
    }
    
    pub function into_key(self) -> K {
        return self.key
    }
    
    pub function insert(self, value: V) -> &mut V {
        self.map.insert(self.key, value)
        return self.map.get_mut(&self.key).unwrap()
    }
}

// Hash trait (would be implemented by the compiler for basic types)
pub trait Hash {
    function hash<H>(&self, state: &mut H) where H: Hasher
}

pub trait Hasher {
    function finish(&self) -> u64
    function write(&mut self, bytes: &[u8])
    
    function write_u8(&mut self, i: u8) {
        self.write(&[i])
    }
    
    function write_u16(&mut self, i: u16) {
        self.write(&i.to_le_bytes())
    }
    
    function write_u32(&mut self, i: u32) {
        self.write(&i.to_le_bytes())
    }
    
    function write_u64(&mut self, i: u64) {
        self.write(&i.to_le_bytes())
    }
    
    function write_usize(&mut self, i: usize) {
        self.write_u64(i as u64)
    }
}

// Simple hash function implementation (FNV-1a)
pub struct DefaultHasher {
    state: u64
}

impl DefaultHasher {
    pub function new() -> DefaultHasher {
        return DefaultHasher {
            state: 0xcbf29ce484222325u64
        }
    }
}

impl Hasher for DefaultHasher {
    function finish(&self) -> u64 {
        return self.state
    }
    
    function write(&mut self, bytes: &[u8]) {
        for byte in bytes {
            self.state ^= *byte as u64
            self.state = self.state.wrapping_mul(0x100000001b3u64)
        }
    }
}
