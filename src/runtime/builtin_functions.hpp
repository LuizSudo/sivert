#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace sivert::runtime {

// Built-in function declarations for runtime support

// Memory functions
extern "C" {
void* sivert_malloc(size_t size);
void sivert_free(void* ptr);
void* sivert_realloc(void* ptr, size_t new_size);
void* sivert_calloc(size_t count, size_t size);
}

// I/O functions
extern "C" {
void sivert_print(const char* str);
void sivert_println(const char* str);
void sivert_print_int(int64_t value);
void sivert_print_float(double value);
void sivert_print_bool(bool value);
}

extern "C" {
int64_t sivert_tcp_listen(int32_t port);
int64_t sivert_tcp_accept(int64_t listener);
int32_t sivert_tcp_write_string(int64_t stream, const char* str);
void sivert_tcp_close(int64_t handle);
}

// String functions
extern "C" {
char* sivert_string_concat(const char* a, const char* b);
char* sivert_int_to_string(int64_t value);
size_t sivert_string_length(const char* str);
int sivert_string_compare(const char* a, const char* b);
char* sivert_string_copy(const char* str);
}

// Array functions
extern "C" {
void* sivert_array_new(size_t element_size, size_t count);
void sivert_array_delete(void* array);
void* sivert_array_get(void* array, size_t index, size_t element_size);
void sivert_array_set(void* array, size_t index, void* value,
                      size_t element_size);
size_t sivert_array_length(void* array);
}

// Panic/Assert functions
extern "C" {
[[noreturn]] void sivert_panic(const char* message);
void sivert_assert(bool condition, const char* message);
}

// GC functions
extern "C" {
void sivert_gc_collect();
void sivert_gc_add_root(void* ptr);
void sivert_gc_remove_root(void* ptr);
void sivert_gc_register_object(void* ptr, size_t size);
void sivert_gc_unregister_object(void* ptr);
void sivert_gc_add_reference(void* from, void* to);
size_t sivert_gc_get_object_count();
size_t sivert_gc_get_memory_usage();
bool sivert_gc_is_enabled();
}

}  // namespace sivert::runtime
