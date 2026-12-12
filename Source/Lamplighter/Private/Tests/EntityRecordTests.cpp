#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "MobCharacter.h"
#include "World/EntityRecordSubsystem.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "WorldGenerator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEntityRecordIdentityTest,
	"Lamplighter.Entities.RecordIdentity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEntityRecordIdentityTest::RunTest(const FString& Parameters)
{
	UEntityRecordSubsystem* Records = NewObject<UEntityRecordSubsystem>(GetTransientPackage());
	AMobCharacter* Mob = NewObject<AMobCharacter>(GetTransientPackage());
	TestNotNull(TEXT("record subsystem created"), Records);
	TestNotNull(TEXT("mob created"), Mob);
	if (!Records || !Mob)
	{
		return false;
	}

	Mob->MobType = EMobType::RockElemental;
	Mob->CurrentHealth = 17.0f;
	const FEntityRecord First = Records->RegisterActor(Mob);
	TestEqual(TEXT("first record gets id 1"), First.EntityId, uint64(1));
	TestEqual(TEXT("actor receives the same id"), Mob->EntityId, uint64(1));
	TestTrue(TEXT("actor is marked as assigned"), Mob->bEntityIdAssigned);
	TestEqual(TEXT("one record exists"), Records->GetRecordCount(), 1);
	TestEqual(TEXT("one active actor exists"), Records->GetActiveActorCount(), 1);

	Mob->MobType = EMobType::WeepingAngel;
	Mob->CurrentHealth = 7.0f;
	Records->UpdateRecordFromActor(Mob);

	FEntityRecord Stored;
	TestTrue(TEXT("record can be read"), Records->GetRecord(First.EntityId, Stored));
	TestEqual(TEXT("record type follows the actor"), Stored.MobType, EMobType::WeepingAngel);
	TestEqual(TEXT("record health follows the actor"), Stored.Health, 7.0f, 0.001f);

	Records->RemoveRecord(First.EntityId);
	TestEqual(TEXT("removing a record clears it"), Records->GetRecordCount(), 0);
	TestEqual(TEXT("removing a record clears the active mapping"), Records->GetActiveActorCount(), 0);

	AMobCharacter* Second = NewObject<AMobCharacter>(GetTransientPackage());
	TestNotNull(TEXT("second mob created"), Second);
	if (Second)
	{
		Second->EntityId = 42;
		Second->bEntityIdAssigned = true;
		Records->RegisterActiveActor(Second);
		TestTrue(TEXT("pre-assigned id is preserved"), Records->GetRecord(42, Stored));
		TestEqual(TEXT("pre-assigned id is the stored key"), Stored.EntityId, uint64(42));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEntityRecordPersistenceTest,
	"Lamplighter.Entities.RecordPersistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEntityRecordPersistenceTest::RunTest(const FString& Parameters)
{
	AWorldGenerator* World = NewObject<AWorldGenerator>(GetTransientPackage());
	UEntityRecordSubsystem* Records = NewObject<UEntityRecordSubsystem>(GetTransientPackage());
	AMobCharacter* Mob = NewObject<AMobCharacter>(GetTransientPackage());
	TestNotNull(TEXT("test world generator created"), World);
	TestNotNull(TEXT("record subsystem created"), Records);
	TestNotNull(TEXT("mob created"), Mob);
	if (!World || !Records || !Mob)
	{
		return false;
	}

	constexpr int32 TestSeed = 987654;
	World->WorldSeed = TestSeed;
	Mob->MobType = EMobType::Spider;
	Mob->CurrentHealth = 11.0f;
	Mob->NestId = FName(TEXT("POI_7_-3"));
	Mob->POIRegion = FIntPoint(7, -3);
	const FEntityRecord Saved = Records->RegisterActor(Mob);

	TestTrue(TEXT("records save to disk"), Records->SaveRecords(World));
	Records->ClearAll();
	TestTrue(TEXT("records load from disk"), Records->LoadRecords(World));

	FEntityRecord Loaded;
	TestTrue(TEXT("saved record is restored"), Records->GetRecord(Saved.EntityId, Loaded));
	TestEqual(TEXT("restored type"), Loaded.MobType, EMobType::Spider);
	TestEqual(TEXT("restored health"), Loaded.Health, 11.0f, 0.001f);
	TestEqual(TEXT("restored nest id"), Loaded.NestId, FName(TEXT("POI_7_-3")));
	TestTrue(TEXT("restored POI region"), Loaded.POIRegion == FIntPoint(7, -3));
	TestTrue(TEXT("next id advances past the restored record"),
		Records->GetNextEntityId() > Saved.EntityId);

	const FString Directory = FPaths::Combine(
		FPaths::ProjectSavedDir(),
		TEXT("SaveGames"),
		FString::Printf(TEXT("World_%d"), TestSeed));
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEntityRecordSpatialIndexTest,
	"Lamplighter.Entities.SpatialIndex",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEntityRecordSpatialIndexTest::RunTest(const FString& Parameters)
{
	UEntityRecordSubsystem* Records = NewObject<UEntityRecordSubsystem>(GetTransientPackage());
	TestNotNull(TEXT("record subsystem created"), Records);
	if (!Records)
	{
		return false;
	}

	constexpr float BlockScale = 100.0f;
	const float ChunkWidth = static_cast<float>(CHUNK_SIZE_X) * BlockScale;
	const float ChunkLength = static_cast<float>(CHUNK_SIZE_Y) * BlockScale;

	AMobCharacter* A = NewObject<AMobCharacter>(GetTransientPackage());
	AMobCharacter* B = NewObject<AMobCharacter>(GetTransientPackage());
	AMobCharacter* C = NewObject<AMobCharacter>(GetTransientPackage());
	if (!A || !B || !C)
	{
		return false;
	}

	A->SetActorLocation(FVector(50.0, 50.0, 100.0));
	B->SetActorLocation(FVector(ChunkWidth + 50.0, 50.0, 100.0));
	C->SetActorLocation(FVector(50.0, ChunkLength + 50.0, 100.0));
	Records->RegisterActor(A);
	Records->RegisterActor(B);
	Records->RegisterActor(C);

	TestEqual(TEXT("origin chunk holds one record"), Records->GetRecordCountInChunk(FChunkCoord(0, 0)), 1);
	TestEqual(TEXT("chunk +X holds one record"), Records->GetRecordCountInChunk(FChunkCoord(1, 0)), 1);
	TestEqual(TEXT("chunk +Y holds one record"), Records->GetRecordCountInChunk(FChunkCoord(0, 1)), 1);
	TestEqual(TEXT("total remains three records"), Records->GetRecordCount(), 3);

	FChunkCoord RecordChunk;
	TestTrue(TEXT("record chunk query works"), Records->GetRecordChunk(A->EntityId, RecordChunk));
	TestTrue(TEXT("record chunk is the origin"), RecordChunk == FChunkCoord(0, 0));

	TArray<FEntityRecord> InChunk;
	Records->GetRecordsInChunk(FChunkCoord(1, 0), InChunk);
	TestEqual(TEXT("chunk query returns one record"), InChunk.Num(), 1);
	if (InChunk.Num() == 1)
	{
		TestEqual(TEXT("chunk query returns the right entity"), InChunk[0].EntityId, B->EntityId);
	}

	// Moving a record between chunks updates the index instead of leaving a stale entry.
	A->SetActorLocation(FVector(ChunkWidth + 60.0, 60.0, 100.0));
	Records->UpdateRecordFromActor(A);
	TestEqual(TEXT("old chunk is emptied"), Records->GetRecordCountInChunk(FChunkCoord(0, 0)), 0);
	TestEqual(TEXT("new chunk now holds two records"), Records->GetRecordCountInChunk(FChunkCoord(1, 0)), 2);

	Records->RemoveRecord(B->EntityId);
	TestEqual(TEXT("removed record leaves the index"), Records->GetRecordCountInChunk(FChunkCoord(1, 0)), 1);
	TestEqual(TEXT("removed record is gone"), Records->GetRecordCount(), 2);

	Records->ClearAll();
	TestEqual(TEXT("clear resets the index"), Records->GetRecordCountInChunk(FChunkCoord(1, 0)), 0);
	TestEqual(TEXT("clear resets records"), Records->GetRecordCount(), 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
