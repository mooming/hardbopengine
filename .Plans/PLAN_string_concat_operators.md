# PLAN — String concat operators (Java-style `+` with numbers)

Owner decision (2026-12-29): implement the full set — `operator+` for every arithmetic and
pointer type on both operand orders, and extend `operator+=` to the same type set.
Float/double formatting stays engine-consistent (`%f`), not Java-minimal.

## 1. Goal

`String + int` today resolves to built-in pointer arithmetic through the implicit
`operator const char*` (String.h:135) — `+0` silently drops the number. Overload resolution
prefers a viable user operator over a built-in that needs a user conversion, so adding concat
operators kills the hazard class at compile time. Call sites currently wrap numbers by hand
(`String("Test.data.") + String(static_cast<int>(...))`, 4 sites in OSAL).

## 2. Design

| Piece | Decision |
| --- | --- |
| Member `operator+` | `template <typename U>` constrained to arithmetic, `Pointer`, or `const char*`-convertible, excluding `String` itself; body `Append(value)` — template, so the header body is the allowed exception |
| Existing `operator+(const String&)` | stays; the constraint excludes `String`, so no template-vs-nontemplate ambiguity |
| Free `operator+` | same constraint, `(U value, const String& str)`, body `String{value}.Append(str)` — covers `5 + str`, `"raw" + str`, `'a' + str` |
| `Append`/`AppendSelf` | 12 new overloads each (bool, uchar, short, ushort, uint, long, ulong, llong, ullong, double, ldouble, Pointer), one-liners: `Append` = `Clone()` + `AppendSelf(value)`; `AppendSelf` = `AppendSelf(String{value})`. Existing direct fast paths (char/int/float/char*/String) keep their snprintf bodies |
| `operator+=` | template body unchanged (`AppendSelf(str)`); the new overloads make it resolve for all types — fixes today's ambiguity (`+= 5L`) and silent narrowing (`+= 3.0`) |
| Formatting | reuses the explicit `String(T)` constructors (snprintf: `%d`, `%f`, `%p`, `0x%02X`, bool as `true`/`false`) — one source of truth |

## 3. Files

| File | Change |
| --- | --- |
| Engine/String/String.h | template `operator+` (member + free), 24 overload declarations, `<type_traits>` include |
| Engine/String/String.cpp | 24 one-liner definitions, new StringTest testlets |
| docs/String/String/{index,operator-add,operator-add-assign,append,append-self}.html | reference updates |
| JOURNAL.md, this plan | record |

## 4. Verification

1. StringTest: new testlets — `str + int`, `int + str`, `str + float` (`1.500000`), `str + double`,
   `str + "raw"`, `'a' + str`, `str + true` (`true`), `str += long/double/unsigned`, `String + String` regression.
2. EngineTest full suite, Debug and Release.
3. Standards scripts on touched files; docs_coverage check-file; htmlcheck.
4. Commits: code and docs in separate commits.
