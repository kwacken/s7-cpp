# s7 Scheme Interface

A partially developed s7 scheme interface to C++, in the same spirit as pybind11.

## Building

Requires a C++17 compiler and CMake ≥ 3.16.

```sh
cmake -S . -B build
cmake --build build
./build/basic           # example
ctest --test-dir build  # tests
```

## Usage

```cpp
#include "scheme.hpp"

int add(int a, int b) { return a + b; }

Scheme scheme(s7_init());
scheme.define_function<add>("add", "(add a b)");
std::optional<int> r = scheme.eval<int>("(add 2 3)");      // 5
std::optional<int> s = scheme.apply<int>("add", 2, 3);     // 5
```

Supported conversions:
 - `bool`
 - integers
 - enums (into Scheme only)
 - floats
 - `const char*`
 - `std::string`
 - typed C pointers
 - any type providing `s7_pointer into_scheme(Scheme&)` / `static std::optional<T> from_scheme(Scheme&, s7_pointer)`

Member functions take the object pointer as their first Scheme argument; a leading
`Scheme*` parameter receives the interpreter and is not counted in the arity.
Arguments of the wrong type raise a Scheme `wrong-type-arg` error.
