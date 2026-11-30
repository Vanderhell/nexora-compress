<!-- SPDX-License-Identifier: Apache-2.0 -->

# Architecture — nexora-compress

Production target includes only core sources declared in CMake and public headers in `include/`. Tests, benchmarks, and experiments are separate optional targets. Context is caller-owned; private structures remain implementation details unless explicitly public.

Encodes trees canonically, eliminates repeated subtrees into shared DAG form when worthwhile, uses RAW fallback, and uses caller-controlled memory.

See [API reference](API_REFERENCE.md), [contract](CONTRACT.md), and source for state representation and complexity drivers.
