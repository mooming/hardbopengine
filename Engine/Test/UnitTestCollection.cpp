// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#ifdef TEST_ENABLED

#include <chrono>
#include <cstdlib>
#include <thread>
#include <vector>

#include "UnitTestCollection.h"

#include "Container/Array.h"
#include "Container/AtomicFixedRingMPMC.h"
#include "Container/AtomicFixedRingMPSC.h"
#include "Container/AtomicStackView.h"
#include "Container/BoundedPriorityQueue.h"
#include "Container/Deque.h"
#include "Container/FixedRingBuffer.h"
#include "Container/FixedRingMPMC.h"
#include "Container/FixedRingMPSC.h"
#include "Container/HInlineFunction.h"
#include "Container/HashMap.h"
#include "Container/LinkedList.h"
#include "Container/Map.h"
#include "Container/Queue.h"
#include "Container/RingBuffer.h"
#include "Container/Vector.h"
#include "Core/Batch.h"
#include "Core/CPUBudget.h"
#include "Core/ComponentSystem.h"
#include "Core/Debug.h"
#include "Core/ResultPacket.h"
#include "Core/StreamDrainPolicy.h"
#include "Core/TaskProvider.h"
#include "Core/TaskRegistry.h"
#include "Core/TaskStream.h"
#include "Core/TaskSystem.h"
#include "Core/Time.h"
#include "Engine/Engine.h"
#include "HSTL/HUnorderedMap.h"
#include "Math/AABB.h"
#include "Math/ImportanceResampling.h"
#include "Math/MathUtil.h"
#include "Math/Matrix3x3.h"
#include "Math/MonteCarloIntegrator.h"
#include "Math/PerlinNoise.h"
#include "Math/Quaternion.h"
#include "Math/RigidTransform.h"
#include "Math/StratifiedSampling.h"
#include "Math/Transform.h"
#include "Math/UniformTransform.h"
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include "Memory/DefaultAllocator.h"
#include "Memory/InlineMonotonicAllocator.h"
#include "Memory/InlinePoolAllocator.h"
#include "Memory/MemoryManager.h"
#include "Memory/MonotonicAllocator.h"
#include "Memory/MultiPoolAllocator.h"
#include "Memory/Optional.h"
#include "Memory/PoolAllocator.h"
#include "Memory/StackAllocator.h"
#include "Memory/SystemAllocator.h"
#include "Memory/ThreadSafeMultiPoolAllocator.h"
#include "OSAL/Atomic128.h"
#include "OSAL/OSConsole.h"
#include "OSAL/OSDebug.h"
#include "OSAL/OSInputOutput.h"
#include "OSAL/OSNetwork.h"
#include "OSAL/OSProcess.h"
#include "OSAL/OSThread.h"
#include "OSAL/Window.h"
#include "Renderer/RHICapabilities.h"
#include "RendererTest.h"
#include "Resource/Buffer.h"
#include "Resource/BufferInputStream.h"
#include "Resource/BufferOutputStream.h"
#include "Resource/VirtualFile.h"
#include "Resource/VirtualTextFile.h"
#include "RingBufferPerf.h"
#include "String/InlineStringBuilder.h"
#include "String/StaticString.h"
#include "String/StringBuilder.h"
#include "String/StringUtil.h"
#include "TestEnv.h"

namespace hbe::Test
{
namespace
{
std::vector<std::size_t> testletIndices;

std::size_t RunTestletTask(void* userData, std::size_t, std::size_t);
std::size_t ReportAndShutDownTask(void*, std::size_t, std::size_t);

void PostSuiteTask(const std::size_t position)
{
	auto& testEnv = TestEnv::GetEnv();
	auto& taskSystem = Engine::Get().GetTaskSystem();

	const bool isLast = position >= testletIndices.size();
	const auto testletIndex = isLast ? 0 : testletIndices[position];
	const char* label = isLast ? "Suite Report" : testEnv.GetTestletLabel(testletIndex);
	auto* taskFunc = isLast ? &ReportAndShutDownTask : &RunTestletTask;
	void* userData = isLast ? nullptr : static_cast<void*>(&testletIndices[position]);

	const auto taskID = taskSystem.CreateTask(label, taskFunc, userData);

	auto* task = taskSystem.FindTask(taskID);
	FatalAssert(task != nullptr, "Suite step ", label,
				" could not be created as a task, so the suite cannot be driven to its registered end");
	if (task == nullptr)
	{
		return;
	}

	taskSystem.EnqueueTask(TaskSystem::GetBaseTaskStreamIndex(), *task);
}

std::size_t RunTestletTask(void* userData, std::size_t, std::size_t)
{
	auto& testEnv = TestEnv::GetEnv();

	if (Engine::Get().GetTaskSystem().GetStream(TaskSystem::GetBaseTaskStreamIndex()).IsDrivenByShutdownPump())
	{
		testEnv.NoteSuiteDrivenByShutdownPump();
	}

	const auto* slot = static_cast<const std::size_t*>(userData);
	const auto position = static_cast<std::size_t>(slot - testletIndices.data());
	const auto testletIndex = *slot;
	{
		MultiPoolAllocator allocator("Testlet");
		AllocatorScope scope(allocator);

		testEnv.RunTestlet(testletIndex);
	}

	PostSuiteTask(position + 1);

	return 1;
}

std::size_t ReportAndShutDownTask(void*, std::size_t, std::size_t)
{
	TestEnv::GetEnv().Finalize();

	Engine::Get().ShutDown();

	return 1;
}
} // namespace

void RegisterSuite()
{
	auto& testEnv = TestEnv::GetEnv();

	testEnv.AddTestCollection<SystemAllocatorTest>("System allocator round trips and alignment");
	testEnv.AddTestCollection<BaseAllocatorTest>("The allocator funnel's base path");
	testEnv.AddTestCollection<InlinePoolAllocatorTest>(
			"Inline pool allocator blocks and fallback to the memory manager");
	testEnv.AddTestCollection<InlineMonotonicAllocatorTest>("Inline monotonic allocator bump allocation");
	testEnv.AddTestCollection<StackAllocatorTest>("Stack allocator LIFO discipline");
	testEnv.AddTestCollection<PoolAllocatorTest>("Fixed-size pool allocate and free cycles");
	testEnv.AddTestCollection<MonotonicAllocatorTest>("Monotonic allocator bump-only allocation");
	testEnv.AddTestCollection<MultiPoolAllocatorTest>("Multi-pool size-class routing");
	testEnv.AddTestCollection<ThreadSafeMultiPoolAllocatorTest>("Thread-safe multi-pool concurrent allocation");
	testEnv.AddTestCollection<GlobalAllocationTest>("Global allocation counting and tracking");
	testEnv.AddTestCollection<OSDebugTest>("OS debug helpers and diagnostics output");
	testEnv.AddTestCollection<Atomic128Test>("128-bit atomic load and compare-exchange");
	testEnv.AddTestCollection<OSInputOutputTest>("File open, read, write and mapping round trips");
	testEnv.AddTestCollection<OSNetworkTest>("Socket TCP and UDP round trips on the loopback");
	testEnv.AddTestCollection<VirtualFileTest>("Chunked virtual file with the ladder, LRU and refresh");
	testEnv.AddTestCollection<VirtualTextFileTest>("Lazy line index over a virtual file");
	testEnv.AddTestCollection<OSProcessTest>("Process spawn, wait, kill and self-spawn probe");
	testEnv.AddTestCollection<OSConsoleTest>("Terminal control and the windowed console demo");
	testEnv.AddTestCollection<OSThreadTest>("Thread lifecycle, sleep and timing helpers");
	testEnv.AddTestCollection<TimeTest>("Time source and duration utilities");
	testEnv.AddTestCollection<pipeline::BatchTest>("Pipeline batch construction and execution");
	testEnv.AddTestCollection<CPUBudgetTest>("CPU budget configuration and enforcement");
	testEnv.AddTestCollection<TaskProviderTest>("Task provider interface and dispatch");
	testEnv.AddTestCollection<TaskRegistryTest>("Task registry record lifecycle");
	testEnv.AddTestCollection<ResultPacketTest>("Result packet plumbing between tasks");
	testEnv.AddTestCollection<StreamDrainPolicyTest>("Stream drain policy decisions");
	testEnv.AddTestCollection<WindowTest>("Window creation and event polling");
	testEnv.AddTestCollection<OSMemoryTest>("Virtual memory allocation and page queries");
	testEnv.AddTestCollection<RendererTest>("Renderer creation and capability smoke checks");
	testEnv.AddTestCollection<BufferTest>("Byte buffer storage and access");
	testEnv.AddTestCollection<BufferInputStreamTest>("Buffer input stream reads");
	testEnv.AddTestCollection<BufferOutputStreamTest>("Buffer output stream writes");
	testEnv.AddTestCollection<HUnorderedMapTest>("Hash map wrapper over the standard container");
	testEnv.AddTestCollection<ArrayTest>("Fixed-size array container");
	testEnv.AddTestCollection<BoundedPriorityQueueTest>("Bounded priority queue ordering and capacity");
	testEnv.AddTestCollection<AtomicStackViewTest>("Atomic stack view push and pop");
	testEnv.AddTestCollection<AtomicFixedRingMPMCTest>("Lock-free MPMC atomic fixed ring");
	testEnv.AddTestCollection<AtomicFixedRingMPSCTest>("Lock-free MPSC atomic fixed ring");
	testEnv.AddTestCollection<RingBufferTest>("Ring buffer index arithmetic and wraparound");
	testEnv.AddTestCollection<FixedRingMPMCTest>("MPMC fixed ring buffer");
	testEnv.AddTestCollection<FixedRingMPSCTest>("MPSC fixed ring buffer");
	testEnv.AddTestCollection<RingBufferPerfTest>("Ring buffer performance smoke run");
	testEnv.AddTestCollection<LinkedListTest>("Intrusive linked list operations");
	testEnv.AddTestCollection<VectorTest>("Dynamic vector container");
	testEnv.AddTestCollection<MapTest>("Ordered map container");
	testEnv.AddTestCollection<HashMapTest>("Hash map container");
	testEnv.AddTestCollection<HInlineFunctionTest>("Inline-storage callable wrapper");
	testEnv.AddTestCollection<DequeTest>("Deque container");
	testEnv.AddTestCollection<QueueTest>("Queue container");
	testEnv.AddTestCollection<FixedRingBufferTest>("Fixed-capacity ring buffer");
	testEnv.AddTestCollection<OptionalTest>("Optional value wrapper");
	testEnv.AddTestCollection<StaticStringTest>("Interned static strings");
	testEnv.AddTestCollection<StringTest>("Engine string type");
	testEnv.AddTestCollection<InlineStringBuilderTest>("Inline string builder formatting");
	testEnv.AddTestCollection<StringBuilderTest>("String builder formatting");
	testEnv.AddTestCollection<StringUtilTest>("String utility functions");

	testEnv.AddTestCollection<MathUtilTest>("Math utility functions");
	testEnv.AddTestCollection<Vector2Test>("2D vector arithmetic");
	testEnv.AddTestCollection<Vector3Test>("3D vector arithmetic");
	testEnv.AddTestCollection<Vector4Test>("4D vector arithmetic");
	testEnv.AddTestCollection<MonteCarloIntegrationTest>("Monte Carlo integration estimators");
	testEnv.AddTestCollection<StratifiedSamplingTest>("Stratified sampling patterns");
	testEnv.AddTestCollection<ImportanceResamplingTest>("Importance resampling");

	testEnv.AddTestCollection<Matrix3x3Test>("3x3 matrix arithmetic");
	testEnv.AddTestCollection<QuaternionTest>("Quaternion arithmetic and rotation");
	testEnv.AddTestCollection<UniformTransformTest>("Uniform transform composition");
	testEnv.AddTestCollection<RigidTransformTest>("Rigid transform composition");
	testEnv.AddTestCollection<AABBTest>("Axis-aligned bounding box tests");
	testEnv.AddTestCollection<TransformTest>("Transform composition and application");
	testEnv.AddTestCollection<PerlinNoiseTest>("Perlin noise generation");

	testEnv.AddTestCollection<ComponentSystemTest>("Component system registry and lifecycle");
	testEnv.AddTestCollection<TaskStreamAffinityTest>("Task stream affinity routing");
	testEnv.AddTestCollection<TaskSystemTest>("Task system streams and scheduling");
	testEnv.AddTestCollection<RHICapabilitiesTest>("RHI capability queries");

	testEnv.AddTestCollection<RunnerFaultTest>("Crash and hang fault injection the runner must survive");

	testEnv.PrepareTestlets();
}

void RunnerFaultTest::Prepare()
{
	AddTest("Abort the child process", false, EExpectedOutcome::Crash, 0, [](TLogOut& ls)
	{
		ls << "This testlet aborts its child process on purpose; the runner records the crash." << std::endl;

		std::abort();
	});

	AddTest("Hang until the runner kills it", false, EExpectedOutcome::Timeout, 2000, [](TLogOut& ls)
	{
		ls << "This testlet hangs on purpose; the runner kills it at its deadline." << std::endl;

		while (true)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
	});
}

void RegisterPerfBenchmarkSuite()
{
	auto& testEnv = TestEnv::GetEnv();

	testEnv.AddTestCollection<RingBufferPerfBenchmarkTest>("Ring buffer throughput benchmark");

	testEnv.PrepareTestlets();
}

void ScheduleSuiteOnBaseStream()
{
	auto& testEnv = TestEnv::GetEnv();

	testletIndices = testEnv.GetSelectedTestletIndices();

	PostSuiteTask(0);
}
} // namespace hbe::Test

#endif // TEST_ENABLED
