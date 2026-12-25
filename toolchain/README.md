# toolchain/

Small things clang needs for the ARMv5 phone builds, which a bare `armv5te-none-eabi` setup does not bring along:

- `string.h`, `malloc.h` – minimal declarations (use `-isystem toolchain`).
- `libbuiltins.a` – LLVM compiler-rt builtins (soft-float, integer division) for ARMv5, prebuilt. Apache-2.0 with LLVM exceptions, see `LICENSE-llvm-compiler-rt.txt`.
