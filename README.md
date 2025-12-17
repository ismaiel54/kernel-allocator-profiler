# kernel-allocator-profiler

A kernel allocator profiler library for tracking memory allocations, detecting leaks, and profiling memory usage patterns. Designed to support multiple allocator implementations (slab, buddy, arenas) with comprehensive instrumentation.

## Project Goal

This project aims to provide:
- Multiple allocator implementations (slab allocator, buddy allocator, per-thread arenas)
- Comprehensive profiling and instrumentation (Valgrind-style leak detection)
- Memory fragmentation analysis
- Lifetime tracking and heap visualization
- Performance profiling with flamegraphs

## Building

### Prerequisites

- GCC or Clang compiler
- Make
- pthread library (usually included)

### Build Commands

```bash
# Build demo and tests
make

# Run tests
make test

# Clean build artifacts
make clean

# Format code (requires clang-format)
make format

# Build with sanitizers (AddressSanitizer, UndefinedBehaviorSanitizer)
make sanitize
```

Build outputs:
- `bin/demo` - Demo program
- `bin/tests` - Test suite

## Running

### Demo Program

```bash
./bin/demo
```

The demo program:
- Creates an allocator instance
- Enables profiling
- Performs various allocations and frees
- Intentionally leaks one allocation
- Prints allocator statistics
- Dumps leak report

### Tests

```bash
./bin/tests
```

The test suite verifies:
- Basic allocation and freeing
- Leak detection
- Double-free detection
- calloc zero-initialization
- realloc functionality

## Project Structure

```
/cmd/
  demo/                # Demo executable
/include/
  kap/                 # Public headers (kap = kernel allocator profiler)
/src/
  alloc/               # Allocator implementations
  prof/                # Profiling & instrumentation
  util/                # Utility modules (hash table, time)
/tests/                # Test suite
/scripts/              # Build and utility scripts
README.md
Makefile
.clang-format
```

## Public API

### Allocator API (`include/kap/kap_allocator.h`)

```c
kap_allocator_t* kap_allocator_create_default(void);
void kap_allocator_destroy(kap_allocator_t* alloc);
void* kap_malloc(kap_allocator_t* alloc, size_t size);
void* kap_calloc(kap_allocator_t* alloc, size_t n, size_t size);
void* kap_realloc(kap_allocator_t* alloc, void* ptr, size_t size);
void kap_free(kap_allocator_t* alloc, void* ptr);
kap_alloc_stats_t kap_allocator_stats(kap_allocator_t* alloc);
```

### Profiler API (`include/kap/kap_profiler.h`)

```c
void kap_profiler_enable(void);
void kap_profiler_disable(void);
void kap_profiler_dump_leaks(FILE* out);
void kap_profiler_reset(void);
```

Convenience macros (automatically capture file/line):
- `KAP_MALLOC(alloc, sz)`
- `KAP_FREE(alloc, ptr)`
- `KAP_CALLOC(alloc, n, sz)`
- `KAP_REALLOC(alloc, ptr, sz)`

## Current Status (Phase 1)

Phase 1: MVP allocator + profiler (completed)
- Added a minimal allocator library wrapping malloc/free/realloc/calloc
- Implemented an instrumentation layer with leak detection
- Implemented hash table–based tracking of active allocations
- Added double-free detection and unknown-pointer free detection
- Implemented thread-safe profiling via a pthread mutex
- Created a demo program and a minimal unit test suite
- Added a Makefile build system with test, format, and sanitize targets
- Updated the README with build/run instructions and a roadmap

## Roadmap

### Phase 2: Buddy Allocator (completed)
- Implemented buddy allocator algorithm
- Power-of-two block management
- Fragmentation metrics

### Phase 3: Slab Allocator (completed)
- Implemented slab allocator for fixed-size allocations (up to 2048 bytes)
- Size classes: 16, 32, 64, 96, 128, 192, 256, 384, 512, 768, 1024, 1536, 2048
- Object cache management per size class
- Slab states: EMPTY, PARTIAL, FULL
- Automatic routing: small allocations use slab, large use buddy
- Slab statistics and waste tracking

### Phase 4: Per-Thread Arenas
- Thread-local allocation arenas
- Lock-free allocation paths
- Arena statistics

### Phase 5: Advanced Profiling
- Fragmentation analysis
- Lifetime tracking (allocation age)
- Heap visualization
- Performance flamegraphs
- Memory usage patterns

## License

MIT License - see LICENSE file for details.
