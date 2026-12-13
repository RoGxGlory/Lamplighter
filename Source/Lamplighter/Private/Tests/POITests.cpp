#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "World/POILayout.h"
#include "World/POIWorldSubsystem.h"

namespace
{
	FPOILayout BuildFlatChapel(const int32 Seed = 1337)
	{
		return LamplighterPOI::BuildLayout(
			FIntPoint(0, 0),
			Seed,
			192,
			[](int32, int32) { return 80; },
			[](int32, int32) { return EBiomeType::Plains; },
			true);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPOILayoutDeterminismTest,
	"Lamplighter.POI.LayoutDeterministic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPOILayoutDeterminismTest::RunTest(const FString& Parameters)
{
	const FPOILayout First = BuildFlatChapel();
	const FPOILayout Second = BuildFlatChapel();

	TestTrue(TEXT("chapel layout is valid"), First.IsValid());
	TestEqual(TEXT("layout type"), static_cast<int32>(First.Type), static_cast<int32>(EPOIType::Chapel));
	TestEqual(TEXT("pad height"), First.PadZ, 80);
	TestEqual(TEXT("footprint"), First.Footprint, 32);
	TestTrue(TEXT("pad origin is stable"), First.PadOrigin == Second.PadOrigin);
	TestEqual(TEXT("block count is stable"), First.Blocks.Num(), Second.Blocks.Num());
	TestTrue(TEXT("layout has structural blocks"), First.Blocks.Num() > 1000);
	TestEqual(TEXT("two Angel anchors"), First.AngelAnchors.Num(), 2);
	TestEqual(TEXT("four containers"), First.Containers.Num(), 4);

	const FName FirstNest = First.AngelAnchors[0].Id;
	TestEqual(TEXT("first anchor id"), FirstNest, FName(TEXT("Nest_A")));
	TestTrue(TEXT("anchors are below the pad"), First.AngelAnchors[0].Voxel.Z < First.PadZ);
	TestTrue(TEXT("anchors are not in the entrance"), First.AngelAnchors[0].Voxel.Y > First.PadOrigin.Y + 8);

	// A different seed must be allowed to choose a different jitter/pad, but the same seed is
	// required to be stable. The block list must at least differ or match deterministically.
	const FPOILayout OtherSeed = BuildFlatChapel(4242);
	TestTrue(TEXT("other seed still produces a chapel"), OtherSeed.IsValid());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPOIContainerLookupTest,
	"Lamplighter.POI.ContainerLookup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPOIContainerLookupTest::RunTest(const FString& Parameters)
{
	const FPOILayout Layout = BuildFlatChapel();
	TestEqual(TEXT("four containers authored"), Layout.Containers.Num(), 4);

	const FPOIContainerSpec* Reliquary = LamplighterPOI::FindContainerAtVoxel(
		Layout, Layout.PadOrigin + FIntVector(10, 10, -5));
	TestNotNull(TEXT("reliquary is found at its voxel"), Reliquary);
	if (Reliquary)
	{
		TestEqual(TEXT("reliquary id"), Reliquary->Id, FName(TEXT("Reliquary")));
		TestEqual(TEXT("reliquary has two stacks"), Reliquary->DefaultContents.Num(), 2);
		TestEqual(TEXT("reliquary diamond ore"), Reliquary->DefaultContents[0].BlockID, 11);
		TestEqual(TEXT("reliquary diamond ore count"), Reliquary->DefaultContents[0].Count, 1);
		TestEqual(TEXT("reliquary diamond block"), Reliquary->DefaultContents[1].BlockID, 12);
		TestEqual(TEXT("reliquary diamond block count"), Reliquary->DefaultContents[1].Count, 2);
	}

	const FPOIContainerSpec* Journal = LamplighterPOI::FindContainerAtVoxel(
		Layout, Layout.PadOrigin + FIntVector(14, 28, 2));
	TestNotNull(TEXT("journal is found at its voxel"), Journal);
	if (Journal)
	{
		TestEqual(TEXT("journal is evidence with no blocks"), Journal->DefaultContents.Num(), 0);
	}

	TestNull(TEXT("unknown voxel has no container"), LamplighterPOI::FindContainerAtVoxel(
		Layout, Layout.PadOrigin + FIntVector(1, 1, 1)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPOIPlacementConstraintTest,
	"Lamplighter.POI.RejectsSteepTerrain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPOIPlacementConstraintTest::RunTest(const FString& Parameters)
{
	const FPOILayout Flat = LamplighterPOI::BuildLayout(
		FIntPoint(2, 3),
		1337,
		192,
		[](int32, int32) { return 80; },
		[](int32, int32) { return EBiomeType::Plains; },
		true);
	TestTrue(TEXT("flat reference layout is valid"), Flat.IsValid());

	const int32 CutX = Flat.PadOrigin.X + 16;
	const FPOILayout Steep = LamplighterPOI::BuildLayout(
		FIntPoint(2, 3),
		1337,
		192,
		[CutX](const int32 X, int32)
		{
			return X < CutX ? 80 : 92; // 12-block corner difference
		},
		[](int32, int32) { return EBiomeType::Plains; },
		true);

	TestFalse(TEXT("steep terrain is rejected"), Steep.IsValid());

	const FPOILayout Low = LamplighterPOI::BuildLayout(
		FIntPoint(4, 5),
		1337,
		64,
		[](int32, int32) { return 60; },
		[](int32, int32) { return EBiomeType::Plains; },
		true);
	TestFalse(TEXT("no room for the crypt/landmark is rejected"), Low.IsValid());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPOIChunkIndexTest,
	"Lamplighter.POI.ChunkIndex",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPOIChunkIndexTest::RunTest(const FString& Parameters)
{
	const FPOILayout Layout = BuildFlatChapel();
	UPOIWorldSubsystem* POI = NewObject<UPOIWorldSubsystem>(GetTransientPackage());
	TestNotNull(TEXT("POI subsystem created"), POI);
	if (!POI)
	{
		return false;
	}

	POI->RegisterLayout(Layout, nullptr);
	TestEqual(TEXT("one instance"), POI->GetInstances().Num(), 1);
	const FChunkCoord PadChunk(Layout.PadOrigin.X / CHUNK_SIZE_X, Layout.PadOrigin.Y / CHUNK_SIZE_Y);
	TestEqual(TEXT("pad chunk indexes the POI"), POI->GetInstanceCountInChunk(PadChunk), 1);
	TestEqual(TEXT("neighbour chunk indexes the POI"),
		POI->GetInstanceCountInChunk(FChunkCoord(PadChunk.X + 1, PadChunk.Y + 1)), 1);
	TestEqual(TEXT("unrelated chunk is empty"),
		POI->GetInstanceCountInChunk(FChunkCoord(PadChunk.X + 8, PadChunk.Y + 8)), 0);

	const FVector Center(
		(static_cast<float>(Layout.PadOrigin.X) + 16.0f) * 100.0f,
		(static_cast<float>(Layout.PadOrigin.Y) + 16.0f) * 100.0f,
		(static_cast<float>(Layout.PadZ) + 1.0f) * 100.0f);
	TestNotNull(TEXT("location query finds the chapel"), POI->FindInstanceAtLocation(Center));

	FPOIInstance Found;
	TestTrue(TEXT("blueprint query finds the chapel"), POI->GetPOIAtLocation(Center, Found));
	TestEqual(TEXT("query returns the chapel"), static_cast<int32>(Found.Type), static_cast<int32>(EPOIType::Chapel));
	TestEqual(TEXT("query returns two anchors"), Found.AngelAnchors.Num(), 2);

	const FVector FarAway = Center + FVector(5000.0f, 5000.0f, 0.0f);
	TestNull(TEXT("far location has no POI"), POI->FindInstanceAtLocation(FarAway));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FContainerStackConservationTest,
	"Lamplighter.POI.ContainerStackConservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FContainerStackConservationTest::RunTest(const FString& Parameters)
{
	auto MakeStack = [](const uint8 BlockID, const int32 Count)
	{
		FPOIItemStack Stack;
		Stack.BlockID = BlockID;
		Stack.Count = Count;
		return Stack;
	};
	auto TotalCount = [](const FPOIContainerState& State)
	{
		int32 Total = 0;
		for (const FPOIItemStack& Stack : State.Remaining)
		{
			Total += Stack.Count;
		}
		return Total;
	};

	FPOIContainerState State;
	State.Id = TEXT("Reliquary");
	State.Remaining = {MakeStack(1, 1), MakeStack(2, 64), MakeStack(3, 2)};
	const int32 InitialTotal = TotalCount(State);
	TestEqual(TEXT("initial container total"), InitialTotal, 67);

	FPOIItemStack Taken;
	int32 TakenTotal = 0;
	TestTrue(TEXT("take the middle stack"), LamplighterPOI::TakeContainerStack(State, 1, Taken));
	TakenTotal += Taken.Count;
	TestEqual(TEXT("taken block id"), static_cast<int32>(Taken.BlockID), 2);
	TestEqual(TEXT("taken count"), Taken.Count, 64);
	TestEqual(TEXT("two stacks remain"), State.Remaining.Num(), 2);
	TestEqual(TEXT("taking conserves the total"), TotalCount(State) + Taken.Count, InitialTotal);

	TestFalse(TEXT("out-of-range index is rejected"),
		LamplighterPOI::TakeContainerStack(State, 7, Taken));
	TestEqual(TEXT("rejected take leaves the state untouched"), TotalCount(State), 3);

	TestTrue(TEXT("take the first stack"), LamplighterPOI::TakeContainerStack(State, 0, Taken));
	TakenTotal += Taken.Count;
	TestEqual(TEXT("taken first block"), static_cast<int32>(Taken.BlockID), 1);
	TestTrue(TEXT("take the last stack"), LamplighterPOI::TakeContainerStack(State, 0, Taken));
	TakenTotal += Taken.Count;
	TestEqual(TEXT("container is empty"), State.Remaining.Num(), 0);
	TestEqual(TEXT("all taken stacks sum to the initial total"), TakenTotal, InitialTotal);

	TestFalse(TEXT("empty container rejects a take"),
		LamplighterPOI::TakeContainerStack(State, 0, Taken));

	State.Remaining = {MakeStack(0, 5)};
	TestFalse(TEXT("zero block id is rejected"),
		LamplighterPOI::TakeContainerStack(State, 0, Taken));
	TestEqual(TEXT("rejected stack stays in the container"), State.Remaining.Num(), 1);

	State.Remaining = {MakeStack(4, 0)};
	TestFalse(TEXT("zero count is rejected"),
		LamplighterPOI::TakeContainerStack(State, 0, Taken));
	TestEqual(TEXT("zero-count stack stays"), State.Remaining.Num(), 1);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
