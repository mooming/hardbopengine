// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "TestCollection.h"


namespace hbe
{
/// API reference: docs/Test/ETestletResult/index.html
enum class ETestletResult : unsigned char
{
	Passed,
	Failed,
	Crashed,
	TimedOut,
	SpawnFailed
};

/// API reference: docs/Test/TestEnv/index.html
class TestEnv final
{
private:
	using TCPtr = std::unique_ptr<TestCollection>;

	std::vector<TCPtr> tests;
	std::vector<std::string> collectionDescriptions;
	std::vector<std::size_t> collectionOffsets;
	std::vector<std::string> testletLabels;
	std::vector<bool> testletSole;
	std::vector<EExpectedOutcome> testletExpected;
	std::vector<std::uint32_t> testletTimeoutMs;
	std::vector<signed char> testletResults;
	std::vector<std::size_t> collectionPassedCounts;
	std::vector<std::size_t> selectedTestlets;
	std::vector<std::string> invalidTests;
	std::vector<std::string> failedTests;
	std::vector<std::string> warningMessages;
	std::vector<std::string> errorMessages;

	std::size_t executedTestletCount{0};
	std::vector<unsigned int> testletRunCounts;

	unsigned int testedCount;
	unsigned int passCount;

	bool suiteDrivenByShutdownPump{false};

public:
	[[nodiscard]] static TestEnv& GetEnv();

	TestEnv() noexcept
		: testedCount(0)
		, passCount(0)
	{
	}

	template <typename T, typename... Types>
	void AddTestCollection(std::string_view description, Types&&... args)
	{
		tests.push_back(std::make_unique<T>(std::forward<Types>(args)...));
		collectionDescriptions.emplace_back(description);
	}

	void PrepareTestlets();

	bool SelectTestlets(std::vector<std::size_t> indices);
	void SelectCollections(const std::vector<std::size_t>& collectionIndices);

	[[nodiscard]] std::size_t GetTestletCount() const noexcept
	{
		return testletLabels.size();
	}

	[[nodiscard]] std::size_t GetSelectedTestletCount() const noexcept
	{
		return selectedTestlets.empty() ? testletLabels.size() : selectedTestlets.size();
	}

	[[nodiscard]] std::vector<std::size_t> GetSelectedTestletIndices() const;

	[[nodiscard]] std::size_t GetExecutedTestletCount() const noexcept
	{
		return executedTestletCount;
	}

	[[nodiscard]] const char* GetTestletLabel(std::size_t testletIndex) const;

	[[nodiscard]] bool IsTestletSole(std::size_t testletIndex) const noexcept
	{
		return testletIndex < testletSole.size() && testletSole[testletIndex];
	}

	[[nodiscard]] EExpectedOutcome GetTestletExpectedOutcome(std::size_t testletIndex) const noexcept
	{
		return testletIndex < testletExpected.size() ? testletExpected[testletIndex] : EExpectedOutcome::Success;
	}

	[[nodiscard]] std::uint32_t GetTestletTimeoutMilliSecs(std::size_t testletIndex) const noexcept
	{
		return testletIndex < testletTimeoutMs.size() ? testletTimeoutMs[testletIndex] : 0;
	}

	[[nodiscard]] int GetTestletResult(std::size_t testletIndex) const noexcept
	{
		return testletIndex < testletResults.size() ? testletResults[testletIndex] : -1;
	}

	void NoteChildResult(std::size_t testletIndex, ETestletResult result);

	void RunTestlet(std::size_t testletIndex);

	void Finalize();

	[[nodiscard]] std::size_t GetGlobalAllocationBytes() const noexcept;
	[[nodiscard]] std::uint64_t GetGlobalAllocationCount() const noexcept;
	[[nodiscard]] std::size_t GetTestletCountWithGlobalAllocations() const noexcept;

	[[nodiscard]] unsigned int GetPassCount() const noexcept
	{
		return passCount;
	}

	[[nodiscard]] unsigned int GetCollectionCount() const noexcept
	{
		return static_cast<unsigned int>(tests.size());
	}

	[[nodiscard]] const TestCollection& GetCollection(std::size_t index) const noexcept
	{
		return *tests[index];
	}

	[[nodiscard]] std::string_view GetCollectionDescription(std::size_t index) const noexcept
	{
		return collectionDescriptions[index];
	}

	[[nodiscard]] unsigned int GetFailureCount() const noexcept
	{
		return static_cast<unsigned int>(failedTests.size() + invalidTests.size()) +
			   (suiteDrivenByShutdownPump ? 1u : 0u);
	}

	void NoteTestletRepeated(std::size_t testletIndex)
	{
		failedTests.push_back("testlet index " + std::to_string(testletIndex) + " ran more than once");
	}

	void NoteSuiteDrivenByShutdownPump() noexcept
	{
		suiteDrivenByShutdownPump = true;
	}

private:
	void FinalizeCollection(TestCollection& testCollection);
	[[nodiscard]] std::size_t CollectionIndexFor(std::size_t testletIndex) const noexcept;
	void Report();
};
} // namespace hbe
