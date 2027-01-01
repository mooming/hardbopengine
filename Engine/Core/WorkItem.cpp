// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "WorkItem.h"

#include "Log/Logger.h"
#include "TaskSystem.h"


namespace hbe
{
bool WorkItem::Run()
{
	if (func == nullptr)
	{
		current = end;

		auto logger = Logger::Get("WorkItem");
		logger.OutError([id = taskID](auto& ls)
		{
			ls << "Task record " << id.index << " generation " << id.generation << " offered a null runnable.";
		});

		return false;
	}

	auto delta = func(userData, current, end);
	current += delta;

	return HasFinished();
}

WorkItem::WorkItem(Task& task, TIndex start, TIndex end, uint8_t priority) noexcept
	: priority(priority)
	, taskID(task.GetID())
	, func(task.GetRunnable())
	, userData(task.GetUserData())
	, start(start)
	, end(end)
	, current(start)
	, abandonedNotice(task.abandonedNotice)
	, abandonedUserData(task.abandonedUserData)
	, offerTime(task.offerTime)
{
	affinity.Unset(TaskSystem::GetBaseTaskStreamIndex());
	affinity.Unset(TaskSystem::GetIOTaskStreamIndex());
}
} // namespace hbe
