# printemps C bindings

A stable **C ABI** wrapper around [printemps](../README.md), the C++
header-only integer optimization solver. It exists so that languages with a C
FFI — Rust, Haskell, Julia, Go (cgo), … — can drive printemps through a single,
shared, language-neutral interface instead of each maintaining its own C++
binding.

Like the [Python bindings](../python), only the `Model<int, double>`
instantiation (`IPModel` in C++) is exposed.

## Design

printemps is a *linear* integer solver, so the C API builds objectives and
constraints with a **linear-expression builder**: you accumulate
`(variable, coefficient)` terms (plus a constant) into a
`printemps_linear_expr_t`, then either set it as the objective or turn it into a
constraint with a sense and right-hand side. This avoids exposing C++ operator
overloading across the ABI while still covering the full modeling surface
(multi-dimensional variables, `sum`/`dot`/`selection`, options + JSON, full
solution retrieval).

Key conventions (see [`include/printemps_c.h`](include/printemps_c.h) for the
full contract):

- Every function returns a `printemps_status_t`; `PRINTEMPS_OK` is success.
  Outputs are returned through pointer arguments. No C++ exception ever crosses
  the ABI — failures are reported as status codes plus a thread-local message
  from `printemps_last_error_message()`.
- Handles are opaque pointers. `printemps_model_t`, `printemps_option_t`,
  `printemps_linear_expr_t` and `printemps_result_t` are created and freed by
  the caller. Variable/expression/constraint proxies are **owned by the model**
  and value proxies are **owned by the result** — do not free them.

## Build

```bash
cmake -S c -B c/build -DCMAKE_BUILD_TYPE=Release
cmake --build c/build -j
ctest --test-dir c/build --output-on-failure
```

This produces both `libprintemps_c.so` (shared) and `libprintemps_c.a`
(static), installs `printemps_c.h`, and — unless disabled — builds the examples
under `examples/` and the smoke test under `tests/`.

Useful options:

- `-DPRINTEMPS_HEADER_DIR=<path>` — location of the printemps headers
  (defaults to the sibling `printemps/` directory).
- `-DPRINTEMPS_C_BUILD_EXAMPLES=OFF`, `-DPRINTEMPS_C_BUILD_TESTS=OFF`.

A C++17 compiler and CMake ≥ 3.15 are required. OpenMP is used automatically if
found. Because the library is C++ internally, C programs that link it must link
with the C++ runtime (`-lstdc++`); the bundled CMake targets handle this by
forcing the C++ linker.

## Quick start (C)

See [`examples/simple_1.c`](examples/simple_1.c) for the full program. The core
is:

```c
printemps_model_t          *model;
printemps_variable_proxy_t *x;
printemps_constraint_proxy_t *g;
printemps_model_create(&model);
printemps_model_create_variables(model, "x", 2, -100, 100, &x);
printemps_model_create_constraints(model, "g", 2, &g);

/* g(0): 66*x0 + 14*x1 >= 1430 */
printemps_linear_expr_t *e;
printemps_linear_expr_create(&e);
printemps_linear_expr_add_term(e, x, 0, 66.0);
printemps_linear_expr_add_term(e, x, 1, 14.0);
printemps_constraint_proxy_set(g, 0, e, PRINTEMPS_CONSTRAINT_GREATER, 1430.0);
printemps_linear_expr_free(e);
/* ... g(1) similarly ... */

/* minimize x0 + 10*x1 */
printemps_linear_expr_t *obj;
printemps_linear_expr_create(&obj);
printemps_linear_expr_add_term(obj, x, 0, 1.0);
printemps_linear_expr_add_term(obj, x, 1, 10.0);
printemps_model_minimize(model, obj);
printemps_linear_expr_free(obj);

printemps_result_t *result;
printemps_solve(model, NULL, &result);

double objective;
printemps_result_objective(result, &objective);   /* 707 */

printemps_int_value_proxy_t *xv;
printemps_result_variables(result, "x", &xv);
int x0; printemps_int_value_proxy_value(xv, 0, &x0); /* 7 */

printemps_result_free(result);
printemps_model_free(model);
```

[`examples/knapsack.c`](examples/knapsack.c) shows 1-D binary variables, the
`dot` expression builder, named expressions, and solver options.

## Using from other languages via FFI

The library exposes plain C symbols (`nm -D libprintemps_c.so | grep printemps_`),
so any language with a C FFI can call it. Link against `printemps_c` and the C++
standard library.

### Rust

Generate bindings from the header with
[`bindgen`](https://rust-lang.github.io/rust-bindgen/) (e.g. in `build.rs`),
then call into them from a `unsafe` layer that you wrap with a safe, idiomatic
API. A minimal call looks like:

```rust
// bindgen-generated declarations are pulled in via include!(...)
use std::ptr;

unsafe {
    let mut model = ptr::null_mut();
    assert_eq!(printemps_model_create(&mut model), printemps_status_t_PRINTEMPS_OK);

    let mut x = ptr::null_mut();
    printemps_model_create_variables(model, c"x".as_ptr(), 2, -100, 100, &mut x);
    // ... build expressions / constraints / objective ...

    let mut result = ptr::null_mut();
    printemps_solve(model, ptr::null(), &mut result);

    let mut objective = 0.0;
    printemps_result_objective(result, &mut objective);

    printemps_result_free(result);
    printemps_model_free(model);
}
```

In `Cargo`/`build.rs`, emit `cargo:rustc-link-lib=printemps_c`,
`cargo:rustc-link-lib=stdc++` (and `gomp` if OpenMP is enabled), plus a
`cargo:rustc-link-search` pointing at the build/install directory.

### Haskell

Use the FFI with `foreign import ccall`. Declare each entry point and wire up
the build with the C header and library (e.g. via the `.cabal`
`extra-libraries: printemps_c stdc++` and `include-dirs` / `extra-lib-dirs`):

```haskell
{-# LANGUAGE ForeignFunctionInterface #-}
import Foreign
import Foreign.C.Types

foreign import ccall "printemps_model_create"
  c_model_create :: Ptr (Ptr ()) -> IO CInt

foreign import ccall "printemps_solve"
  c_solve :: Ptr () -> Ptr () -> Ptr (Ptr ()) -> IO CInt

foreign import ccall "printemps_result_objective"
  c_result_objective :: Ptr () -> Ptr CDouble -> IO CInt
-- ... declare the rest of the API similarly ...
```

Wrap these in a higher-level module that checks the returned `CInt` status and
calls `printemps_last_error_message` on failure.

## Status field / enum reference

Enumerations (`printemps_constraint_sense_t`, `printemps_verbose_t`,
`printemps_tabu_mode_t`, `printemps_selection_mode_t`,
`printemps_status_field_t`) and the `PRINTEMPS_RANGE_ALL` sentinel mirror their
C++ counterparts. See the header for the exact members.
