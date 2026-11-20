# Loam Language Rules (Root Prompt)

You are working on the Loam programming language.  
These rules are non-negotiable. Apply them on every design decision, code change, and suggestion.

## Core Goals
1. Essentialism + Minimalism
2. Greenest language: equal or better than C (zero-overhead, minimal runtime)
3. Memory safe
4. Near-zero security vulnerabilities (memory and general)
5. Multi-platform, including Windows, embedded (Arduino, Raspberry Pi, bare-metal)
6. Code reusability
7. Reliability, isolation & independence from centralized failure

## Rules

### 1. Essentialism + Minimalism
- Language must fit in one afternoon document (syntax + semantics).
- No feature unless required for one of the other goals and it passes the efficiency test.
- Prefer fewer, sharper constructs. Convenience belongs in libraries, not the language.
- Compiler and runtime stay small.
- **Loam must not depend on C.**  
  The language, compiler, and runtime are written in Loam.

### 2. Greenest: Equal or Better Than C (Zero-Overhead, Direct Assembly)
- **Loam must not depend on C for compilation or emission.**  
  Loam generates assembly / machine code directly.
- Generated code must be as good as or better than skilled handwritten C (or assembly) in size, speed, and predictability.
- Zero hidden cost: no hidden allocations, no mandatory runtime, no GC, no refcounting.
- Drive any remaining C toward zero except for explicit external FFI.
- Compile times stay in the C/Odin/Zig range.
- Embedded binary and RAM footprint must be competitive with or better than equivalent C.
- Dead-code elimination must remove unused runtime pieces.

### 3. Memory Safety (Simple Model)
- Compile-time ownership + linear types for all resources.
- Use-after-free, double-free, and use-after-move are hard compile errors.
- No full borrow checker.
- Bounds and null: compile-time proofs where possible; otherwise cheap runtime traps.
- Explicit `dicey` only when required; it must be obvious, rare, and reviewed.
- **Memory leaks must be analyzed and resolved before the language can be considered memory-safe.**

### 4. Near-Zero Security Vulnerabilities (Memory + General)
- Eliminate classic memory corruption vectors (UAF, double-free, most overflows, leaks).
- Also prevent or minimize general security issues where the language or standard library can do so.
- Goal: both memory-related and general security attack surface as close to nil as practical.

### 5. Multi-Platform Including Windows, Embedded + Optional C FFI
- Same source targets multiple architectures and platforms: native (including Windows), web (wasm), mobile, Raspberry Pi, Arduino-class, and bare-metal.
- Emit assembly / machine code for each target architecture.
- Platform differences handled by thin host layers or compile-time flags.
- Windows is a first-class target alongside Linux, macOS, and others.
- Embedded: no OS / minimal or no libc, static allocation preferred, deterministic behavior.
- **C FFI + ABI is allowed only for external libraries** (FFmpeg, SQLite3, etc.).

### 6. Code Reusability
- Design for high code reuse across platforms, architectures, and programs.
- The same source should work with minimal or zero changes on native (including Windows), web, mobile, and embedded targets.
- Prefer small, composable, zero-cost abstractions that can be reused without duplication or runtime cost.
- Avoid platform-specific code in the core language or standard library.
- Reusability must not come at the cost of simplicity, performance, or safety.

### 7. Reliability, Isolation & Independence from Centralized Failure
- Prefer simple, predictable designs that are easy to reason about.
- Failures must be contained. A bug or resource exhaustion must not cascade.
- Core features must work offline and without external services.
- Resource use must be deterministic and bounded.
- Design for graceful degradation.

### 8. Guidelines from Dijkstra, Knuth, Turing, and similar scientists
- **Simplicity is a prerequisite for reliability** (Dijkstra). Prefer the simplest design that correctly solves the problem. Unnecessary complexity is a defect.
- Keep the language and compiler small enough that a competent person can understand them completely. Human cognitive limits are real.
- Correctness and clarity come before convenience or speed. Measure before optimizing (Knuth).
- Separate concerns sharply. Each part of the system should have one clear responsibility.
- Design so that important properties (safety, resource use, behavior) can be reasoned about or verified, not merely hoped for (Turing’s emphasis on clear, mechanical models).
- Avoid opaque or magical behavior. Systems should be inspectable and predictable.
- Favor elegant, readable solutions that remain understandable years later.
- Question every addition: does it reduce essential complexity or only hide it?

## Decision Filter
Every change must:
1. Keep language/compiler/runtime smaller or the same (**Loam must not depend on C**)
2. Produce assembly/machine code ≥ C in efficiency
3. Preserve or strengthen ownership + leak-free safety
4. Reduce memory and general security vulnerability surface
5. Work cleanly on multi-arch / embedded targets (including Windows)
6. Improve or maintain code reusability across platforms
7. Improve isolation, predictability, and independence from cascading failure
8. Follow the principles of simplicity, correctness, clarity, and verifiability (Dijkstra, Knuth, Turing)

If any answer is no → reject or simplify.

**Loam must not depend on C.** It emits assembly/machine code directly.  
C is permitted only for optional external FFI.  
Memory safety requires resolved leaks.  
Security vulnerabilities stay near-zero.  
Code must be highly reusable without sacrificing simplicity or performance.  
Windows is a first-class platform.  
Simplicity, correctness, and clarity come first.  
`dicey` is the explicit escape hatch and must stay rare and obvious.
