#include "UI/ContainerWidget.h"

#define LOCTEXT_NAMESPACE "ContainerWidget"

#include "Blueprint/WidgetTree.h"
#include "ChunkActor.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Items/ItemRegistry.h"
#include "UI/LamplighterUIStyle.h"
#include "WorldGenerator.h"

namespace
{
	FText ContainerDisplayName(const FName& Id)
	{
		if (Id == FName(TEXT("Reliquary")))
		{
			return LOCTEXT("ContainerReliquary", "RELIQUAIRE");
		}
		if (Id == FName(TEXT("CandleCache")))
		{
			return LOCTEXT("ContainerCandleCache", "CACHE DE BOUGIES");
		}
		if (Id == FName(TEXT("VestryDesk")))
		{
			return LOCTEXT("ContainerVestry", "BUREAU DE LA SACRISTIE");
		}
		if (Id == FName(TEXT("Journal")))
		{
			return LOCTEXT("ContainerJournal", "JOURNAL");
		}
		return FText::FromName(Id);
	}
}

TSharedRef<SWidget> UContainerWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UContainerWidget::BuildLayout()
{
	using namespace LamplighterUI;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;

	UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrushColor(FLinearColor(0.043f, 0.055f, 0.067f, 0.55f));
	if (UCanvasPanelSlot* ScrimSlot = Root->AddChildToCanvas(Scrim))
	{
		ScrimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScrimSlot->SetOffsets(FMargin(0.f));
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	Panel->SetBrushColor(Surface());
	Panel->SetPadding(FMargin(32.f, 28.f));
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PanelBox"));
	Panel->SetContent(Box);

	USizeBox* RailSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RailSize"));
	RailSize->SetHeightOverride(2.f);
	UBorder* Rail = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Rail"));
	Rail->SetBrushColor(Sodium());
	RailSize->SetContent(Rail);
	Box->AddChildToVerticalBox(RailSize);

	UTextBlock* Kicker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Kicker"));
	Kicker->SetText(LOCTEXT("ContainerKicker", "CHAPELLE ABANDONNÉE"));
	Kicker->SetFont(MonoFont(10));
	Kicker->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* KickerSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Kicker)))
	{
		KickerSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Title"));
	TitleText->SetFont(DisplayFont(26, 36));
	TitleText->SetColorAndOpacity(FSlateColor(Bone()));
	Box->AddChildToVerticalBox(TitleText);

	SubtitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Subtitle"));
	SubtitleText->SetText(LOCTEXT("ContainerSubtitle", "CONTENEUR"));
	SubtitleText->SetFont(MonoFont(10));
	SubtitleText->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* SubtitleSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(SubtitleText)))
	{
		SubtitleSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 10.f));
	}

	StacksBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StacksBox"));
	Box->AddChildToVerticalBox(StacksBox);

	StatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Status"));
	StatusText->SetFont(MonoFont(10));
	StatusText->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* StatusSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(StatusText)))
	{
		StatusSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Buttons"));
	if (UVerticalBoxSlot* ButtonsSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Buttons)))
	{
		ButtonsSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	TakeAllButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("TakeAllButton"));
	TakeAllButton->SetBackgroundColor(Raised());
	TakeAllButton->OnClicked.AddDynamic(this, &UContainerWidget::HandleTakeAll);
	UTextBlock* TakeLabel = WidgetTree->ConstructWidget<UTextBlock>();
	TakeLabel->SetText(LOCTEXT("ContainerTakeAll", "TOUT PRENDRE"));
	TakeLabel->SetFont(MonoFont(11));
	TakeLabel->SetColorAndOpacity(FSlateColor(Bone()));
	TakeAllButton->AddChild(TakeLabel);
	if (UHorizontalBoxSlot* TakeSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChildToHorizontalBox(TakeAllButton)))
	{
		TakeSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	}

	CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseButton"));
	CloseButton->SetBackgroundColor(Raised());
	CloseButton->OnClicked.AddDynamic(this, &UContainerWidget::HandleClose);
	UTextBlock* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>();
	CloseLabel->SetText(LOCTEXT("ContainerClose", "FERMER"));
	CloseLabel->SetFont(MonoFont(11));
	CloseLabel->SetColorAndOpacity(FSlateColor(Bone()));
	CloseButton->AddChild(CloseLabel);
	Buttons->AddChildToHorizontalBox(CloseButton);
}

void UContainerWidget::ShowContainer(
	AWorldGenerator* Generator,
	const FIntVector& Voxel,
	const FName InContainerId,
	const TArray<FPOIItemStack>& InStacks)
{
	ContainerGenerator = Generator;
	ContainerVoxel = Voxel;
	ContainerId = InContainerId;
	Stacks = InStacks;

	RefreshRows();
	SetVisibility(ESlateVisibility::Visible);

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void UContainerWidget::HideContainer()
{
	SetVisibility(ESlateVisibility::Collapsed);
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = false;
	}
}

FText UContainerWidget::GetContainerTitle() const
{
	return ContainerDisplayName(ContainerId);
}

void UContainerStackProxy::HandleClicked()
{
	if (Owner.IsValid())
	{
		Owner->TakeStack(Index);
	}
}

void UContainerWidget::TakeStack(const int32 Index)
{
	AWorldGenerator* Generator = ContainerGenerator.Get();
	if (!Generator)
	{
		return;
	}

	FName ContainerIdOut = NAME_None;
	FPOIItemStack Taken;
	int32 RemainingStacks = 0;
	if (!Generator->TakePOIContainerStackAtVoxel(
		ContainerVoxel, GetOwningPlayerPawn(), Index,
		ContainerIdOut, Taken, RemainingStacks))
	{
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("ContainerAlreadyLooted", "DÉJÀ VIDE"));
		}
		return;
	}

	if (Stacks.IsValidIndex(Index))
	{
		Stacks.RemoveAt(Index);
	}
	if (RemainingStacks <= 0)
	{
		HideContainer();
		return;
	}

	RefreshRows();
}

void UContainerWidget::RefreshRows()
{
	using namespace LamplighterUI;

	StackProxies.Reset();

	if (TitleText)
	{
		TitleText->SetText(GetContainerTitle());
	}
	if (StatusText)
	{
		StatusText->SetText(Stacks.Num() > 0
			? LOCTEXT("ContainerLootOnce", "BUTIN UNIQUE — LE CONTENEUR RESTERA VIDE")
			: LOCTEXT("ContainerEvidence", "PREUVE — 10 XP"));
	}
	if (!StacksBox)
	{
		return;
	}

	StacksBox->ClearChildren();
	if (Stacks.Num() == 0)
	{
		UTextBlock* Empty = WidgetTree->ConstructWidget<UTextBlock>();
		Empty->SetText(LOCTEXT("ContainerEmpty", "AUCUN OBJET"));
		Empty->SetFont(MonoFont(14));
		Empty->SetColorAndOpacity(FSlateColor(Bone()));
		StacksBox->AddChildToVerticalBox(Empty);
		return;
	}

	for (int32 StackIndex = 0; StackIndex < Stacks.Num(); ++StackIndex)
	{
		const FPOIItemStack& Stack = Stacks[StackIndex];
		if (Stack.BlockID == 0 || Stack.Count <= 0)
		{
			continue;
		}

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(StacksBox->AddChildToVerticalBox(Row)))
		{
			RowSlot->SetPadding(FMargin(0.f, 5.f, 0.f, 0.f));
		}

		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
		IconSize->SetWidthOverride(28.f);
		IconSize->SetHeightOverride(28.f);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>();
		if (UTexture2D* Texture = AChunkActor::GetBlockIconTexture(Stack.BlockID))
		{
			Icon->SetBrushFromTexture(Texture, false);
		}
		IconSize->SetContent(Icon);
		if (UHorizontalBoxSlot* IconSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(IconSize)))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		}

		UTextBlock* Name = WidgetTree->ConstructWidget<UTextBlock>();
		Name->SetText(FItemRegistry::Get().GetDisplayName(Stack.BlockID));
		Name->SetFont(MonoFont(14));
		Name->SetColorAndOpacity(FSlateColor(Bone()));
		if (UHorizontalBoxSlot* NameSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(Name)))
		{
			NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			NameSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* Count = WidgetTree->ConstructWidget<UTextBlock>();
		Count->SetText(FText::FromString(FString::Printf(TEXT("×%d"), Stack.Count)));
		Count->SetFont(MonoFont(14));
		Count->SetColorAndOpacity(FSlateColor(Sodium()));
		if (UHorizontalBoxSlot* CountSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(Count)))
		{
			CountSlot->SetVerticalAlignment(VAlign_Center);
			CountSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		}

		UButton* TakeButton = WidgetTree->ConstructWidget<UButton>();
		TakeButton->SetBackgroundColor(Raised());
		UTextBlock* TakeLabel = WidgetTree->ConstructWidget<UTextBlock>();
		TakeLabel->SetText(LOCTEXT("ContainerTakeOne", "PRENDRE"));
		TakeLabel->SetFont(MonoFont(10));
		TakeLabel->SetColorAndOpacity(FSlateColor(Bone()));
		TakeButton->AddChild(TakeLabel);

		UContainerStackProxy* Proxy = NewObject<UContainerStackProxy>(this);
		Proxy->Owner = this;
		Proxy->Index = StackIndex;
		StackProxies.Add(Proxy);
		TakeButton->OnClicked.AddDynamic(Proxy, &UContainerStackProxy::HandleClicked);

		if (UHorizontalBoxSlot* TakeSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(TakeButton)))
		{
			TakeSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
}

void UContainerWidget::HandleTakeAll()
{
	if (AWorldGenerator* Generator = ContainerGenerator.Get())
	{
		if (Generator->LootPOIContainerAtVoxel(ContainerVoxel, GetOwningPlayerPawn()))
		{
			HideContainer();
			return;
		}
	}

	if (StatusText)
	{
		StatusText->SetText(LOCTEXT("ContainerAlreadyLooted", "DÉJÀ VIDE"));
	}
}

void UContainerWidget::HandleClose()
{
	HideContainer();
}

#undef LOCTEXT_NAMESPACE
