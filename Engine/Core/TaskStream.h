// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>

#include "Container/Array.h"
#include "Container/BoundedPriorityQueue.h"
#include "Container/Deque.h"
#include "Core/CPUBudget.h"
#include "Core/MainThreadTaskQueue.h"
#include "Core/StreamDrainPolicy.h"
#include "HSTL/HVector.h"
#include "Memory/MultiPoolAllocator.h"
#include "String/StaticString.h"
#include "Task.h"
#include "TaskStreamIndex.h"
#include "WorkItem.h"


namespace hbe
{
class TaskProvider;

class TaskStream;
class TaskSystem;

/// API reference: docs/Core/TaskStream/index.html
class TaskStream final
{
private:
	template <typename T>
	using TVector = hbe::HVector<T>;
	using TIndex = Task::TIndex;
	using TStreamIndex = hbe::TStreamIndex;
	using TThreadID = std::thread::id;
	using TWorkItems = TVector<WorkItem>;

private:
	static constexpr TIndex MaxProvidersPerLane = 8;

	struct LaneProviders final // hb-standards:ignore
	{
		std::array<TaskProvider*, static_cast<size_t>(MaxProvidersPerLane)> items;
		TIndex count;
	};

	std::array<LaneProviders, 2> laneProviders;

	StaticString name;
	std::atomic<TThreadID> threadID;
	TStreamIndex streamIndex;

	std::uint64_t loopCount;

	MultiPoolAllocator allocator;

	TaskSystem* taskSystem;

	HVector<WorkItem> readdingFifo;
	HVector<WorkItem> readdingPriority;
	CPUBudget budget;

	mutable std::mutex queueLock;
	std::condition_variable cv;

	std::thread thread;

	Deque<WorkItem> fifoQueue;
	BoundedPriorityQueue<WorkItem> priorityQueue;

	StreamDrainPolicy drainPolicy;

	std::atomic<bool> windowAdvanceRequested;

	std::atomic<bool> closeRequested;
	std::atomic<bool> isClosed;

	std::atomic<std::uint64_t> drivenPassCount;

	MainThreadTaskQueue postedTasks;

	bool isPumping;
	bool nestedPumpAllowed;

	bool isDrainingForShutdown;

	std::atomic<std::size_t> abandonedWorkNoticeCount;
	std::atomic<std::size_t> agedOutWorkCount;

	bool drivenByShutdownPump;

	std::chrono::milliseconds shutdownDrainDeadline;

	std::atomic<unsigned> generalQueueRefusals;
	std::atomic<unsigned> laneWorkRefusals;
	std::atomic<unsigned> providerAsksWhileSpent;

public:
	TaskStream();
	explicit TaskStream(StaticString name, TStreamIndex streamIndex);
	~TaskStream() = default;

	void EnqueueFifo(const WorkItem& task) noexcept;
	void EnqueuePriority(const WorkItem& task) noexcept;

	void ConfigureRate(uint32_t fifoWeight, uint32_t priorityWeight) noexcept;
	void SetMaxAge(std::chrono::nanoseconds maxAge) noexcept;
	void WakeUp() noexcept;

	void ConfigureBudget(std::chrono::duration<double> allowance) noexcept;
	void RequestBudget(std::chrono::duration<double> allowance) noexcept;
	void RequestWindowAdvance() noexcept;

	void Join() noexcept;
	void Start(TaskSystem& taskSys);
	void RequestClose() noexcept;
	void SetNestedPumpAllowed(bool allowed) noexcept;
	void DispatchPostedTasks(MainThreadTaskQueue::TTaskFunc taskFunc, void* userData, uint8_t priority = 128) noexcept;
	void CloseDrivenStream() noexcept;
	void SetDrivenByShutdownPump() noexcept;
	void WaitForWork(std::chrono::milliseconds patience) noexcept;
	void RunLoop() noexcept;

	[[nodiscard]] StaticString GetName() const noexcept;
	[[nodiscard]] TThreadID GetThreadID() const noexcept;
	[[nodiscard]] std::thread& GetThread() noexcept;
	[[nodiscard]] const std::thread& GetThread() const noexcept;
	[[nodiscard]] TStreamIndex GetStreamIndex() const noexcept;
	[[nodiscard]] std::uint64_t GetLoopCount() const noexcept;
	[[nodiscard]] bool AttachProvider(TaskProvider& provider, StreamDrainPolicy::ELane lane) noexcept;
	[[nodiscard]] bool DetachProvider(TaskProvider& provider, StreamDrainPolicy::ELane lane) noexcept;
	[[nodiscard]] bool IsProviderAttached(const TaskProvider& provider, StreamDrainPolicy::ELane lane) noexcept;
	[[nodiscard]] bool Update();
	[[nodiscard]] bool IsCloseRequested() const noexcept;
	[[nodiscard]] bool IsClosed() const noexcept;
	[[nodiscard]] std::uint64_t DrainForShutdown() noexcept;
	[[nodiscard]] std::size_t AbandonHeldWork() noexcept;
	[[nodiscard]] bool HasPostedTasks() const noexcept;
	[[nodiscard]] std::chrono::nanoseconds GetMaxAge() const noexcept;
	[[nodiscard]] uint32_t GetFifoWeight() const noexcept;
	[[nodiscard]] uint32_t GetPriorityWeight() const noexcept;
	[[nodiscard]] bool MayTakeNewWork() const noexcept;
	[[nodiscard]] std::chrono::nanoseconds GetAccumulatedCPUTime() const noexcept;
	[[nodiscard]] std::size_t CountPendingItems() const noexcept;
	[[nodiscard]] std::uint64_t GetDrivenPassCount() const noexcept;
	[[nodiscard]] bool IsDrivenByShutdownPump() const noexcept;
	[[nodiscard]] std::size_t GetAgedOutWorkCount() const noexcept;
	[[nodiscard]] std::size_t GetAbandonedWorkNoticeCount() const noexcept;
	[[nodiscard]] unsigned GetLaneWorkRefusalCount() const noexcept;
	[[nodiscard]] unsigned GetProviderAskWhileSpentCount() const noexcept;
	[[nodiscard]] unsigned GetGeneralQueueRefusalCount() const noexcept;

private:
	void FireAbandonedNotice(const WorkItem& item) const;

	[[nodiscard]] std::optional<WorkItem> DrainProvidersLocked(StreamDrainPolicy::ELane lane) noexcept;

	void Dequeue(std::optional<WorkItem>& outTask);
	void ReportReleasedTask(const WorkItem& task) const noexcept;
	void ReportAgedOutWorkItem(const WorkItem& item, std::chrono::nanoseconds age) const noexcept;
	void ReportGeneralQueueRefusal() noexcept;

	friend class TaskSystemTest;
};
} // namespace hbe
