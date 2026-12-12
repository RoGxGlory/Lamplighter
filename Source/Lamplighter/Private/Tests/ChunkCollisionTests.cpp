// LAMPLIGHTER - dynamic chunk collision tests (VOX-04b).
//
// The render mesh no longer carries collision: a dedicated greedy mesh owns it. These tests
// prove that a placed block is hit by a world-static trace and that removing it clears the
// collider after UpdateMesh rebuilds the chunk.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ChunkActor.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "VoxelDataTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FChunkCollisionMeshTraceTest,
	"Lamplighter.Voxel.CollisionMeshTrace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChunkCollisionMeshTraceTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the collision trace test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AChunkActor* Chunk = World ? World->SpawnActor<AChunkActor>() : nullptr;
	TestNotNull(TEXT("chunk spawned"), Chunk);
	if (!Chunk)
	{
		return false;
	}
	Chunk->InitializeChunk(FChunkCoord(0, 0), 48, 100.0f, nullptr);

	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);
	const uint8 Air = static_cast<uint8>(EBlockType::Air);
	const FVector TraceStart(850.0f, 850.0f, 2000.0f);
	const FVector TraceEnd(850.0f, 850.0f, 0.0f);

	Chunk->SetBlock(8, 8, 10, Stone);
	Chunk->UpdateMesh();

	FHitResult Hit;
	const bool bHitPlaced = World->LineTraceSingleByChannel(
		Hit, TraceStart, TraceEnd, ECC_WorldStatic);
	TestTrue(TEXT("placed block is hit by a world-static trace"), bHitPlaced);
	if (bHitPlaced)
	{
		TestTrue(TEXT("trace hits the top of the placed block"),
			FMath::IsNearlyEqual(Hit.ImpactPoint.Z, 1100.0f, 2.0f));
	}

	Chunk->SetBlock(8, 8, 10, Air);
	Chunk->UpdateMesh();

	FHitResult RemovedHit;
	const bool bHitRemoved = World->LineTraceSingleByChannel(
		RemovedHit, TraceStart, TraceEnd, ECC_WorldStatic);
	TestFalse(TEXT("removed block no longer collides"), bHitRemoved);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
