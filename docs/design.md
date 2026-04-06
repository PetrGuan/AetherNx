# AetherNx — Next-Generation Nintendo Switch Emulator Design Spec

## Overview

AetherNx is a full-featured Nintendo Switch emulator capable of running commercial Switch 1 and Switch 2 game ROMs on PC. The architecture follows a **hybrid model**: a deterministic core (CPU, memory, HLE services) with asynchronous peripherals (GPU, audio), connected by lock-free queues.

## Target & Scope

- **Goal**: Run commercial Switch 1 and Switch 2 games at playable performance
- **Initial platform**: Windows (x86_64)
- **Language**: C++ (core)
- **Build system**: CMake + vcpkg

## Hardware Targets

| Spec | Switch 1 | Switch 2 |
|------|----------|----------|
| SoC | Tegra X1 | Tegra T239 |
| CPU | 4x Cortex-A57 (ARMv8-A) | 8x Cortex-A78C (ARMv8-A) |
| CPU cores for games | 3 | 6 |
| GPU | Maxwell, 256 CUDA cores | Ampere, 1536 CUDA cores |
| RAM | 4GB LPDDR4 | 12GB LPDDR5X |
| Display | 720p/1080p | 1080p 120Hz / 4K 60Hz HDR |

**Key insight**: CPU instruction set is identical (ARMv8-A) — one CPU emulator serves both. GPU is the real divergence point (Maxwell vs Ampere). Hardware differences are parameterized via `HardwareConfig`, not branched with conditionals.

## Architecture: Hybrid Model

### Deterministic Core (tightly coupled, same thread context)

- **CPU Emulation** — Interpreter + JIT dual mode
- **Memory Management** — mmap fast path + exception-based MMIO interception
- **HLE Services** — OS syscall and IPC service emulation
- **HLE Scheduler** — 1:1 thread mapping with synchronization semantic translation

### Async Peripherals (independent threads, queue-connected)

- **GPU Thread** — Consumes command queue, translates shaders, renders via HAL
- **Audio Thread** — Consumes audio buffer, outputs via cubeb/SDL Audio
- **Input** — SDL poll, synchronous per-frame read

### Thread Communication (4 boundaries, all lock-free)

| Boundary | Direction | Mechanism |
|----------|-----------|-----------|
| Core → GPU | Command submission | Lock-free SPSC ring buffer |
| GPU → Core | Fence completion | Atomic variables |
| Core → Audio | Audio data | Lock-free SPSC ring buffer |
| Input → Core | Controller state | Per-frame atomic copy |

## CPU Emulation

### Dual-mode: Interpreter + JIT

- **Interpreter**: Reference implementation ("test oracle"). Executes ARM instructions directly in C++. Used for debugging and correctness verification.
- **JIT**: Dynamic recompiler (ARM → x86_64). Translates ARM instruction blocks into native x86 code at runtime. Used for actual gameplay performance.
- **Verification mode**: Both execute the same code path, register/memory state compared after each block. Divergence = bug detected immediately.
- **Shared components**: ARM instruction decoder (`arm_decoder.h`) is shared between both.
- **Unified interface**: `CpuExecutor` base class with `execute(CpuState&, cycles)` — runtime switchable.

## Memory Management

### Multi-mode memory manager

- **Host mode (default)**: Reserve guest-sized virtual address region at `BASE`. Guest address `A` maps to `BASE + A`. JIT-generated code accesses memory directly via pointer — zero overhead.
- **Software mode (fallback)**: Full software page table translation. Every memory access goes through translation layer. Slow but fully accurate, supports memory aliasing.
- **Host unchecked mode**: Same as Host but without bounds checking. Maximum performance.
- **MMIO handling**: MMIO regions set as inaccessible via `VirtualProtect`. Access triggers Structured Exception Handling (SEH) on Windows → routed to device emulation (GPU registers, audio, etc.).

## GPU Emulation

### Command Pipeline

```
Game calls nvdrv service via IPC
    → HLE nvdrv handles ioctl
    → reads GPU command buffer address from guest memory
    → parses and pushes commands to GpuCommandQueue
    → GPU thread consumes → parse Maxwell/Ampere commands
    → encounter shader → decode GPU machine code → IR → optimize
    → emit SPIR-V (Vulkan) or GLSL (OpenGL)
    → HAL draw calls → present frame
```

Note: GPU command submission goes through the HLE nvdrv service (IPC path), not MMIO interception. MMIO is used for GPU register reads/writes (e.g., querying GPU status), not for command buffer submission.

### GPU HAL (Hardware Abstraction Layer)

Abstract interface (`GpuHal`) with two implementations:
- **Vulkan backend** — Primary, highest performance
- **OpenGL backend** — Compatibility fallback

HAL covers: render targets, viewports, resource creation (textures, buffers, shaders), draw/dispatch calls, fence synchronization, frame presentation.

### Shader Translation

- **Pipeline**: NVIDIA GPU machine code → Decoder → Custom IR → Backend (SPIR-V / GLSL)
- **IR design**: Frontend (machine code → IR) written once. Each output backend is independent.
- **Shader cache**: Persistent on-disk cache. First encounter triggers translation; subsequent loads skip directly to compiled shader. Essential for acceptable user experience — without cache, shader compilation stutter makes games unplayable.
- **Async compilation**: New shaders compiled on background thread. Fallback shader used until compilation completes.

### Switch 2 GPU Support

- Maxwell instruction set is the baseline capability
- Ampere-specific features (ray tracing, DLSS, new shader features) are optional extensions
- `HardwareConfig` reports capability flags (`supports_ray_tracing`, `supports_dlss`)
- GPU command parser handles both instruction sets (Ampere is superset of Maxwell)

## OS Service Emulation

### HLE-first, LLE-ready

- **Default**: All OS services implemented as HLE — C++ reimplementations of Horizon OS service behavior
- **Architecture**: Each service implements `HleService` interface, registered in `ServiceManager` (simple map lookup)
- **LLE escape hatch**: Module boundaries designed so any individual service can be replaced with LLE implementation (running real firmware code) without affecting other services
- **Key services** (priority order): `nvdrv` (GPU), `vi` (display), `fsp-srv` (filesystem), `hid` (input), `set:sys` (settings), `audout`/`audren` (audio)

### Thread Management

- 1:1 mapping: Each Switch thread = one host thread (via `CreateThread`)
- HLE scheduler intercepts synchronization SVCs (`svcWaitSynchronization`, `svcSignalEvent`, etc.) and translates to host primitives with Switch-compatible semantics
- No full scheduler reimplementation — host OS handles actual scheduling

## Audio

- Same strategy as OS services: HLE-first, LLE-ready
- HLE intercepts `audout`/`audren` service calls, pushes PCM data to audio ring buffer
- Audio thread consumes buffer, outputs via cubeb (handles WASAPI/PulseAudio/PipeWire differences)
- Priority: Sound output first, accuracy later

## Input

- SDL `GameController` API handles PC-side input abstraction
- Unified `ControllerState` struct filled each frame from SDL events:
  - Buttons (u64 bitfield), analog sticks (float pairs), touch points
  - Gyro/accelerometer fields present but filled with zeros until implemented
- Priority: Buttons + sticks + touch (day 1), gyro (later), HD rumble (later), IR camera (probably never)

## ROM Loading

### Pipeline

```
User provides prod.keys → KeyManager loads keys
NSP/XCI → Unpack → NCA containers → AES decrypt (OpenSSL) → ExeFS + RomFS
ExeFS → NSO loader → decompress .text/.rodata/.data → map to guest memory
```

- Both NSP and XCI supported from day 1 (both are thin wrappers around NCA)
- Encryption handled by OpenSSL/mbedtls — never roll custom crypto
- Keys must be user-provided (legal requirement)

## UI

- **Dear ImGui** — embedded in render window
- Game library list, settings panel, controller mapping
- Debug tools: CPU register viewer, disassembly, memory viewer, GPU state inspector, frame time graph
- No Qt, no separate UI framework — ImGui is the final UI, not a placeholder

## Logging & Tracing

Essential debugging infrastructure, built in Phase 0:

- **Per-module log levels**: CPU, GPU, HLE, Memory, Loader each have independent verbosity control (Error/Warn/Info/Debug/Trace)
- **SVC trace**: Every system call logged with arguments and return values at Debug level
- **IPC trace**: Every service request logged with command ID and payload summary at Debug level
- **GPU command trace**: Optional (high volume), toggled separately
- **Output**: Console + file, with timestamps and thread IDs
- **Implementation**: Lightweight, header-only. `spdlog` via vcpkg or similar. No custom logging framework.

## Error Handling for Unimplemented Services

When a game calls an SVC or IPC command that hasn't been implemented yet:

- **Return an appropriate error code** (not success) — most games have fallback logic for unsupported features
- **Log a warning** with the service name, command ID, and calling address — this tells the developer exactly what to implement next
- **Never silently succeed** — pretending an unimplemented call succeeded leads to subtle, hard-to-diagnose bugs downstream
- **Never halt execution** — unless the missing service is critical (e.g., nvdrv), let the game continue and see how far it gets

## Frame Pacing

Switch games target 30fps or 60fps (Switch 2: up to 120fps). The emulator must prevent running faster than real hardware:

- **VSync-based**: When GPU backend vsync matches target framerate, use it directly
- **Software timer fallback**: When vsync is unavailable or doesn't match, use high-resolution timer (`QueryPerformanceCounter` on Windows) to sleep until frame deadline
- **Coordination point**: The `vi` display service's buffer swap is the natural frame boundary — frame pacing logic lives here
- **Speed control**: Expose a speed multiplier (1x = normal, 2x = fast forward, uncapped = benchmark mode) for user convenience

## Virtual Clock / Timer Emulation

Games read time via `svcGetSystemTick` and `svcGetSystemInfo`. The emulator must provide a virtual clock:

- **Virtual tick counter**: Advances proportionally to emulated CPU cycles, not wall clock time
- **Pause-aware**: When emulation is paused, virtual clock stops — games don't perceive a time skip on resume
- **Wall clock fallback**: For services that need real-world time (e.g., save file timestamps), provide actual system time separately
- **Tick rate**: Match Switch's CNTFRQ (19.2 MHz) for compatibility

## Project Structure

```
AetherNx/
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg.json
├── src/
│   ├── main.cpp
│   ├── core/
│   │   ├── cpu/
│   │   │   ├── interpreter/
│   │   │   ├── jit/
│   │   │   └── arm_decoder.h
│   │   ├── memory/
│   │   │   ├── memory_manager.h
│   │   │   ├── page_table.h
│   │   │   └── mmio.h
│   │   ├── hle/
│   │   │   ├── kernel/
│   │   │   ├── services/ (fs, hid, audio, vi, nvdrv, ...)
│   │   │   └── ipc.h
│   │   └── hardware/
│   │       └── hardware_config.h
│   ├── gpu/
│   │   ├── gpu_thread.h
│   │   ├── command_parser.h
│   │   ├── shader/ (decoder, ir, backend_spirv, backend_glsl, shader_cache)
│   │   ├── hal/ (hal.h, vulkan/, opengl/)
│   │   └── texture/
│   ├── audio/
│   │   ├── audio_thread.h
│   │   └── audio_output.h
│   ├── input/
│   │   ├── input_manager.h
│   │   └── controller_state.h
│   ├── loader/
│   │   ├── nsp.h, xci.h, nca.h
│   │   └── key_manager.h
│   └── frontend/
│       ├── imgui_frontend.h
│       ├── game_list.h, settings.h
│       └── debug/ (cpu_debugger, memory_viewer, gpu_debugger)
├── tests/
│   ├── cpu/
│   ├── gpu/
│   └── loader/
└── docs/
```

## Key Interfaces

### HardwareConfig

Single source of truth for hardware differences. Factory methods `Switch1()` and `Switch2()` return presets. All modules read parameters from this struct — no `if (isSwitch2)` scattered in code.

### GpuHal

Abstract interface for graphics backends. Methods: init, shutdown, render state setup, resource creation, draw/dispatch, fence management, present. Vulkan and OpenGL each provide a concrete implementation.

### GpuCommandQueue

Lock-free SPSC ring buffer (capacity 65536). CPU thread pushes, GPU thread pops. Head and tail on separate cache lines to avoid false sharing.

### HleService + ServiceManager

Each OS service implements `HleService` (getName, handleRequest). `ServiceManager` holds a map of registered services. IPC requests are parsed and dispatched by service name.

### CpuExecutor

Base class with `execute(CpuState&, cycles)` and `invalidateCache(addr, size)`. Interpreter and JitCompiler both implement this. Runtime switchable for debug comparison.

## Development Milestones

### Phase 0: Skeleton (1-2 weeks)
- CMake + vcpkg builds successfully
- ImGui + SDL window displays "AetherNx"
- Project structure created (empty modules)
- HardwareConfig presets implemented
- Logging framework (spdlog) integrated, per-module log levels working
- Virtual clock stub (returns ticks based on host high-res timer initially)
- **Gate**: Compiles, window appears, logs visible in console and file

### Phase 1: ROM Loading (2-3 weeks)
- prod.keys loading
- NSP/XCI unpack → NCA decrypt → ExeFS extract
- NSO loader: decompress code segments
- Hex viewer + ARM disassembly in ImGui
- **Gate**: Load a real game ROM, see ARM instructions in UI

### Phase 2: CPU Interpreter (4-6 weeks)
- Memory manager (host mmap mode)
- ARM instruction decoder
- Interpreter: common instruction subset
- Minimal HLE kernel SVCs
- **Gate**: CPU executes game code, SVC call sequence visible in logs

### Phase 3: HLE Services Minimum Set (4-6 weeks)
- IPC framework
- Critical services: set:sys, fsp-srv, nvdrv, vi, hid
- Thread management SVCs
- **Gate**: Game passes initialization, nvdrv receives GPU command submissions

### Phase 4: GPU First Frame (6-10 weeks)
- GPU command queue + GPU thread
- Maxwell command parser
- Shader pipeline: decoder → IR → SPIR-V
- HAL Vulkan implementation (basic)
- Shader cache (persistent)
- **Gate**: Game graphics appear on screen (even if broken)

### Phase 5: Playable (8-12 weeks)
- JIT compiler (interpreter → JIT performance jump)
- Interpreter vs JIT auto-comparison verification
- OpenGL backend
- Audio output
- Input refinement
- Ongoing HLE service gap-filling
- **Gate**: At least one game playable with graphics, audio, and input

## Design Principles (Carmack Rules)

1. **Make it correct, then make it fast** — Interpreter first, JIT second
2. **No speculative abstraction** — Every interface must justify its existence with multiple implementations
3. **Parameterize, don't branch** — Hardware differences in config structs, not conditionals
4. **Lock-free boundaries** — All cross-thread communication via SPSC queues or atomics
5. **HLE first, LLE when forced** — Don't simulate what you can reimplement
6. **Never roll your own crypto** — OpenSSL/mbedtls for all encryption
7. **Ship verifiable milestones** — Each phase ends with a visible, testable result
