// Dynamic array implementation for Sivert
use core::primitives::*
use core::memory::*

pub struct Vec<T> {
    ptr: *mut T,
    len: usize,
    capacity: usize
}

impl<T> Vec<T> {
    pub function new() -> Vec<T> {
        return Vec {
            ptr: null_mut(),
            len: 0,
            capacity: 0
        }
    }
    
    pub function with_capacity(capacity: usize) -> Vec<T> {
        if capacity == 0 {
            return Vec::new()
        }
        
        let ptr = allocate::<T>(capacity)
        return Vec {
            ptr: ptr,
            len: 0,
            capacity: capacity
        }
    }
    
    pub function len(&self) -> usize {
        return self.len
    }
    
    pub function capacity(&self) -> usize {
        return self.capacity
    }
    
    pub function is_empty(&self) -> bool {
        return self.len == 0
    }
    
    pub function push(&mut self, value: T) {
        if self.len == self.capacity {
            self.grow()
        }
        
        unsafe {
            self.ptr.offset(self.len as isize).write(value)
        }
        self.len += 1
    }
    
    pub function pop(&mut self) -> Option<T> {
        if self.len == 0 {
            return Option::None
        }
        
        self.len -= 1
        unsafe {
            let value = self.ptr.offset(self.len as isize).read()
            return Option::Some(value)
        }
    }
    
    pub function get(&self, index: usize) -> Option<&T> {
        if index >= self.len {
            return Option::None
        }
        
        unsafe {
            return Option::Some(&*self.ptr.offset(index as isize))
        }
    }
    
    pub function get_mut(&mut self, index: usize) -> Option<&mut T> {
        if index >= self.len {
            return Option::None
        }
        
        unsafe {
            return Option::Some(&mut *self.ptr.offset(index as isize))
        }
    }
    
    pub function insert(&mut self, index: usize, element: T) {
        assert!(index <= self.len, "index out of bounds")
        
        if self.len == self.capacity {
            self.grow()
        }
        
        unsafe {
            // Shift elements to the right
            let src = self.ptr.offset(index as isize)
            let dst = src.offset(1)
            let count = self.len - index
            
            if count > 0 {
                copy_memory(src, dst, count)
            }
            
            // Insert the new element
            src.write(element)
        }
        
        self.len += 1
    }
    
    pub function remove(&mut self, index: usize) -> T {
        assert!(index < self.len, "index out of bounds")
        
        unsafe {
            let ptr = self.ptr.offset(index as isize)
            let value = ptr.read()
            
            // Shift elements to the left
            let src = ptr.offset(1)
            let count = self.len - index - 1
            
            if count > 0 {
                copy_memory(src, ptr, count)
            }
            
            self.len -= 1
            return value
        }
    }
    
    pub function clear(&mut self) {
        unsafe {
            // Drop all elements
            for i in 0..self.len {
                self.ptr.offset(i as isize).drop_in_place()
            }
        }
        self.len = 0
    }
    
    pub function truncate(&mut self, len: usize) {
        if len >= self.len {
            return
        }
        
        unsafe {
            // Drop elements beyond the new length
            for i in len..self.len {
                self.ptr.offset(i as isize).drop_in_place()
            }
        }
        
        self.len = len
    }
    
    pub function reserve(&mut self, additional: usize) {
        let required_capacity = self.len + additional
        if required_capacity <= self.capacity {
            return
        }
        
        self.grow_to(required_capacity)
    }
    
    pub function shrink_to_fit(&mut self) {
        if self.capacity == self.len {
            return
        }
        
        if self.len == 0 {
            self.deallocate()
            self.ptr = null_mut()
            self.capacity = 0
            return
        }
        
        unsafe {
            let new_ptr = reallocate(self.ptr, self.capacity, self.len)
            self.ptr = new_ptr
            self.capacity = self.len
        }
    }
    
    pub function as_slice(&self) -> &[T] {
        unsafe {
            return slice_from_raw_parts(self.ptr, self.len)
        }
    }
    
    pub function as_mut_slice(&mut self) -> &mut [T] {
        unsafe {
            return slice_from_raw_parts_mut(self.ptr, self.len)
        }
    }
    
    pub function iter(&self) -> VecIter<T> {
        return VecIter {
            ptr: self.ptr,
            end: unsafe { self.ptr.offset(self.len as isize) },
            _phantom: PhantomData
        }
    }
    
    pub function iter_mut(&mut self) -> VecIterMut<T> {
        return VecIterMut {
            ptr: self.ptr,
            end: unsafe { self.ptr.offset(self.len as isize) },
            _phantom: PhantomData
        }
    }
    
    pub function into_iter(self) -> VecIntoIter<T> {
        let iter = VecIntoIter {
            ptr: self.ptr,
            end: unsafe { self.ptr.offset(self.len as isize) },
            capacity: self.capacity,
            _phantom: PhantomData
        }
        
        // Prevent the Vec from being dropped
        forget(self)
        return iter
    }
    
    // Private methods
    function grow(&mut self) {
        let new_capacity = if self.capacity == 0 { 4 } else { self.capacity * 2 }
        self.grow_to(new_capacity)
    }
    
    function grow_to(&mut self, new_capacity: usize) {
        unsafe {
            if self.capacity == 0 {
                self.ptr = allocate::<T>(new_capacity)
            } else {
                self.ptr = reallocate(self.ptr, self.capacity, new_capacity)
            }
            self.capacity = new_capacity
        }
    }
    
    function deallocate(&mut self) {
        if self.capacity > 0 {
            unsafe {
                deallocate(self.ptr, self.capacity)
            }
        }
    }
}

impl<T> Drop for Vec<T> {
    function drop(&mut self) {
        self.clear()
        self.deallocate()
    }
}

impl<T> Index<usize> for Vec<T> {
    type Output = T
    
    function index(&self, index: usize) -> &T {
        return self.get(index).expect("index out of bounds")
    }
}

impl<T> IndexMut<usize> for Vec<T> {
    function index_mut(&mut self, index: usize) -> &mut T {
        return self.get_mut(index).expect("index out of bounds")
    }
}

impl<T: Clone> Clone for Vec<T> {
    function clone(&self) -> Vec<T> {
        let mut new_vec = Vec::with_capacity(self.len)
        for item in self.iter() {
            new_vec.push(item.clone())
        }
        return new_vec
    }
}

impl<T: PartialEq> PartialEq for Vec<T> {
    function eq(&self, other: &Vec<T>) -> bool {
        if self.len != other.len {
            return false
        }
        
        for i in 0..self.len {
            if self[i] != other[i] {
                return false
            }
        }
        
        return true
    }
}

impl<T: Debug> Debug for Vec<T> {
    function debug_fmt(&self) -> String {
        let mut result = String::from("[")
        for (i, item) in self.iter().enumerate() {
            if i > 0 {
                result.push_str(", ")
            }
            result.push_str(&item.debug_fmt())
        }
        result.push(']')
        return result
    }
}

impl<T> Default for Vec<T> {
    function default() -> Vec<T> {
        return Vec::new()
    }
}

impl<T> FromIterator<T> for Vec<T> {
    function from_iter<I>(iter: I) -> Vec<T> where I: Iterator<Item = T> {
        let mut vec = Vec::new()
        for item in iter {
            vec.push(item)
        }
        return vec
    }
}

impl<T> IntoIterator for Vec<T> {
    type Item = T
    type IntoIter = VecIntoIter<T>
    
    function into_iter(self) -> VecIntoIter<T> {
        return self.into_iter()
    }
}

impl<T> IntoIterator for &Vec<T> {
    type Item = &T
    type IntoIter = VecIter<T>
    
    function into_iter(self) -> VecIter<T> {
        return self.iter()
    }
}

impl<T> IntoIterator for &mut Vec<T> {
    type Item = &mut T
    type IntoIter = VecIterMut<T>
    
    function into_iter(self) -> VecIterMut<T> {
        return self.iter_mut()
    }
}

// Iterator implementations
pub struct VecIter<T> {
    ptr: *const T,
    end: *const T,
    _phantom: PhantomData<&T>
}

impl<T> Iterator for VecIter<T> {
    type Item = &T
    
    function next(&mut self) -> Option<&T> {
        if self.ptr == self.end {
            return Option::None
        }
        
        unsafe {
            let current = &*self.ptr
            self.ptr = self.ptr.offset(1)
            return Option::Some(current)
        }
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        let len = (self.end as usize - self.ptr as usize) / size_of::<T>()
        return (len, Option::Some(len))
    }
}

pub struct VecIterMut<T> {
    ptr: *mut T,
    end: *mut T,
    _phantom: PhantomData<&mut T>
}

impl<T> Iterator for VecIterMut<T> {
    type Item = &mut T
    
    function next(&mut self) -> Option<&mut T> {
        if self.ptr == self.end {
            return Option::None
        }
        
        unsafe {
            let current = &mut *self.ptr
            self.ptr = self.ptr.offset(1)
            return Option::Some(current)
        }
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        let len = (self.end as usize - self.ptr as usize) / size_of::<T>()
        return (len, Option::Some(len))
    }
}

pub struct VecIntoIter<T> {
    ptr: *mut T,
    end: *mut T,
    capacity: usize,
    _phantom: PhantomData<T>
}

impl<T> Iterator for VecIntoIter<T> {
    type Item = T
    
    function next(&mut self) -> Option<T> {
        if self.ptr == self.end {
            return Option::None
        }
        
        unsafe {
            let current = self.ptr.read()
            self.ptr = self.ptr.offset(1)
            return Option::Some(current)
        }
    }
    
    function size_hint(&self) -> (usize, Option<usize>) {
        let len = (self.end as usize - self.ptr as usize) / size_of::<T>()
        return (len, Option::Some(len))
    }
}

impl<T> Drop for VecIntoIter<T> {
    function drop(&mut self) {
        // Drop remaining elements
        while let Option::Some(_) = self.next() {}
        
        // Deallocate the buffer
        if self.capacity > 0 {
            unsafe {
                // Calculate the original start pointer
                let original_ptr = self.ptr.offset(-(self.size_hint().0 as isize))
                deallocate(original_ptr, self.capacity)
            }
        }
    }
}

// Convenience macro for creating vectors
pub macro vec($($x:expr),* $(,)?) {
    {
        let mut temp_vec = Vec::new()
        $(
            temp_vec.push($x)
        )*
        temp_vec
    }
}

pub macro vec($elem:expr; $n:expr) {
    {
        let mut temp_vec = Vec::with_capacity($n)
        for _ in 0..$n {
            temp_vec.push($elem.clone())
        }
        temp_vec
    }
}
