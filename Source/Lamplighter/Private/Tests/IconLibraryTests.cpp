// LAMPLIGHTER - authored UI icon files (UI-01f).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "UI/IconLibrary.h"

namespace
{
	const TCHAR* const ExpectedIconKeys[] = {
		TEXT("battery"),
		TEXT("cable"),
		TEXT("charcoal"),
		TEXT("coal"),
		TEXT("crafting_table"),
		TEXT("diamond"),
		TEXT("electric_lamp"),
		TEXT("emerald"),
		TEXT("furnace"),
		TEXT("generator"),
		TEXT("gold_ingot"),
		TEXT("gold_nugget"),
		TEXT("iron_ingot"),
		TEXT("iron_nugget"),
		TEXT("stick"),
	};

	uint32 ReadBigEndian32(const TArray<uint8>& Bytes, const int32 Offset)
	{
		return (static_cast<uint32>(Bytes[Offset]) << 24)
			| (static_cast<uint32>(Bytes[Offset + 1]) << 16)
			| (static_cast<uint32>(Bytes[Offset + 2]) << 8)
			| static_cast<uint32>(Bytes[Offset + 3]);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FIconFilesTest,
	"Lamplighter.UI.IconFiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FIconFilesTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Key : ExpectedIconKeys)
	{
		const FName IconKey(Key);
		TestTrue(*FString::Printf(TEXT("HasIcon(%s)"), Key), LamplighterIcons::HasIcon(IconKey));

		const FString Filename = LamplighterIcons::GetIconFilename(IconKey);
		TestTrue(*FString::Printf(TEXT("%s exists"), Key), IFileManager::Get().FileExists(*Filename));

		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Filename) || Bytes.Num() < 24)
		{
			AddError(FString::Printf(TEXT("%s is not a readable PNG"), Key));
			continue;
		}

		const bool bPngSignature = Bytes[0] == 0x89 && Bytes[1] == 'P' && Bytes[2] == 'N' && Bytes[3] == 'G';
		TestTrue(*FString::Printf(TEXT("%s has the PNG signature"), Key), bPngSignature);
		if (!bPngSignature)
		{
			continue;
		}

		const uint32 Width = ReadBigEndian32(Bytes, 16);
		const uint32 Height = ReadBigEndian32(Bytes, 20);
		TestEqual(*FString::Printf(TEXT("%s width"), Key), Width, 256u);
		TestEqual(*FString::Printf(TEXT("%s height"), Key), Height, 256u);
	}

	TestFalse(TEXT("unknown key has no icon"), LamplighterIcons::HasIcon(TEXT("not_an_icon")));
	TestTrue(TEXT("a None key has no filename"), LamplighterIcons::GetIconFilename(NAME_None).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FIconTextureTest,
	"Lamplighter.UI.IconTextures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FIconTextureTest::RunTest(const FString& Parameters)
{
	LamplighterIcons::FlushCache();

	UTexture2D* IronIngot = LamplighterIcons::GetIcon(TEXT("iron_ingot"));
	TestNotNull(TEXT("iron ingot icon imports"), IronIngot);
	if (IronIngot)
	{
		TestEqual(TEXT("iron ingot icon width"), IronIngot->GetSizeX(), 256);
		TestEqual(TEXT("iron ingot icon height"), IronIngot->GetSizeY(), 256);
		TestTrue(TEXT("iron ingot icon is sRGB"), IronIngot->SRGB);
		TestEqual(TEXT("iron ingot icon is UI group"), static_cast<int32>(IronIngot->LODGroup), static_cast<int32>(TEXTUREGROUP_UI));
	}

	TestEqual(TEXT("the icon is cached"),
		LamplighterIcons::GetIcon(TEXT("iron_ingot")), IronIngot);
	TestNull(TEXT("unknown key yields no texture"), LamplighterIcons::GetIcon(TEXT("not_an_icon")));

	LamplighterIcons::FlushCache();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPanelTextureTest,
	"Lamplighter.UI.PanelTextures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPanelTextureTest::RunTest(const FString& Parameters)
{
	LamplighterIcons::FlushCache();

	const FString Filename = LamplighterIcons::GetPanelFilename(TEXT("panel_steel_slim"));
	TestTrue(TEXT("panel filename points into UI/Panels"), Filename.Contains(TEXT("UI/Panels")));
	TestTrue(TEXT("panel PNG exists"), IFileManager::Get().FileExists(*Filename));

	UTexture2D* Panel = LamplighterIcons::GetPanel(TEXT("panel_steel_slim"));
	TestNotNull(TEXT("steel panel imports"), Panel);
	if (Panel)
	{
		TestEqual(TEXT("steel panel width"), Panel->GetSizeX(), 512);
		TestEqual(TEXT("steel panel height"), Panel->GetSizeY(), 512);
		TestTrue(TEXT("steel panel is sRGB"), Panel->SRGB);
		TestEqual(TEXT("steel panel is UI group"), static_cast<int32>(Panel->LODGroup), static_cast<int32>(TEXTUREGROUP_UI));
	}

	TestEqual(TEXT("the panel is cached"),
		LamplighterIcons::GetPanel(TEXT("panel_steel_slim")), Panel);
	TestNull(TEXT("unknown panel yields no texture"), LamplighterIcons::GetPanel(TEXT("not_a_panel")));

	UTexture2D* Button = LamplighterIcons::GetPanel(TEXT("button_steel"));
	TestNotNull(TEXT("steel button plaque imports"), Button);
	if (Button)
	{
		TestEqual(TEXT("steel button width"), Button->GetSizeX(), 512);
		TestEqual(TEXT("steel button height"), Button->GetSizeY(), 170);
	}

	UTexture2D* Header = LamplighterIcons::GetPanel(TEXT("world_creation_header"));
	TestNotNull(TEXT("world creation banner imports"), Header);
	if (Header)
	{
		TestEqual(TEXT("world creation banner width"), Header->GetSizeX(), 1024);
		TestEqual(TEXT("world creation banner height"), Header->GetSizeY(), 341);
	}

	LamplighterIcons::FlushCache();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
