#include "builtin_functions.hpp"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#if defined(_WIN32)
 #include <winsock2.h>
 #include <ws2tcpip.h>
#else
 #include <arpa/inet.h>
 #include <netinet/in.h>
 #include <sys/socket.h>
 #include <sys/types.h>
 #include <unistd.h>
#endif
#include "garbage_collector.hpp"
#include "runtime.hpp"

namespace sivert::runtime {

// Memory functions
extern "C" {

void* sivert_malloc(size_t size) {
  return Runtime::instance().allocate(size);
}

void sivert_free(void* ptr) {
  Runtime::instance().deallocate(ptr);
}

void* sivert_realloc(void* ptr, size_t new_size) {
  return Runtime::instance().reallocate(ptr, new_size);
}

void* sivert_calloc(size_t count, size_t size) {
  size_t total = count * size;
  void* ptr = sivert_malloc(total);
  if (ptr) {
    std::memset(ptr, 0, total);
  }
  return ptr;
}

}  // extern "C"

// I/O functions
extern "C" {

void sivert_print(const char* str) {
  if (str) {
    std::cout << str;
  }
}

void sivert_println(const char* str) {
  if (str) {
    std::cout << str << std::endl;
  } else {
    std::cout << std::endl;
  }
}

void sivert_print_int(int64_t value) {
  std::cout << value;
}

void sivert_print_float(double value) {
  std::cout << value;
}

void sivert_print_bool(bool value) {
  std::cout << (value ? "true" : "false");
}

}  // extern "C"

// TCP socket functions
extern "C" {

#if defined(_WIN32)
static bool sivert_winsock_init() {
  static bool initialized = false;
  static bool ok = false;
  if (initialized) {
    return ok;
  }
  initialized = true;
  WSADATA wsa;
  int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
  ok = (rc == 0);
  return ok;
}
#endif

int64_t sivert_tcp_listen(int32_t port) {
  if (port <= 0 || port > 65535) {
    return -1;
  }

#if defined(_WIN32)
  if (!sivert_winsock_init()) {
    return -1;
  }
  SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) {
    return -1;
  }

  BOOL opt = TRUE;
  (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
                   reinterpret_cast<const char*>(&opt), sizeof(opt));

  sockaddr_in addr;
  std::memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(static_cast<u_short>(port));

  if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::closesocket(s);
    return -1;
  }

  if (::listen(s, SOMAXCONN) != 0) {
    ::closesocket(s);
    return -1;
  }

  return static_cast<int64_t>(static_cast<uintptr_t>(s));
#else
  int s = ::socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) {
    return -1;
  }

  int opt = 1;
  (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  sockaddr_in addr;
  std::memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(static_cast<uint16_t>(port));

  if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(s);
    return -1;
  }

  if (::listen(s, 128) != 0) {
    ::close(s);
    return -1;
  }

  return static_cast<int64_t>(s);
#endif
}

int64_t sivert_tcp_accept(int64_t listener) {
  if (listener < 0) {
    return -1;
  }

#if defined(_WIN32)
  SOCKET ls = static_cast<SOCKET>(static_cast<uintptr_t>(listener));
  SOCKET c = ::accept(ls, nullptr, nullptr);
  if (c == INVALID_SOCKET) {
    return -1;
  }
  return static_cast<int64_t>(static_cast<uintptr_t>(c));
#else
  int ls = static_cast<int>(listener);
  int c = ::accept(ls, nullptr, nullptr);
  if (c < 0) {
    return -1;
  }
  return static_cast<int64_t>(c);
#endif
}

int32_t sivert_tcp_write_string(int64_t stream, const char* str) {
  if (stream < 0 || !str) {
    return -1;
  }

  size_t len = std::strlen(str);
  const char* buf = str;
  size_t remaining = len;

#if defined(_WIN32)
  SOCKET s = static_cast<SOCKET>(static_cast<uintptr_t>(stream));
  while (remaining > 0) {
    int chunk = static_cast<int>(remaining > static_cast<size_t>(INT32_MAX)
                                     ? static_cast<size_t>(INT32_MAX)
                                     : remaining);
    int sent = ::send(s, buf, chunk, 0);
    if (sent == SOCKET_ERROR || sent == 0) {
      return -1;
    }
    buf += sent;
    remaining -= static_cast<size_t>(sent);
  }
  return static_cast<int32_t>(len);
#else
  int s = static_cast<int>(stream);
  while (remaining > 0) {
    ssize_t sent = ::send(s, buf, remaining, 0);
    if (sent <= 0) {
      return -1;
    }
    buf += static_cast<size_t>(sent);
    remaining -= static_cast<size_t>(sent);
  }
  return static_cast<int32_t>(len);
#endif
}

void sivert_tcp_close(int64_t handle) {
  if (handle < 0) {
    return;
  }
#if defined(_WIN32)
  SOCKET s = static_cast<SOCKET>(static_cast<uintptr_t>(handle));
  ::closesocket(s);
#else
  int fd = static_cast<int>(handle);
  ::close(fd);
#endif
}

}  // extern "C"

// String functions
extern "C" {

char* sivert_string_concat(const char* a, const char* b) {
  if (!a || !b)
    return nullptr;

  size_t len_a = std::strlen(a);
  size_t len_b = std::strlen(b);
  size_t total = len_a + len_b + 1;

  char* result = static_cast<char*>(sivert_malloc(total));
  if (result) {
    std::strcpy(result, a);
    std::strcat(result, b);
  }

  return result;
}

char* sivert_int_to_string(int64_t value) {
  std::string s = std::to_string(value);
  char* result = static_cast<char*>(sivert_malloc(s.size() + 1));
  if (!result) {
    return nullptr;
  }
  std::memcpy(result, s.c_str(), s.size() + 1);
  return result;
}

size_t sivert_string_length(const char* str) {
  return str ? std::strlen(str) : 0;
}

int sivert_string_compare(const char* a, const char* b) {
  if (!a && !b)
    return 0;
  if (!a)
    return -1;
  if (!b)
    return 1;
  return std::strcmp(a, b);
}

char* sivert_string_copy(const char* str) {
  if (!str)
    return nullptr;

  size_t len = std::strlen(str) + 1;
  char* copy = static_cast<char*>(sivert_malloc(len));
  if (copy) {
    std::strcpy(copy, str);
  }

  return copy;
}

}  // extern "C"

// Array functions
extern "C" {

struct ArrayHeader {
  size_t length;
  size_t element_size;
};

void* sivert_array_new(size_t element_size, size_t count) {
  size_t header_size = sizeof(ArrayHeader);
  size_t data_size = element_size * count;
  size_t total_size = header_size + data_size;

  void* memory = sivert_malloc(total_size);
  if (!memory)
    return nullptr;

  ArrayHeader* header = static_cast<ArrayHeader*>(memory);
  header->length = count;
  header->element_size = element_size;

  return static_cast<char*>(memory) + header_size;
}

void sivert_array_delete(void* array) {
  if (!array)
    return;

  void* memory = static_cast<char*>(array) - sizeof(ArrayHeader);
  sivert_free(memory);
}

void* sivert_array_get(void* array, size_t index, size_t element_size) {
  if (!array)
    return nullptr;

  return static_cast<char*>(array) + (index * element_size);
}

void sivert_array_set(void* array, size_t index, void* value,
                      size_t element_size) {
  if (!array || !value)
    return;

  void* dest = sivert_array_get(array, index, element_size);
  std::memcpy(dest, value, element_size);
}

size_t sivert_array_length(void* array) {
  if (!array)
    return 0;

  void* memory = static_cast<char*>(array) - sizeof(ArrayHeader);
  ArrayHeader* header = static_cast<ArrayHeader*>(memory);
  return header->length;
}

}  // extern "C"

// Panic/Assert functions
extern "C" {

[[noreturn]] void sivert_panic(const char* message) {
  std::cerr << "PANIC: " << (message ? message : "unknown error") << std::endl;
  std::abort();
}

void sivert_assert(bool condition, const char* message) {
  if (!condition) {
    sivert_panic(message ? message : "assertion failed");
  }
}

}  // extern "C"

// GC functions
extern "C" {

void sivert_gc_collect() {
  Runtime::instance().collect_garbage();
}

void sivert_gc_add_root(void* ptr) {
  if (!ptr)
    return;

  // Add pointer to GC root set for mark-and-sweep collection
  auto* gc = Runtime::instance().get_gc();
  if (gc) {
    gc->add_root(ptr);
  }
}

void sivert_gc_remove_root(void* ptr) {
  if (!ptr)
    return;

  // Remove pointer from GC root set
  auto* gc = Runtime::instance().get_gc();
  if (gc) {
    gc->remove_root(ptr);
  }
}

void sivert_gc_register_object(void* ptr, size_t size) {
  if (!ptr || size == 0)
    return;

  Runtime::instance().register_gc_object(ptr, size);
}

void sivert_gc_unregister_object(void* ptr) {
  if (!ptr)
    return;

  Runtime::instance().unregister_gc_object(ptr);
}

void sivert_gc_add_reference(void* from, void* to) {
  if (!from || !to)
    return;

  // Add reference edge for GC graph traversal
  auto* gc = Runtime::instance().get_gc();
  if (gc) {
    gc->add_reference(from, to);
  }
}

size_t sivert_gc_get_object_count() {
  auto* gc = Runtime::instance().get_gc();
  return gc ? gc->get_object_count() : 0;
}

size_t sivert_gc_get_memory_usage() {
  auto* gc = Runtime::instance().get_gc();
  return gc ? gc->get_total_memory() : 0;
}

bool sivert_gc_is_enabled() {
  return Runtime::instance().get_config().enable_gc;
}

}  // extern "C"

}  // namespace sivert::runtime
