// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "TestEnv.h"

#include <cstdint>
#include <iostream>
#include <sstream>

#include "Core/Debug.h"
#include "Core/Exception.h"
#include "Log/Logger.h"
#include "TestCollection.h"


namespace hbe
{
TestEnv& TestEnv::GetEnv()
{
	static TestEnv instance;

	return instance;
}

bool TestEnv::SelectTestlets(std::vector<std::size_t> indices)
{
	for (const auto index : indices)
	{
		if (index >= testletLabels.size())
		{
			std::cerr << "TestEnv: testlet index " << index << " is past the " << testletLabels.size()
					  << " testlets the suite registered, so the selection is refused" << std::endl;

			return false;
		}
	}

	selectedTestlets = std::move(indices);

	return true;
}

void TestEnv::SelectCollections(const std::vector<std::size_t>& collectionIndices)
{
	std::vector<std::size_t> indices;

	for (const auto collectionIndex : collectionIndices)
	{
		const std::size_t begin = collectionIndex == 0 ? 0 : collectionOffsets[collectionIndex - 1];
		const std::size_t end = collectionOffsets[collectionIndex];

		for (std::size_t index = begin; index < end; ++index)
		{
			indices.push_back(index);
		}
	}

	(void) SelectTestlets(std::move(indices));
}

std::vector<std::size_t> TestEnv::GetSelectedTestletIndices() const
{
	if (!selectedTestlets.empty())
	{
		return selectedTestlets;
	}

	std::vector<std::size_t> all(testletLabels.size());
	for (std::size_t index = 0; index < all.size(); ++index)
	{
		all[index] = index;
	}

	return all;
}

void TestEnv::PrepareTestlets()
{
	collectionOffsets.clear();
	testletLabels.clear();
	executedTestletCount = 0;

	std::size_t runningTotal = 0;

	for (auto& test : tests)
	{
		Assert(test != nullptr);

		test->PrepareTests();

		for (std::size_t testIndex = 0; testIndex < test->GetTestCount(); ++testIndex)
		{
			std::stringstream label;
			label << test->GetName() << " TC" << testIndex << '.' << test->GetTestName(testIndex);
			testletLabels.push_back(label.str());
			testletSole.push_back(test->IsTestSole(testIndex));
			testletExpected.push_back(test->GetTestExpectedOutcome(testIndex));
			testletTimeoutMs.push_back(test->GetTestTimeoutMilliSecs(testIndex));
		}

		runningTotal += test->GetTestCount();
		collectionOffsets.push_back(runningTotal);
	}

	testletRunCounts.assign(testletLabels.size(), 0);
	testletResults.assign(testletLabels.size(), -1);
	collectionPassedCounts.assign(tests.size(), 0);
}

const char* TestEnv::GetTestletLabel(const std::size_t testletIndex) const
{
	if (testletIndex >= testletLabels.size())
	{
		return "";
	}

	return testletLabels[testletIndex].c_str();
}

void TestEnv::RunTestlet(const std::size_t testletIndex)
{
	if (testletIndex >= testletLabels.size())
	{
		std::cerr << "Error: testlet index " << testletIndex << " is past the " << testletLabels.size()
				  << " testlets the suite registered, so the run cannot be scheduled as far as it is reaching."
				  << std::endl;

		return;
	}

	std::size_t collectionIndex = 0;
	while (testletIndex >= collectionOffsets[collectionIndex])
	{
		++collectionIndex;
	}

	const std::size_t firstTestletOfCollection = collectionIndex == 0 ? 0 : collectionOffsets[collectionIndex - 1];
	auto& testCollection = *tests[collectionIndex];

	if (++testletRunCounts[testletIndex] > 1)
	{
		NoteTestletRepeated(testletIndex);
	}

	const bool passed = testCollection.RunTestAt(testletIndex - firstTestletOfCollection);
	testletResults[testletIndex] = passed ? 1 : 0;
	++executedTestletCount;

	if (testletIndex + 1 == collectionOffsets[collectionIndex])
	{
		FinalizeCollection(testCollection);
	}
}

std::size_t TestEnv::CollectionIndexFor(const std::size_t testletIndex) const noexcept
{
	std::size_t collectionIndex = 0;
	while (collectionIndex + 1 < collectionOffsets.size() && testletIndex >= collectionOffsets[collectionIndex])
	{
		++collectionIndex;
	}

	return collectionIndex;
}

void TestEnv::NoteChildResult(const std::size_t testletIndex, const ETestletResult result)
{
	if (testletIndex >= testletLabels.size())
	{
		std::cerr << "TestEnv: testlet index " << testletIndex << " is past the " << testletLabels.size()
				  << " testlets the suite registered, so the child result is refused" << std::endl;

		return;
	}

	++executedTestletCount;

	switch (result)
	{
		case ETestletResult::Passed:
		{
			const std::size_t collectionIndex = CollectionIndexFor(testletIndex);
			const std::size_t firstTestletOfCollection =
					collectionIndex == 0 ? 0 : collectionOffsets[collectionIndex - 1];

			++collectionPassedCounts[collectionIndex];

			if (collectionPassedCounts[collectionIndex] == collectionOffsets[collectionIndex] - firstTestletOfCollection)
			{
				++passCount;
			}

			break;
		}
		case ETestletResult::Failed:
			failedTests.push_back(std::string(GetTestletLabel(testletIndex)) + " failed in its child process");
			break;
		case ETestletResult::Crashed:
			failedTests.push_back(std::string(GetTestletLabel(testletIndex)) + " crashed");
			break;
		case ETestletResult::TimedOut:
			failedTests.push_back(std::string(GetTestletLabel(testletIndex)) + " timed out and was killed");
			break;
		case ETestletResult::SpawnFailed:
			failedTests.push_back(std::string(GetTestletLabel(testletIndex)) + " could not spawn a child process");
			break;
	}
}

void TestEnv::FinalizeCollection(TestCollection& testCollection)
{
	testCollection.Complete();

	if (!testCollection.IsDone())
	{
		invalidTests.push_back(testCollection.GetName());
	}
	else
	{
		using namespace std;
		std::stringstream ss;

		++testedCount;

		if (testCollection.IsSuccess())
		{
			++passCount;

			auto& warnMessages = testCollection.GetWarningMessages();
			for (auto& msg : warnMessages)
			{
				ss << '[' << testCollection.GetName() << "] " << msg;
				warningMessages.push_back(ss.str());
				ss.str("");
			}
		}
		else
		{
			ss << testCollection.GetName() << " : [FAIL]";
			failedTests.push_back(ss.str());
			ss.str("");

			auto& warnMessages = testCollection.GetWarningMessages();
			for (auto& msg : warnMessages)
			{
				ss << '[' << testCollection.GetName() << "]" << msg;
				warningMessages.push_back(ss.str());
				ss.str("");
			}

			auto& errMessages = testCollection.GetErrorMessages();
			for (auto& msg : errMessages)
			{
				ss << '[' << testCollection.GetName() << "]" << msg;
				errorMessages.push_back(ss.str());
				ss.str("");
			}
		}
	}
}

void TestEnv::Finalize()
{
	Report();
}

std::size_t TestEnv::GetGlobalAllocationBytes() const noexcept
{
	std::size_t total = 0;

	for (const auto& testCollection : tests)
	{
		total += testCollection->GetGlobalAllocationBytes();
	}

	return total;
}

std::uint64_t TestEnv::GetGlobalAllocationCount() const noexcept
{
	std::uint64_t total = 0;

	for (const auto& testCollection : tests)
	{
		total += testCollection->GetGlobalAllocationCount();
	}

	return total;
}

std::size_t TestEnv::GetTestletCountWithGlobalAllocations() const noexcept
{
	std::size_t total = 0;

	for (const auto& testCollection : tests)
	{
		total += testCollection->GetTestletCountWithGlobalAllocations();
	}

	return total;
}

void TestEnv::Report()
{
	using namespace std;
	auto log = Logger::Get("TestEnv");

	log.Out([this](auto& ls)
	{
		ls << hendl;
		ls << "##### TEST COMPLETED #####" << hendl;
		ls << "# Total Count = " << tests.size() << hendl;
		ls << "# Test Done = " << testedCount << hendl;
		ls << "# Invalid Test = " << invalidTests.size() << hendl;
		ls << "# Pass = " << passCount << hendl;
		ls << "# Fail = " << failedTests.size() << hendl;
		ls << "# Global heap over testlet bodies = " << GetGlobalAllocationCount() << " cumulative requests, "
		   << GetGlobalAllocationBytes() << " cumulative bytes requested, over "
		   << GetTestletCountWithGlobalAllocations() << " of " << GetExecutedTestletCount() << " testlets" << hendl;
		ls << "##### TEST Report Done #####" << hendl;
	});

	if (!invalidTests.empty())
	{
		log.OutError("= Invalid Tests =============================");

		for (auto& item : invalidTests)
		{
			log.OutError([&item](auto& ls) { ls << item; });
		}

		log.OutError("=============================================");
	}

	if (!failedTests.empty())
	{
		log.OutError("= Failed Tests ==============================");

		int index = 1;
		for (auto& item : failedTests)
		{
			log.OutError([index, &item](auto& ls) { ls << index << ": " << item; });

			++index;
		}

		log.OutError("=============================================\n");
	}

	if (!errorMessages.empty())
	{
		log.OutError("= Errors ====================================");

		for (auto& item : errorMessages)
		{
			log.OutError([&item](auto& ls) { ls << item; });
		}

		log.OutError("=============================================\n");
	}

	if (!warningMessages.empty())
	{
		log.OutWarning("= Warnings ==================================");

		for (auto& item : warningMessages)
		{
			log.OutWarning([&item](auto& ls) { ls << item; });
		}

		log.OutWarning("=============================================\n");
	}

	auto& logger = Logger::Get();
	logger.Flush();
}
} // namespace hbe
