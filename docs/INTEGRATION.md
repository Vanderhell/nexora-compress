<!-- SPDX-License-Identifier: Apache-2.0 -->

# Integration — nexora-compress

```cmake
add_subdirectory(path/to/nexora-compress)
target_link_libraries(my_app PRIVATE nexora::compress)
```

The build target is `nexora::compress`. There is no mandatory sibling dependency. Tests, examples, benchmarks, and research are opt-in. Installed package name is `nexora-compress`. Manual integration compiles production source file(s) with the public include directory; header-only use is not promised.
