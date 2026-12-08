# 14 — C++ Style Guide (how Korin code looks)

Companion to `01-coding-rules.md` (01 = *what* is allowed; this doc = *how it's written*).
Goal from the book: code that is readable, hard to misuse, and makes errors stick out. Pick a convention, then **be consistent**. [GEA1 §3.1.3]

Sources: GEA1 §3.1.2.2 (which language features to use), §3.1.3 (coding standards), §3.2.3 (errors), §3.3 (data layout).
Outside guides worth reading (not copied here): *C++ Core Guidelines* (Stroustrup/Sutter), *Google C++ Style Guide*, Meyers' *Effective C++* / *Effective Modern C++*, Lakos' *Large-Scale C++ Software Design* (GEA1 §3.1.3 recommends Meyers' *Effective C++* series, *Effective STL* and Lakos).

---

## 1. Naming

| Thing | Style | Example |
|---|---|---|
| Namespace | lowercase, short | `kr`, `kr::rhi`, `kr::math` |
| Type (class/struct/enum/alias/concept) | `PascalCase` | `RenderDevice`, `TextureHandle` |
| Function / method | `camelCase`, verb first | `createBuffer()`, `isVisible()` |
| Local var / parameter | `camelCase` | `vertexCount`, `outResult` |
| Member (private, class) | `m_` + camelCase | `m_capacity` |
| Member (public POD struct) | camelCase, no prefix | `pos.x`, `desc.width` |
| Static member | `s_` + camelCase | `s_instanceCount` |
| Global | `g_` + camelCase (rare) | `g_engine` |
| Constant / `constexpr` | `k` + PascalCase | `kMaxLights`, `kPi` |
| Enum value | PascalCase (always `enum class`) | `Format::Rgba8Unorm` |
| Macro | `KR_` + UPPER_SNAKE | `KR_ASSERT`, `KR_PLATFORM_WINDOWS` |
| Template param | PascalCase, short | `T`, `TAllocator`, `N` |
| File | `snake_case` | `string_id.h`, `string_id.cpp` |

Rules:
- Names say purpose; no lookup-table abbreviations. Spend time on names. [GEA1 §3.1.3]
- Booleans read as questions: `isLoaded`, `hasNormals`, `shouldClose`.
- Units in names when ambiguous: `durationSec`, `sizeBytes`, `angleRad`.
- Out-params prefixed `out`: `bool tryGet(Key k, Value& outValue)`.
- Sizes/counts: `count` = number of elements, `size` = bytes. Never mix.

## 2. Namespaces

- Everything in `kr`. One sub-namespace per module that has many symbols: `kr::rhi`, `kr::math`, `kr::jobs`. Max 2 levels. [GEA1 §3.1.3: don't nest too deep]
- Private helpers in `.cpp`: anonymous namespace. Implementation details in headers: `kr::detail`.
- **Never** `using namespace` in a header. In `.cpp` only for your own `kr` namespaces, never `std`.
- C++17 nested syntax.

```cpp
// include/korin/rhi/buffer.h
namespace kr::rhi {
struct BufferDesc { /* ... */ };
BufferHandle createBuffer(Device& device, const BufferDesc& desc);
}  // namespace kr::rhi

// src/rhi/buffer.cpp
namespace kr::rhi {
namespace {
u32 alignUp(u32 v, u32 a) { return (v + a - 1) & ~(a - 1); }
}  // namespace
// ...
}  // namespace kr::rhi
```

## 3. Files, headers, includes

- `#pragma once` in every header.
- Layout: `include/korin/<module>/<file>.h` (public), `src/<module>/<file>.cpp` (private). One main type per file pair.
- Include order (blank line between groups; clang-format sorts within groups):
  1. matching header (`#include "korin/core/string_id.h"` first in `string_id.cpp` — proves the header is self-contained)
  2. other `korin/` headers
  3. third-party (`<imgui.h>`)
  4. standard library (`<cstdint>`, `<atomic>`)
- Headers include only what they use; forward-declare everything else. Interfaces are king: headers clean, minimal, commented. [GEA1 §3.1.3]
- No heavy std headers (`<iostream>`, `<regex>`, `<functional>`) in public engine headers: they hurt compile time.
- Platform/OS headers never in public headers (doc 02).

```cpp
#pragma once

#include "korin/core/types.h"

namespace kr {
class Allocator;          // forward declare instead of #include
struct StringId;

class ResourceRegistry {
  public:
    explicit ResourceRegistry(Allocator& allocator);
    // ...
};
}  // namespace kr
```

## 4. Formatting (`.clang-format`)

Let the tool decide; never argue in review. Put this at repo root:

```yaml
# .clang-format — Korin
BasedOnStyle: LLVM
Language: Cpp
Standard: c++20
IndentWidth: 4
TabWidth: 4
UseTab: Never
ColumnLimit: 110
AccessModifierOffset: -2
BreakBeforeBraces: Attach
AllowShortFunctionsOnASingleLine: InlineOnly
AllowShortIfStatementsOnASingleLine: Never
AllowShortLoopsOnASingleLine: false
AllowShortBlocksOnASingleLine: Never
AlwaysBreakTemplateDeclarations: Yes
BinPackArguments: false
BinPackParameters: false
PointerAlignment: Left
ReferenceAlignment: Left
DerivePointerAlignment: false
NamespaceIndentation: None
FixNamespaceComments: true
SortIncludes: CaseSensitive
IncludeBlocks: Regroup
IncludeCategories:
  - Regex: '^"korin/'
    Priority: 2
  - Regex: '^<(imgui|nlohmann|cgltf|assimp|stb|volk|vulkan|glad)'
    Priority: 3
  - Regex: '^<'
    Priority: 4
  - Regex: '.*'
    Priority: 5
SpaceAfterTemplateKeyword: true
SpaceBeforeParens: ControlStatements
Cpp11BracedListStyle: true
InsertBraces: true
SeparateDefinitionBlocks: Always
MaxEmptyLinesToKeep: 1
```
(The matching header is detected automatically and kept first.)

Key choices: 4 spaces, 110 cols, `T* p` / `T& r` (type-side), braces always (even one-line `if`), `} // namespace x` comments.

## 5. Types & variables

- Use engine fixed-width aliases: `u8 u16 u32 u64 i8 i16 i32 i64 f32 f64 usize`. Plain `int` only for small loop counters if you want. [GEA1 §3.3.2]
- `auto`: only when the type is obvious on the same line, for iterators, lambdas, or inside templates. Not for return values of engine calls. This mirrors Naughty Dog's rule. [GEA1 §3.1.2.2]
```cpp
auto* mesh = allocator.create<Mesh>();      // ok: type on the line
auto it = map.find(id);                     // ok: iterator
u32 count = registry.count();               // not: auto count = ...
```
- Initialize every variable. Default member initializers in structs:
```cpp
struct TextureDesc {
    u32 width = 1;
    u32 height = 1;
    u32 mipCount = 1;
    Format format = Format::Rgba8Unorm;
    TextureUsage usage = TextureUsage::Sampled;
};
```
- Designated initializers for descriptor structs (C++20) — reads like named arguments:
```cpp
TextureHandle tex = device.createTexture({
    .width = 1024,
    .height = 1024,
    .mipCount = 11,
    .format = Format::Bc7Srgb,
});
```
- `enum class` always; give an underlying type for anything stored or serialized: `enum class Format : u16 { ... };`
- Flags: `enum class` + `KR_ENUM_FLAGS(TextureUsage)` macro that defines `| & ~` operators.

## 6. References, pointers, ownership

| Need | Use |
|---|---|
| Read-only input, not null | `const T&` (small trivially-copyable types like `Vec3`, handles, `StringId`: pass **by value**) |
| Output / in-out, not null | `T&` named `out...` |
| Optional (may be null) | `T*` — and check it |
| Non-owning sequence | `Span<T>` / `Span<const T>` |
| Non-owning string | `StringView` |
| Owning single object | `UniquePtr<T>` (own, allocator-aware) or the owning allocator |
| Reference to engine object that can die | **Handle** (index + generation), never raw pointer [GEA2 §17.5.3] |

- No owning raw pointers. No `shared_ptr` in runtime code (hidden atomics/refcount cost; GEA warns smart pointers can be costly and bug-prone [GEA2 §17.5.2]). Refcounted resources use the resource manager's handles (doc 08).
- `nullptr`, never `NULL`/`0`.

```cpp
// good
void drawMesh(CommandList& cmd, MeshHandle mesh, const Mat4& world);
bool tryLoad(StringView path, Span<u8> outBytes, usize& outSize);
Entity findByName(const World& world, StringId name);   // returns invalid handle if not found

// bad
void drawMesh(CommandList* cmd, Mesh* mesh, Mat4 world);   // nullable? owner? 64-byte copy
```

## 7. const, constexpr, noexcept

- `const` by default: locals that don't change, member functions that don't mutate, pointers/refs to input.
- `constexpr` for compile-time constants and math helpers; `consteval` for things that must never run at runtime (the `_sid` literal).
- No `#define` constants: `inline constexpr u32 kMaxFramesInFlight = 3;`
- `[[nodiscard]]` on anything returning an error code, handle, or allocated memory.
- Exceptions are off (01), so `noexcept` is not required everywhere; add it on move ctors/assignments (containers rely on it).

```cpp
inline constexpr f32 kPi = 3.14159265358979f;

[[nodiscard]] constexpr f32 toRadians(f32 deg) { return deg * (kPi / 180.0f); }

class Array {
  public:
    [[nodiscard]] usize count() const { return m_count; }
    [[nodiscard]] bool isEmpty() const { return m_count == 0; }
};
```

## 8. Classes & structs

- `struct` = plain data, all public, no invariants (descriptors, components, POD). `class` = has invariants, private data.
- Member order in a class: `public` types → `public` functions → `private` functions → `private` data. Data ordered big→small to cut padding. [GEA1 §3.3.7.1]
- Rule of zero; if you must write one special member, write/delete all five.
- Non-copyable resources: delete copy, allow move.
- `explicit` on single-argument constructors.
- `virtual` only at real seams; mark overrides `override`, leaf classes `final`. Prefer composition over inheritance. [GEA1 §3.1.1.5]
- Empty ctor/dtor + explicit `startUp()/shutDown()` for engine subsystems. [GEA1 §6.1.2]

```cpp
class Window final {
  public:
    Window() = default;
    ~Window() = default;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] bool startUp(const WindowDesc& desc);
    void shutDown();
    void pumpEvents();

    [[nodiscard]] bool shouldClose() const { return m_shouldClose; }
    [[nodiscard]] void* nativeHandle() const { return m_native; }

  private:
    void* m_native = nullptr;
    u32 m_width = 0;
    u32 m_height = 0;
    bool m_shouldClose = false;
};
```

## 9. Functions

- Short; one job. If it needs a comment per block, split it.
- ≤ 4 params; more → a `...Desc` struct.
- Early return over nested `if`.
- Return values over out-params when it's one value; `Result<T>` for fallible ops (01).

```cpp
[[nodiscard]] Result<MeshHandle> loadMesh(ResourceManager& rm, StringView path) {
    FileHandle file = fs::open(path);
    if (!file.isValid()) {
        KR_LOG(Asset, Warn, "mesh not found: %.*s", KR_SV_ARG(path));
        return Error::NotFound;
    }
    // ...
}
```

## 10. Errors & asserts (style side of doc 01)

- `KR_ASSERT(cond, "msg %d", x)` for programmer errors; `KR_VERIFY(expr)` when the expression must still run in Shipping. Never side effects inside `KR_ASSERT`. [GEA1 §3.2.3.3]
- Make errors stick out: an `if` that handles failure comes first and returns. [GEA1 §3.1.3]
- Don't silently ignore a `[[nodiscard]]` result; if intended, `(void)` cast + comment.

```cpp
void* LinearAllocator::alloc(usize size, usize align) {
    KR_ASSERT(isPowerOfTwo(align), "align %zu not power of two", align);
    usize start = alignUp(m_offset, align);
    if (start + size > m_capacity) {
        return nullptr;   // caller decides; out-of-memory is not a programmer error here
    }
    m_offset = start + size;
    return m_base + start;
}
```

## 11. Templates

- Use for containers, math, handles, small generic helpers. No template metaprogramming tricks: every programmer must be able to debug any code fast. [GEA1 §3.1.2.2]
- Constrain with C++20 `concept`s / `requires` instead of SFINAE.
- Keep template bodies small; move non-dependent code to a `.cpp`.

```cpp
template <typename T>
concept TriviallyRelocatable = std::is_trivially_copyable_v<T>;

template <typename T, typename TTag>
struct Handle {
    u32 index = 0;
    u32 generation = 0;
    [[nodiscard]] bool isValid() const { return generation != 0; }
    friend bool operator==(Handle, Handle) = default;
};

struct TextureTag {};
using TextureHandle = Handle<struct Texture, TextureTag>;
```

## 12. Macros

Macros ignore namespaces and scope, so name them carefully and use few. [GEA1 §3.1.3]
Allowed uses: asserts/logging (need `__FILE__`/`__LINE__`), platform/build switches, profiler scopes, enum-flag helpers.
- Always `KR_` prefix, UPPER_SNAKE.
- Wrap statements in `do { } while (0)`; parenthesize args.
- Prefer `constexpr`, `inline` functions, templates for everything else.

```cpp
#if KR_ENABLE_ASSERTS
#define KR_ASSERT(cond, ...)                                                    \
    do {                                                                        \
        if (!(cond)) [[unlikely]] {                                             \
            ::kr::detail::assertFailed(#cond, __FILE__, __LINE__, __VA_ARGS__); \
            KR_DEBUG_BREAK();                                                   \
        }                                                                       \
    } while (0)
#else
#define KR_ASSERT(cond, ...) do { (void)sizeof(cond); } while (0)
#endif
```

## 13. Comments & docs

- Header: one-line doc comment per public type/function saying *what* + *ownership/threading*. `.cpp`: explain *why*, not *what*.
- Tag thread safety (doc 06): `// Thread-safe.` / `// Main thread only.` / `// Job-safe.`
- `// TODO(name): ...` and `// HACK: ...` greppable.
- Cite the book when you implement a technique: `// Double-ended stack allocator, GEA1 §6.2.1.1`.

```cpp
/// Fixed-size block allocator. O(1) alloc/free, no fragmentation. GEA1 §6.2.1.2
/// Not thread-safe; use one pool per thread or guard externally.
class PoolAllocator final : public Allocator { /* ... */ };
```

## 14. Modern C++ feature list (runtime code)

Like Naughty Dog, keep an explicit allow-list; tools code may be more liberal. [GEA1 §3.1.2.2]

| Use freely | Use with care | Don't use in runtime |
|---|---|---|
| `nullptr`, `enum class`, `constexpr`, `[[nodiscard]]`, `override`/`final`, range-for, structured bindings, designated init, `std::bit_cast`, concepts, `if constexpr`, `<atomic>`, `<cstdint>`, `<type_traits>` | lambdas (no captures that allocate), `auto` (rules §5), templates (§11), `std::span`/`std::string_view` (or own `Span`/`StringView`), `consteval`, coroutines (only for jobs, doc 06) | exceptions, RTTI/`dynamic_cast`, `std::shared_ptr`, `std::function` (allocates), iostreams, `std::regex`, allocating `std::` containers in hot paths, modules (tooling not ready everywhere), template metaprogramming |

## 15. Full example (header + source)

```cpp
// include/korin/core/string_id.h
#pragma once

#include "korin/core/types.h"

namespace kr {

/// 64-bit hashed string identifier (FNV-1a). Compare/hash in O(1). GEA1 §6.4.3.1
struct StringId {
    u64 value = 0;

    friend bool operator==(StringId, StringId) = default;
};

namespace detail {
constexpr u64 fnv1a(const char* s, usize n) {
    u64 h = 14695981039346656037ull;
    for (usize i = 0; i < n; ++i) {
        h ^= static_cast<u8>(s[i]);
        h *= 1099511628211ull;
    }
    return h;
}
}  // namespace detail

/// Runtime hashing; also registers the string in the debug name table (Dev builds).
[[nodiscard]] StringId internString(const char* str, usize length);

/// Debug-only reverse lookup. Returns "<unknown>" if not interned. Main thread only.
[[nodiscard]] const char* debugName(StringId id);

inline namespace literals {
/// Compile-time literal: `StringId id = "player"_sid;`
consteval StringId operator""_sid(const char* s, usize n) {
    return StringId{detail::fnv1a(s, n)};
}
}  // namespace literals

}  // namespace kr
```

```cpp
// src/core/string_id.cpp
#include "korin/core/string_id.h"

#include "korin/core/hash_map.h"

namespace kr {
namespace {
HashMap<u64, const char*>* g_debugNames = nullptr;   // created in startUp(), Dev builds only
}  // namespace

StringId internString(const char* str, usize length) {
    u64 h = detail::fnv1a(str, length);   // same hash as the _sid literal
#if KR_BUILD_DEV || KR_BUILD_DEBUG
    if (g_debugNames != nullptr) {
        g_debugNames->insertIfMissing(h, str);
    }
#endif
    return StringId{h};
}

}  // namespace kr
```

---

## Checklist for every PR
- [ ] clang-format clean, clang-tidy clean, no warnings.
- [ ] Names follow §1; no `using namespace` in headers.
- [ ] Headers self-contained; includes grouped.
- [ ] No owning raw pointers, no hidden allocations.
- [ ] `[[nodiscard]]` on fallible/handle-returning functions.
- [ ] Thread-safety noted on public APIs.
- [ ] Book section cited for any non-trivial technique.
