// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "AABB.h"


namespace hbe
{
template class AABB<TFloat2>;
template class AABB<TFloat3>;
} // namespace hbe

#ifdef TEST_ENABLED

void hbe::AABBTest::Prepare() noexcept
{
	const auto unitBox = []()
	{
		AABB3 bbox;
		bbox.Add(TFloat3::Zero);
		bbox.Add(TFloat3::Forward);
		bbox.Add(TFloat3::Right);
		bbox.Add(TFloat3::Up);

		return bbox;
	};

	AddTest("Default Constructor", [this](auto& ls)
	{
		const AABB3 bbox;

		ls << bbox << lf;

		if (bbox.IsEmpty())
		{
			return;
		}

		ls << "AABB created with default constructor should be empty." << lferr;
	});

	AddTest("Add Points", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();

		ls << bbox << lf;

		if (bbox.Diagonal() != TFloat3::Unity)
		{
			ls << "AABB dianoal error. " << bbox.Diagonal() << ", but expected " << TFloat3::Unity << lferr;
		}
	});

	AddTest("Self Containing", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();

		if (!bbox.IsContaining(bbox))
		{
			ls << "AABB should contain itself! " << bbox << lferr;
		}
	});

	AddTest("Self Equality", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();

		if (bbox != bbox)
		{
			ls << "AABB should match itself! " << bbox << lferr;
		}
	});

	AddTest("Self Intersection", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();

		if (bbox.Intersection(bbox) != bbox)
		{
			ls << "Self intersection of AABB should match itself! " << bbox << lferr;
		}
	});

	AddTest("Clone", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();
		const AABB3 bbox2 = bbox;

		if (bbox != bbox2)
		{
			ls << "Clone of AABB should match itself! " << bbox << ", " << bbox2 << lferr;
		}
	});

	AddTest("Containing", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();
		AABB3 bbox2 = bbox;
		bbox2.max *= 2.0f;
		ls << "bbox2 = " << bbox2;

		if (bbox2.Intersection(bbox) != bbox)
		{
			ls << "Invalid Intersection of AABB. Intersection of " << bbox2 << " and " << bbox << " = "
			   << bbox2.Intersection(bbox) << hendl << lferr;
		}

		if ((bbox + bbox2) != bbox2)
		{
			ls << "Invalid union of AABB. Union of " << bbox << " and " << bbox2 << " = " << (bbox + bbox2) << lferr;
		}
	});

	AddTest("Intersection", [this, &unitBox](auto& ls)
	{
		const AABB3 bbox = unitBox();
		AABB3 bbox2 = bbox;
		bbox2.max *= 2.0f;
		AABB3 bbox3 = bbox2;
		ls << "bbox3 = " << bbox3 << lf;

		bbox3.Translate(-TFloat3::Unity);
		ls << "bbox3 = " << bbox3 << lf;

		if (bbox2.Intersection(bbox3) != bbox)
		{
			ls << "Invalid Intersection of AABB. Intersection of " << bbox2 << " and " << bbox3 << " = "
			   << bbox2.Intersection(bbox3) << ", but expecting " << bbox << lferr;
		}

		bbox2.Translate(TFloat3::Unity);
		if (!bbox2.Intersection(bbox3).IsEmpty())
		{
			ls << "Invalid Intersection of AABB. " << hendl << "Intersection of " << hendl << bbox2 << hendl << " and "
			   << hendl << bbox3 << hendl << "is " << bbox2.Intersection(bbox3) << hendl << "But expecting the empty."
			   << lferr;
		}
	});
}

#endif // TEST_ENABLED
