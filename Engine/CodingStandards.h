// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <string>
#include <vector>

#include "Core/Debug.h"

/*
 * Include and define directives are grouped at the top of the file. After the
 * last include / define directive, place exactly ONE empty line before the
 * first code body.
 *
 * Note this deliberately contradicts the older "two empty lines" wording still
 * found in docs/CodingStandards.md, and it is not a style choice: clang-format
 * collapses any count of blank lines after the include block down to exactly
 * one, measured for 1, 2, 3 and 4 blank lines. The configured build has no
 * BreakAfterIncludes option to opt out. Writing two therefore produces a file
 * that clang-format rewrites on every run, so the standard follows the tool.
 *
 * Include ordering — three blocks, each sorted alphabetically:
 *   1. the file's own header, then a blank line (omitted when none exists)
 *   2. standard headers, then a blank line
 *   3. project headers
 *
 * Formatting conventions used throughout this file:
 * - Tabs for indentation (not spaces).
 * - 120-character column limit.
 * - Files end with a trailing newline.
 * - Namespace bodies are NOT indented.
 * - Brace style is Allman: the line always breaks before an opening brace, and
 *   an empty body still gets its braces on separate lines. There are no
 *   exemptions. See CodingStandardsBase::ProcessBraced for the rule, and
 *   .clang-format for the machine-readable form.
 */


namespace hbe
{
/* Top-level namespace for all HardBop Engine code */

// ========================================================================
// NAMESPACE: examples
// Everything lives here: the POD, the interface, the base, the concrete
// class, and all convention-demonstration types.  Consumers reference
// the relevant type directly via hbe::examples::.
// ========================================================================
namespace examples
{
// ========================================================================
// POD STRUCT: CodingStandardsData
// Demonstrates naming and POD conventions:
//   - Classes, functions, and types use PascalCase
//     (e.g. CodingStandardsData, CodingStandardsBase).
//   - Use class by default; use struct only for POD types.
//   - POD structs: trivial, standard layout, no virtual methods,
//     no user-defined special members, brace-initialization ready.
//   - Member variables use camelCase (e.g. maxNameLength, version),
//     no m_ prefix, no Hungarian notation.
// ========================================================================
struct CodingStandardsData
{
	int version;
	size_t maxNameLength;
	bool isInitialized;
};

/* Validate struct layout / size assumptions at compile time */
static_assert(sizeof(CodingStandardsData) >= sizeof(int) + sizeof(size_t) + sizeof(bool),
			  "CodingStandardsData is unexpectedly small");

// ========================================================================
// INTERFACE: ICodingStandards
// Demonstrates interface conventions: I-prefix, pure virtual (= 0),
// virtual destructor, and abstract contract.
// ========================================================================
/**
 * @brief Interfaces should be pure virtual — every method except the
 * virtual destructor must be declared with `= 0`.
 *
 * A pure virtual interface enforces a strict contract: it defines what
 * a type can do without prescribing how or what state it holds. This
 * decouples abstraction from implementation, allowing any conforming
 * type to be substituted freely.
 *
 * Why: A virtual method with a default implementation in an interface is
 * ambiguous — it blurs the line between a base class that provides
 * optional defaults and a pure contract.  Using `= 0` forces every
 * derived class to provide its own implementation, eliminating the risk
 * of accidentally inheriting a default that may be semantically wrong.
 * The `I` prefix makes the interface nature visible at the declaration
 * site so the reader does not need to scan the member list.
 */
class ICodingStandards
{
public:
	virtual ~ICodingStandards() = default;

	virtual void Validate() const = 0;
	virtual void Initialize() = 0;
	[[nodiscard]] virtual bool IsValid() const = 0;
};

// ========================================================================
// RVO/NRVO: InlinedData (large-ish stack data type)
// A 4 KiB data block initialized from a single int value.
// Exists so the CodingStandardsBase methods below can demonstrate
// RVO vs. NRVO vs. std::move-on-return behaviour.
// ========================================================================
class InlinedData final
{
public:
	int buffer[1024];

	explicit InlinedData(int value = 0) noexcept;
};

/*
 * A reusable processing component.
 * Encapsulates a value and a work buffer. Designed to be
 * used as a building block via composition, not as a
 * base class.
 */
class DataProcessor
{
private:
	int value;
	int workBuffer[256];

public:
	explicit DataProcessor(int initialValue) noexcept;
	void Process() noexcept;
	[[nodiscard]] int GetValue() const noexcept;

	/*
	 * in-prefix parameter: When a function parameter would collide
	 * with a member variable name, prefix it with `in`.
	 * Here `inValue` avoids colliding with the member `value`.
	 */
	void SetValue(int inValue) noexcept;
};

class TextBuffer final
{
private:
	char* data;
	size_t length;

public:
	TextBuffer() noexcept;
	explicit TextBuffer(const char* text) noexcept; // Allocates, but the funnel aborts instead of throwing
	TextBuffer(const TextBuffer& other) noexcept; // Allocates, but the funnel aborts instead of throwing
	TextBuffer(TextBuffer&& other) noexcept;
	TextBuffer& operator=(const TextBuffer& other) noexcept;
	TextBuffer& operator=(TextBuffer&& other) noexcept;
	~TextBuffer();

	[[nodiscard]] const char* GetText() const noexcept;
};

/* Type aliases and template type parameters use T prefix */
using TData = CodingStandardsData;
using TLogOutFunc = void (*)();
using TAllocFunc = void (*)(void*, size_t);

/* Template type parameters also use T prefix */
template <typename TEntry>
class TemplateExample final
{
	/* Validate template parameter constraints at compile time */
	static_assert(std::is_integral_v<TEntry>, "TemplateExample requires an integral type");

private:
	TEntry value;

public:
	explicit TemplateExample(const TEntry& initial) noexcept
		: value(initial)
	{
	}

	[[nodiscard]] const TEntry& GetValue() const
	{
		return value;
	}
};

/*
 * BAD EXAMPLE: Inheritance for component reuse.
 * Inheriting from DataProcessor just to use its Process()
 * and work buffer creates an is-a relationship that is
 * semantically incorrect. The base's full interface leaks
 * including GetValue() which may not make sense for this type.
 *
 * Why (cache): Base and derived members interleave in a single
 * allocation. The work buffer is always present regardless of
 * whether this type needs its own processing strategy.
 *
 * Why (flexibility): BadProcessor exposes GetValue() and
 * Process() as public methods even though only Process() is
 * relevant. There is no way to restrict the inherited
 * interface or swap the processing strategy.
 */
class BadProcessor final : private DataProcessor
{
public:
	explicit BadProcessor(int initialValue) noexcept
		: DataProcessor(initialValue)
	{
	}

	void ProcessMore() noexcept
	{
		Process();
	}
};

/*
 * Composition with a component. Embedding DataProcessor
 * as a member makes the dependency explicit. The component's
 * interface is accessed through a named member, and the outer
 * class controls exactly what it exposes.
 *
 * Why (cache): The component is still contiguous when stored
 * inline, but you are free to choose indirection (e.g.
 * DataProcessor* or unique_ptr<DataProcessor>) to keep
 * the outer class small when processing is not always needed.
 *
 * Why (flexibility): Only the methods you explicitly define
 * or delegate are visible. You can swap DataProcessor for
 * a different engine, add pre/post processing, or guard
 * access — all without affecting callers.
 */
class Processor final
{
private:
	DataProcessor processor;
	int extraData;

public:
	/*
	 * `inExtraData` is a name-colliding parameter for the member `extraData`,
	 * and both members arrive through the initializer list rather than by
	 * assignment in the body.
	 */
	explicit Processor(int initialValue, int inExtraData) noexcept
		: processor(initialValue)
		, extraData(inExtraData)
	{
	}

	void ProcessMore() noexcept
	{
		processor.Process();
	}

	[[nodiscard]] int GetExtraData() const noexcept
	{
		return extraData;
	}
};

// ========================================================================
// BASE CLASS: CodingStandardsBase
// Demonstrates base class conventions:
//   - Member ordering: static members first, then by visibility
//     (public > protected > private).
//   - explicit constructors for single-argument conversions.
//   - = default for trivial special member functions.
//   - Member initializer lists preferred over assignment.
//   - noexcept on non-throwing functions.
//   - constexpr for compile-time constants, consteval for CT-only
//     functions.
//   - static_assert for compile-time validation (struct sizes,
//     constant ranges, template constraints).
//   - [[nodiscard]] on getters and value-returning functions.
//   - override (without virtual) when overriding a virtual.
//   - final specifier on classes not intended for inheritance.
//   - No explicit inline keyword; multi-line functions in headers
//     only for templates and constexpr/consteval.
//   - In-class initialization only for static constexpr members;
//     regular members initialized via constructors.
// ========================================================================
class CodingStandardsBase
{
public:
	/*
	 * Use static constexpr for compile-time constant values.
	 * Constants use PascalCase with a descriptive prefix
	 * (e.g. MaxValue, ArraySize, DefaultVersion, MaxNameLength).
	 */
	static constexpr int MaxValue = 100;
	static constexpr int ArraySize = 64;

	/* Validate constant ranges at compile time */
	static_assert(MaxValue > 0, "MaxValue must be positive");

	static TextBuffer UseMoveCorrectly(TextBuffer&& source) noexcept;

	/* Use consteval (C++20) for functions that must evaluate at compile time */
	static consteval int Square(int x)
	{
		return x * x;
	}

	/*
	 * noexcept: the mark pays nothing to the function carrying it —
	 * unwind tables are emitted either way, and destructible locals
	 * keep their landing pad. The saving lands at call sites (a
	 * caller holding destructible locals skips the cleanup landing
	 * pad) and in containers, which move on reallocation only when
	 * the move constructor is noexcept.
	 *
	 * Required: move construction, move assignment, swap, and the
	 * operators containers rely on. Omit on anything that may throw
	 * transitively — user-supplied callables, std::thread
	 * construction, anything throwing for non-allocation reasons —
	 * where a broken contract is std::terminate instead of a
	 * catchable exception.
	 *
	 * Allocation is not a throw source in this engine: the global
	 * funnel aborts on exhaustion instead of throwing bad_alloc, so
	 * TextBuffer's allocating constructors are noexcept too, and
	 * move construction is noexcept for the container reason above.
	 *
	 * Assert() and FatalAssert() live in Core/Debug.h and are ordinary
	 * functions, not macros — the engine prefers a function call wherever one
	 * can be substituted, and reserves SCREAMING_SNAKE_CASE for the macros that
	 * genuinely need one.
	 *
	 * Assert() requires pointer validation before dereference
	 * (see ProcessWithAssertion in .cpp). The engine is exception-
	 * free — no try/catch/throw is used anywhere.
	 */
	static void ProcessNoExcept() noexcept
	{
		Assert(true);
	}

	/*
	 * out-prefix parameter: Prefix write-only reference
	 * parameters with `out` to distinguish them from inputs.
	 */
	static bool TryParse(const char* text, int& outResult) noexcept;

	/*
	 * inOut-prefix parameter: Prefix read-write reference
	 * parameters with `inOut` to signal modification intent.
	 */
	static void ClampToRange(int& inOutValue, int min, int max) noexcept;

	CodingStandardsBase() noexcept;
	virtual ~CodingStandardsBase() = default;

	InlinedData Compute() noexcept;
	InlinedData Create() noexcept;
	InlinedData CreateWithMove() noexcept;

	/*
	 * Single-line Statements: Avoid unnecessary braces for
	 * single-line continue or return statements to improve
	 * readability.
	 */
	int EvaluateFlag(bool flag) noexcept
	{
		if (flag)
			return 42;

		return 0;
	}

	/*
	 * Brace Style: Allman. The line always breaks before the opening brace,
	 * for functions, classes, namespaces and control statements alike:
	 *
	 *     void FunctionName(args)
	 *     {
	 *         if (condition)
	 *         {
	 *             DoWork();
	 *         }
	 *     }
	 *
	 * Allman is not K&R, which attaches the brace (`void FunctionName(args) {`),
	 * and not BSD/KNF, which breaks only for functions while keeping
	 * `if (condition) {` and `namespace x {` attached. This codebase breaks
	 * for control statements and namespaces too, which makes it Allman.
	 *
	 * There are no exemptions. An empty body still puts each brace on its own
	 * line — this is required, not merely permitted:
	 *
	 *     void FunctionName() noexcept
	 *     {
	 *     }
	 *
	 *     struct EmptyType
	 *     {
	 *     };
	 *
	 * Two clang-format options have to agree to enforce this, which is the usual
	 * source of confusion when the rule seems not to take effect:
	 *   - BraceWrapping/SplitEmpty{Function,Record,Namespace}: true
	 *   - AllowShortFunctionsOnASingleLine: None
	 * Leaving the second one on `Empty` silently collapses `void Foo() {}` back
	 * onto one line no matter what SplitEmptyFunction says.
	 */
	virtual void ProcessBraced() noexcept
	{
		int value = 0;
		if (value > 0)
		{
			value++;
		}
	}

	/*
	 * Readability whitespace rules (applied throughout both .h and .cpp):
	 *   - Place an empty line before return statements, unless the
	 *     return is the only statement within its scope.
	 *   - Place an empty line after close brackets }.
	 *   - Place an empty line between member variables and methods.
	 */

protected:
	static void LogValidationError(const char* message) noexcept;
	[[nodiscard]] static bool ValidateLength(size_t length, size_t maxLength) noexcept;
};

// ========================================================================
// HEADER MINIMALITY: HeaderBodyExamples
// Declare in the header, define in the source. A body in a header is a
// gift to every includer: free to inline, and free to hide the API. A
// body in the source is visible only to its own translation unit unless
// link-time optimization runs, and this build enables none - Release is
// -O3 with no -flto. One call is the accepted price of a header that
// reads as an API instead of as an implementation.
//
// Exceptions are technical, never stylistic:
//   - templates and members of class templates: the definition has to
//     reach the instantiation site;
//   - constexpr/consteval a caller evaluates at compile time: a call
//     cannot produce a compile-time value;
//   - a friend operator defined in-class when ADL is the reason;
//   - data members and static constexpr values: layout and constant
//     expressions are part of what the header must expose.
// ========================================================================
class HeaderBodyExamples final
{
public:
	// GOOD: data belongs in the header. Object layout is API, and a
	// constexpr value has to be visible to be used at compile time.
	static constexpr int Version = 1;

	// GOOD: a static function, declared only. The body is in the source.
	[[nodiscard]] static int ComputeVersion() noexcept;

	// GOOD: constexpr - the exception, not the convenience. Callers need
	// this value in a constant expression, so no source file can supply it.
	[[nodiscard]] static constexpr int GetDefaultVersion() noexcept
	{
		return Version;
	}

	// GOOD: a member of a template. The instantiation site needs the
	// definition, so it stays here and is written out below.
	template <class T>
	[[nodiscard]] T Wrap(T value) const noexcept;

	/* BAD EXAMPLE: a plain accessor with its body in the header.
	 * Not a template, not constexpr, no ADL reason - so the body is here
	 * only to cost every includer a call site's worth of reading and to
	 * push the rest of the class's API further down the page. It belongs
	 * in CodingStandards.cpp; the call it costs is the price of the rule,
	 * and -flto is how that price is bought back, not another exception. */
	[[nodiscard]] int GetBadVersion() const noexcept
	{
		return Version;
	}
};

template <class T>
T HeaderBodyExamples::Wrap(T value) const noexcept
{
	return value;
}

// ========================================================================
// CONCRETE CLASS: CodingStandards
// Extends CodingStandardsBase and implements ICodingStandards.
// Demonstrates concrete-class conventions:
//   - final specifier on classes not intended for inheritance.
//   - public / private access specifiers explicitly declared.
//   - static constexpr members initialized in-class; regular
//     members initialized via constructor member initializer list.
//   - explicit constructor avoided for default/empty constructors
//     (use explicit only for single-argument constructors).
//   - [[nodiscard]] on all getter functions.
//   - override (without virtual) when overriding a virtual function.
//   - Has-a relationship via private member (composition).
//   - Pointer parameters validated before dereference.
// ========================================================================
class CodingStandards final : public CodingStandardsBase, public ICodingStandards
{
public:
	static constexpr int DefaultVersion = 1;
	static constexpr size_t MaxNameLength = 128;

	/* Validate constant ranges at compile time */
	static_assert(DefaultVersion > 0, "DefaultVersion must be positive");
	static_assert(MaxNameLength > 0, "MaxNameLength must be positive");

private:
	// Has-a relationship: CodingStandards owns CodingStandardsData
	CodingStandardsData data;

public:
	CodingStandards() noexcept;
	~CodingStandards() override;

	// ICodingStandards implementation — override without virtual
	void Validate() const noexcept override;
	void Initialize() noexcept override;
	[[nodiscard]] bool IsValid() const noexcept override;

	// Public methods
	void ProcessBraced() noexcept override;
	void SetData(const CodingStandardsData& newData) noexcept;
	[[nodiscard]] const CodingStandardsData& GetData() const noexcept;
	[[nodiscard]] int GetVersion() const noexcept;

	// Convention demonstration methods (bodies in .cpp)
	/*
	 * Prefer passing by reference over raw pointers. When a pointer
	 * is required, always validate it before dereference.
	 */
	void ProcessWithAssertion(const int* ptr) noexcept;
	void ProcessWithRangeFor(std::vector<int>& values) noexcept;
	[[nodiscard]] int ComputeWithValidation() noexcept;
	void ProcessWithStackBuffer() noexcept;

	/*
	 * Error and warning logging: Always output a descriptive log
	 * message in error or warning conditions before returning,
	 * asserting, or taking corrective action. This provides essential
	 * diagnostic information for debugging and post-mortem analysis.
	 * See .cpp for the comprehensive rule explanation.
	 */
	void ProcessWithErrorLogging() noexcept;
};
} // namespace examples
} // namespace hbe
