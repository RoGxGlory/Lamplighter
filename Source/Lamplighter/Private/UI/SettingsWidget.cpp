#include "UI/SettingsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Slider.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/UiKit.h"

#define LOCTEXT_NAMESPACE "LamplighterUI"

namespace
{
	FSlateBrush MakeNoBrushS()
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::NoDrawType;
		return B;
	}

	FButtonStyle MakeFlatButton()
	{
		FButtonStyle S;
		const FSlateBrush No = MakeNoBrushS();
		S.SetNormal(No).SetHovered(No).SetPressed(No).SetDisabled(No);
		S.NormalPadding = FMargin(0.f, 6.f);
		S.PressedPadding = FMargin(0.f, 6.f);
		return S;
	}
}

USettingsWidget::USettingsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> USettingsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void USettingsWidget::BuildLayout()
{
	using namespace LamplighterUI;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;

	// --- scrim ---
	UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrushColor(FLinearColor(0.043f, 0.055f, 0.067f, 0.72f));
	Scrim->SetPadding(FMargin(0.f));
	if (UCanvasPanelSlot* ScrimSlot = Root->AddChildToCanvas(Scrim))
	{
		ScrimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScrimSlot->SetOffsets(FMargin(0.f));
	}

	// --- panel ---
	Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	ApplyPanelSkin(Panel, PanelSkin::Heavy, FMargin(PanelSkin::HeavyMargin));
	Panel->SetPadding(FMargin(56.f, 54.f));
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
	}

	UVerticalBox* PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PanelBox"));
	Panel->SetContent(PanelBox);

	// --- kicker ---
	UTextBlock* Kicker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Kicker"));
	Kicker->SetText(LOCTEXT("SettingsKicker", "RÉGLAGES"));
	Kicker->SetFont(MonoFont(11));
	Kicker->SetColorAndOpacity(FSlateColor(Ash()));
	PanelBox->AddChildToVerticalBox(Kicker);

	// --- title ---
	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Title"));
	Title->SetText(LOCTEXT("SettingsTitle", "L'ÉQUIPEMENT"));
	Title->SetFont(DisplayFont(26));
	Title->SetColorAndOpacity(FSlateColor(Bone()));
	if (UVerticalBoxSlot* TitleSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Title)))
	{
		TitleSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}

	// --- tabs ---
	UHorizontalBox* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Tabs"));
	if (UVerticalBoxSlot* TabsSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Tabs)))
	{
		TabsSlot->SetPadding(FMargin(0.f, 30.f, 0.f, 0.f));
	}

	const TArray<FText> TabLabels = {
		LOCTEXT("TabGraphics", "GRAPHISMES"),
		LOCTEXT("TabGameplay", "JEU"),
		LOCTEXT("TabAccessibility", "ACCESSIBILITÉ"),
		LOCTEXT("TabControls", "CONTRÔLES")
	};
	for (int32 i = 0; i < TabLabels.Num(); i++)
	{
		UButton* Tab = MakeTabButton(TabLabels[i], i);
		if (UHorizontalBoxSlot* TabSlot = Tabs->AddChildToHorizontalBox(Tab))
		{
			TabSlot->SetPadding(FMargin(0.f, 0.f, 24.f, 0.f));
		}
	}

	// --- pages ---
	for (int32 i = 0; i < 4; i++)
	{
		UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), FName(*FString::Printf(TEXT("Page%d"), i)));
		Page->SetVisibility(i == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (UVerticalBoxSlot* PageSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Page)))
		{
			PageSlot->SetPadding(FMargin(0.f, 24.f, 0.f, 0.f));
		}
		Pages.Add(Page);
	}

	BuildGraphicsPage(Pages[0]);
	BuildGameplayPage(Pages[1]);
	BuildAccessibilityPage(Pages[2]);
	BuildControlsPage(Pages[3]);

	// --- actions ---
	UHorizontalBox* Actions = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Actions"));
	if (UVerticalBoxSlot* ActionsSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Actions)))
	{
		ActionsSlot->SetPadding(FMargin(0.f, 40.f, 0.f, 0.f));
	}

	UButton* BackButton = MakeTextButton(
		WidgetTree,
		TEXT("BackButton"),
		LOCTEXT("Back", "←  RETOUR"),
		UIFont(17));
	BackButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleBackClicked);
	if (UHorizontalBoxSlot* BackSlot = Actions->AddChildToHorizontalBox(BackButton))
	{
		BackSlot->SetHorizontalAlignment(HAlign_Left);
	}

	RefreshValues();
}

UButton* USettingsWidget::MakeTabButton(const FText& Label, int32 PageIndex)
{
	using namespace LamplighterUI;

	UButton* Tab = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(*FString::Printf(TEXT("Tab%d"), PageIndex)));
	Tab->SetStyle(MakeButtonStyle());

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetText(Label);
	Text->SetFont(MonoFont(13));
	Text->SetColorAndOpacity(FSlateColor(PageIndex == 0 ? TextActive() : TextRest()));
	Tab->SetContent(Text);

	switch (PageIndex)
	{
	case 0: Tab->OnClicked.AddDynamic(this, &USettingsWidget::HandleGraphicsTab); break;
	case 1: Tab->OnClicked.AddDynamic(this, &USettingsWidget::HandleGameplayTab); break;
	case 2: Tab->OnClicked.AddDynamic(this, &USettingsWidget::HandleAccessibilityTab); break;
	case 3: Tab->OnClicked.AddDynamic(this, &USettingsWidget::HandleControlsTab); break;
	}

	TabButtons.Add(Tab);
	return Tab;
}

void USettingsWidget::ShowPage(int32 PageIndex)
{
	using namespace LamplighterUI;

	for (int32 i = 0; i < Pages.Num(); i++)
	{
		if (Pages[i])
		{
			Pages[i]->SetVisibility(i == PageIndex ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	}

	for (int32 i = 0; i < TabButtons.Num(); i++)
	{
		if (TabButtons[i])
		{
			if (UTextBlock* Text = Cast<UTextBlock>(TabButtons[i]->GetContent()))
			{
				Text->SetColorAndOpacity(FSlateColor(i == PageIndex ? TextActive() : TextRest()));
			}
		}
	}

	CurrentPage = PageIndex;
}

void USettingsWidget::HandleGraphicsTab() { ShowPage(0); }
void USettingsWidget::HandleGameplayTab() { ShowPage(1); }
void USettingsWidget::HandleAccessibilityTab() { ShowPage(2); }
void USettingsWidget::HandleControlsTab() { ShowPage(3); }
void USettingsWidget::HandleBackClicked() { OnBackRequested.Broadcast(); }

UGameSettingsSubsystem* USettingsWidget::GetSettings() const
{
	return UGameSettingsSubsystem::Get(this);
}

// --- Field helpers ---

USlider* USettingsWidget::MakeSlider(UVerticalBox* Container, const FText& Label, float Min, float Max, float Value)
{
	using namespace LamplighterUI;

	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetText(Label);
	LabelText->SetFont(UIFont(14));
	LabelText->SetColorAndOpacity(FSlateColor(TextRest()));
	if (UVerticalBoxSlot* LabelSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(LabelText)))
	{
		LabelSlot->SetPadding(FMargin(0.f, 20.f, 0.f, 4.f));
	}

	USlider* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
	Slider->SetWidgetStyle(MakeSliderStyle());
	Slider->SetMinValue(Min);
	Slider->SetMaxValue(Max);
	Slider->SetValue(Value);
	Slider->SetStepSize(0.01f);
	if (UVerticalBoxSlot* SliderSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(Slider)))
	{
		SliderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 0.f));
	}

	return Slider;
}

UCheckBox* USettingsWidget::MakeToggle(UVerticalBox* Container, const FText& Label, bool Value)
{
	using namespace LamplighterUI;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(Row)))
	{
		RowSlot->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
	}

	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetText(Label);
	LabelText->SetFont(UIFont(14));
	LabelText->SetColorAndOpacity(FSlateColor(TextRest()));
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}

	UCheckBox* Toggle = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass());
	Toggle->SetWidgetStyle(MakeCheckBoxStyle());
	Toggle->SetIsChecked(Value);
	if (UHorizontalBoxSlot* ToggleSlot = Row->AddChildToHorizontalBox(Toggle))
	{
		ToggleSlot->SetHorizontalAlignment(HAlign_Right);
		ToggleSlot->SetVerticalAlignment(VAlign_Center);
	}

	return Toggle;
}

UComboBoxString* USettingsWidget::MakeDropdown(UVerticalBox* Container, const FText& Label, const TArray<FString>& Options, int32 Selected)
{
	using namespace LamplighterUI;

	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	LabelText->SetText(Label);
	LabelText->SetFont(UIFont(14));
	LabelText->SetColorAndOpacity(FSlateColor(TextRest()));
	if (UVerticalBoxSlot* LabelSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(LabelText)))
	{
		LabelSlot->SetPadding(FMargin(0.f, 20.f, 0.f, 4.f));
	}

	UComboBoxString* Combo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass());
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	Combo->Font = UIFont(15);
	Combo->ForegroundColor = FSlateColor(Bone());
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	Combo->SetWidgetStyle(MakeComboBoxStyle());
	Combo->SetItemStyle(MakeTableRowStyle());
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	Combo->ScrollBarStyle = MakeScrollBarStyle();
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	for (const FString& Opt : Options)
	{
		Combo->AddOption(Opt);
	}
	if (Selected >= 0 && Selected < Options.Num())
	{
		Combo->SetSelectedIndex(Selected);
	}
	if (UVerticalBoxSlot* ComboSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(Combo)))
	{
		ComboSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 0.f));
	}

	return Combo;
}

// --- Page builders ---

void USettingsWidget::BuildGraphicsPage(UVerticalBox* Container)
{
	using namespace LamplighterUI;

	UGameSettingsSubsystem* S = GetSettings();
	if (!S) { return; }

	// --- upscaler technique (TSR always; DLSS/FSR only when their plugins are available) ---
	TArray<FString> UpscalerOptions;
	UpscalerIds.Reset();
	UpscalerOptions.Add(LOCTEXT("UpscalerTSR", "TSR").ToString());
	UpscalerIds.Add(0);
	if (UGameSettingsSubsystem::IsUpscalerAvailable(1))
	{
		UpscalerOptions.Add(LOCTEXT("UpscalerDLSS", "DLSS").ToString());
		UpscalerIds.Add(1);
	}
	if (UGameSettingsSubsystem::IsUpscalerAvailable(2))
	{
		UpscalerOptions.Add(LOCTEXT("UpscalerFSR", "FSR").ToString());
		UpscalerIds.Add(2);
	}
	UpscalerOptions.Add(LOCTEXT("UpscalerTAA", "TAA (natif)").ToString());
	UpscalerIds.Add(3);

	int32 SelectedUpscaler = UpscalerIds.IndexOfByKey(S->GetUpscaler());
	if (SelectedUpscaler == INDEX_NONE)
	{
		SelectedUpscaler = 0;
	}
	UpscalerCombo = MakeDropdown(
		Container,
		LOCTEXT("Upscaler", "UPSCALER"),
		UpscalerOptions,
		SelectedUpscaler);
	UpscalerCombo->OnSelectionChanged.AddDynamic(this, &USettingsWidget::OnUpscalerChanged);

	// --- render preset + internal resolution (TSR/DLSS/FSR reconstruct back to native) ---
	const TArray<FString> PresetOptions = {
		LOCTEXT("PresetQuality", "Qualité — natif (100 %)").ToString(),
		LOCTEXT("PresetPerformance", "Performance — TSR (67 %)").ToString(),
		LOCTEXT("PresetCustom", "Personnalisé").ToString()
	};
	GraphicsPresetCombo = MakeDropdown(
		Container,
		LOCTEXT("GraphicsPreset", "PROFIL GRAPHIQUE"),
		PresetOptions,
		static_cast<int32>(S->GetGraphicsPreset()));
	GraphicsPresetCombo->OnSelectionChanged.AddDynamic(this, &USettingsWidget::OnGraphicsPresetChanged);

	ResolutionScaleSlider = MakeSlider(
		Container,
		LOCTEXT("ResolutionScale", "RÉSOLUTION INTERNE (%)"),
		50.f,
		100.f,
		static_cast<float>(S->GetResolutionScale()));
	ResolutionScaleSlider->SetStepSize(1.0f);
	ResolutionScaleSlider->OnValueChanged.AddDynamic(this, &USettingsWidget::OnResolutionScaleChanged);

	UpscalerNoteText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	UpscalerNoteText->SetFont(UIFont(12));
	UpscalerNoteText->SetColorAndOpacity(FSlateColor(Ash()));
	UpscalerNoteText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* NoteSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(UpscalerNoteText)))
	{
		NoteSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	}
	UpdateUpscalerNote(S->GetUpscaler());

	if (UGameSettingsSubsystem::IsFrameGenerationAvailable())
	{
		FrameGenerationToggle = MakeToggle(
			Container,
			LOCTEXT("FrameGeneration", "GÉNÉRATION D'IMAGES (DLSS 3)"),
			S->GetFrameGeneration());
		FrameGenerationToggle->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnFrameGenerationChanged);

		UTextBlock* FrameGenerationNote = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		FrameGenerationNote->SetText(LOCTEXT("FrameGenerationNote",
			"Environ 2× FPS affichés sur RTX 40, latence légèrement augmentée (Reflex activé). Force DLSS."));
		FrameGenerationNote->SetFont(UIFont(12));
		FrameGenerationNote->SetColorAndOpacity(FSlateColor(Ash()));
		FrameGenerationNote->SetAutoWrapText(true);
		if (UVerticalBoxSlot* NoteSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(FrameGenerationNote)))
		{
			NoteSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		}
	}

	USlider* RD = MakeSlider(Container, LOCTEXT("RenderDistance", "DISTANCE DE RENDU"), 2.f, 64.f, (float)S->GetRenderDistance());
	RD->OnValueChanged.AddDynamic(this, &USettingsWidget::OnRenderDistanceChanged);

	UCheckBox* FL = MakeToggle(Container, LOCTEXT("FastLeaves", "FEUILLES RAPIDES"), S->GetFastLeaves());
	FL->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnFastLeavesChanged);

	USlider* WS = MakeSlider(Container, LOCTEXT("WindStrength", "FORCE DU VENT"), 0.f, 2.f, S->GetWindStrength());
	WS->OnValueChanged.AddDynamic(this, &USettingsWidget::OnWindStrengthChanged);

	UCheckBox* LP = MakeToggle(Container, LOCTEXT("LeafParticles", "PARTICULES DE FEUILLES"), S->GetLeafParticles());
	LP->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnLeafParticlesChanged);

	USlider* Fov = MakeSlider(Container, LOCTEXT("FOV", "CHAMP DE VISION"), 70.f, 110.f, (float)S->GetFOV());
	Fov->OnValueChanged.AddDynamic(this, &USettingsWidget::OnFOVChanged);

	UCheckBox* MB = MakeToggle(Container, LOCTEXT("MotionBlur", "FLOU DE MOUVEMENT"), S->GetMotionBlur());
	MB->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnMotionBlurChanged);
}

void USettingsWidget::BuildGameplayPage(UVerticalBox* Container)
{
	using namespace LamplighterUI;

	UGameSettingsSubsystem* S = GetSettings();
	if (!S) { return; }

	USlider* MS = MakeSlider(Container, LOCTEXT("MouseSensitivity", "SENSIBILITÉ SOURIS"), 0.2f, 3.0f, S->GetMouseSensitivity());
	MS->OnValueChanged.AddDynamic(this, &USettingsWidget::OnMouseSensitivityChanged);

	UCheckBox* Sub = MakeToggle(Container, LOCTEXT("Subtitles", "SOUS-TITRES"), S->GetSubtitles());
	Sub->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnSubtitlesChanged);

	USlider* SS = MakeSlider(Container, LOCTEXT("SubtitleSize", "TAILLE DES SOUS-TITRES"), 0.85f, 1.30f, S->GetSubtitleSize());
	SS->OnValueChanged.AddDynamic(this, &USettingsWidget::OnSubtitleSizeChanged);

	USlider* CS = MakeSlider(Container, LOCTEXT("CameraShake", "TREMBLEMENT CAMÉRA"), 0.f, 1.0f, S->GetCameraShake());
	CS->OnValueChanged.AddDynamic(this, &USettingsWidget::OnCameraShakeChanged);
}

void USettingsWidget::BuildAccessibilityPage(UVerticalBox* Container)
{
	using namespace LamplighterUI;

	UGameSettingsSubsystem* S = GetSettings();
	if (!S) { return; }

	const TArray<FString> ColourblindOptions = { "Aucun", "Deutéranopie", "Protanopie", "Tritanopie" };
	UComboBoxString* CB = MakeDropdown(Container, LOCTEXT("Colourblind", "INDICATEURS CRITIQUES"), ColourblindOptions, S->GetColourblindMode());
	CB->OnSelectionChanged.AddDynamic(this, &USettingsWidget::OnColourblindChanged);

	UCheckBox* PauseInv = MakeToggle(Container, LOCTEXT("PauseInventory", "METTRE EN PAUSE L'INVENTAIRE"), S->GetPauseInventory());
	PauseInv->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnPauseInventoryChanged);

	UCheckBox* BF = MakeToggle(Container, LOCTEXT("BulbFlicker", "SCINTILLEMENT AMPOULE (MENUS)"), S->GetBulbFlickerMenus());
	BF->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnBulbFlickerChanged);

	UCheckBox* HB = MakeToggle(Container, LOCTEXT("HUDBreathing", "RESPIRATION DU HUD"), S->GetHUDBreathing());
	HB->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::OnHUDBreathingChanged);
}

void USettingsWidget::BuildControlsPage(UVerticalBox* Container)
{
	using namespace LamplighterUI;

	UTextBlock* Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ControlsHint"));
	Hint->SetText(LOCTEXT("ControlsHint",
		"Cliquez sur une action, puis appuyez sur une touche (ou un clic pour les actions de jeu). ÉCHAP annule."));
	Hint->SetFont(UIFont(13));
	Hint->SetColorAndOpacity(FSlateColor(Ash()));
	Hint->SetAutoWrapText(true);
	Container->AddChildToVerticalBox(Hint);
	ControlsHintText = Hint;

	// Three columns keep the nineteen actions inside the panel at 4:3 and 900p.
	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("RebindColumns"));
	if (UVerticalBoxSlot* ColumnsSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(Columns)))
	{
		ColumnsSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	TArray<UVerticalBox*> RebindColumns;
	for (int32 ColumnIndex = 0; ColumnIndex < 3; ++ColumnIndex)
	{
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			FName(*FString::Printf(TEXT("RebindColumn%d"), ColumnIndex)));
		if (UHorizontalBoxSlot* ColumnSlot = Columns->AddChildToHorizontalBox(Column))
		{
			ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ColumnSlot->SetPadding(FMargin(0.f, 0.f, ColumnIndex < 2 ? 16.f : 0.f, 0.f));
		}
		RebindColumns.Add(Column);
	}

	const TArray<ELamplighterInputAction> Actions = UInputBindingSubsystem::GetAllActions();
	const int32 RowsPerColumn = FMath::DivideAndRoundUp(Actions.Num(), RebindColumns.Num());
	for (int32 Index = 0; Index < Actions.Num(); ++Index)
	{
		MakeRebindRow(RebindColumns[Index / RowsPerColumn], Actions[Index]);
	}

	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("RebindFooter"));
	if (UVerticalBoxSlot* FooterSlot = Cast<UVerticalBoxSlot>(Container->AddChildToVerticalBox(Footer)))
	{
		FooterSlot->SetPadding(FMargin(0.f, 24.f, 0.f, 0.f));
	}

	UButton* ResetButton = MakeCompactButton(
		WidgetTree,
		TEXT("ResetBindingsButton"),
		LOCTEXT("ResetBindings", "RÉINITIALISER LES TOUCHES"),
		MonoFont(12));
	ResetButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleResetBindingsClicked);
	if (UHorizontalBoxSlot* ResetSlot = Footer->AddChildToHorizontalBox(ResetButton))
	{
		ResetSlot->SetVerticalAlignment(VAlign_Center);
	}

	UTextBlock* PersistNote = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RebindPersistNote"));
	PersistNote->SetText(LOCTEXT("RebindPersistNote", "Enregistré automatiquement."));
	PersistNote->SetFont(UIFont(12));
	PersistNote->SetColorAndOpacity(FSlateColor(Ash()));
	if (UHorizontalBoxSlot* NoteSlot = Footer->AddChildToHorizontalBox(PersistNote))
	{
		NoteSlot->SetPadding(FMargin(16.f, 0.f, 0.f, 0.f));
		NoteSlot->SetVerticalAlignment(VAlign_Center);
	}

	RefreshBindingLabels();

	if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(this))
	{
		if (!Bindings->OnBindingChanged.IsAlreadyBound(this, &USettingsWidget::HandleBindingChanged))
		{
			Bindings->OnBindingChanged.AddDynamic(this, &USettingsWidget::HandleBindingChanged);
		}
	}
}

UButton* USettingsWidget::MakeRebindRow(UVerticalBox* Column, const ELamplighterInputAction Action)
{
	using namespace LamplighterUI;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Column->AddChildToVerticalBox(Row)))
	{
		RowSlot->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
	}

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(UInputBindingSubsystem::GetActionLabel(Action));
	Label->SetFont(UIFont(13));
	Label->SetColorAndOpacity(FSlateColor(TextRest()));
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Label))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}

	UButton* KeyButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(),
		FName(*FString::Printf(TEXT("RebindButton%d"), static_cast<int32>(Action))));
	KeyButton->SetStyle(MakeButtonStyle());

	UTextBlock* KeyText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		FName(*FString::Printf(TEXT("RebindText%d"), static_cast<int32>(Action))));
	KeyText->SetFont(MonoFont(13));
	KeyText->SetColorAndOpacity(FSlateColor(Bone()));
	KeyText->SetJustification(ETextJustify::Center);
	KeyButton->SetContent(KeyText);

	USizeBox* KeySize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	KeySize->SetMinDesiredWidth(96.0f);
	KeySize->SetContent(KeyButton);
	if (UHorizontalBoxSlot* KeySlot = Row->AddChildToHorizontalBox(KeySize))
	{
		KeySlot->SetVerticalAlignment(VAlign_Center);
		KeySlot->SetHorizontalAlignment(HAlign_Right);
	}

	URebindKeyProxy* Proxy = NewObject<URebindKeyProxy>(this);
	Proxy->Owner = this;
	Proxy->Action = Action;
	RebindProxies.Add(Proxy);
	KeyButton->OnClicked.AddDynamic(Proxy, &URebindKeyProxy::HandleClicked);

	RebindKeyLabels.Add(Action, KeyText);
	return KeyButton;
}

void USettingsWidget::RefreshBindingLabels()
{
	const UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(this);
	if (!Bindings)
	{
		return;
	}

	for (const TPair<ELamplighterInputAction, TObjectPtr<UTextBlock>>& Pair : RebindKeyLabels)
	{
		if (Pair.Value)
		{
			Pair.Value->SetText(UInputBindingSubsystem::GetKeyLabel(Bindings->GetKey(Pair.Key)));
		}
	}
}

void USettingsWidget::DebugShowControlsPage(const int32 ActionIndex)
{
	ShowPage(3);
	if (ActionIndex >= 0)
	{
		const TArray<ELamplighterInputAction> Actions = UInputBindingSubsystem::GetAllActions();
		if (Actions.IsValidIndex(ActionIndex))
		{
			BeginRebind(Actions[ActionIndex]);
		}
	}
}

void USettingsWidget::BeginRebind(const ELamplighterInputAction Action)
{
	PendingRebindAction = Action;
	bListeningForRebind = true;

	if (ControlsHintText)
	{
		ControlsHintText->SetText(LOCTEXT("ControlsHint",
			"Cliquez sur une action, puis appuyez sur une touche (ou un clic pour les actions de jeu). ÉCHAP annule."));
		ControlsHintText->SetColorAndOpacity(FSlateColor(LamplighterUI::Ash()));
	}

	if (const TObjectPtr<UTextBlock>* Label = RebindKeyLabels.Find(Action); Label && *Label)
	{
		(*Label)->SetText(LOCTEXT("RebindWaiting", "APPUYEZ…"));
	}

	// Move focus off the clicked chip so the next key reaches NativeOnKeyDown directly.
	SetKeyboardFocus();
}

void USettingsWidget::CancelRebind()
{
	bListeningForRebind = false;
	RefreshBindingLabels();
}

void USettingsWidget::CompleteRebind(const FKey& Key)
{
	bool bApplied = false;
	if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(this))
	{
		bApplied = Bindings->SetKey(PendingRebindAction, Key);
	}

	if (!bApplied)
	{
		// Keep listening so the player can pick another key; explain why this one was refused.
		if (ControlsHintText)
		{
			ControlsHintText->SetText(LOCTEXT("RebindRejected",
				"Cette touche est réservée : elle ferait perdre un clic de jeu."));
			ControlsHintText->SetColorAndOpacity(FSlateColor(LamplighterUI::Rust()));
		}
		return;
	}

	bListeningForRebind = false;
	RefreshBindingLabels();
}

FReply USettingsWidget::NativeOnKeyDown(
	const FGeometry& InGeometry,
	const FKeyEvent& InKeyEvent)
{
	if (bListeningForRebind)
	{
		const FKey Key = InKeyEvent.GetKey();
		if (Key == EKeys::Escape)
		{
			CancelRebind();
			return FReply::Handled();
		}

		if (UInputBindingSubsystem::IsKeyAllowedForAction(PendingRebindAction, Key))
		{
			CompleteRebind(Key);
		}
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply USettingsWidget::NativeOnMouseButtonDown(
	const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent)
{
	// Jump/mine/place keep their mouse defaults and may be swapped back to a mouse button.
	// Raw hotkeys reject mouse keys, so a click there falls through to normal UI handling.
	if (bListeningForRebind
		&& UInputBindingSubsystem::IsEnhancedAction(PendingRebindAction))
	{
		const FKey Key = InMouseEvent.GetEffectingButton();
		if (UInputBindingSubsystem::IsKeyAllowedForAction(PendingRebindAction, Key))
		{
			CompleteRebind(Key);
		}
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void USettingsWidget::HandleResetBindingsClicked()
{
	bListeningForRebind = false;
	if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(this))
	{
		Bindings->ResetToDefaults();
	}
	RefreshBindingLabels();
}

void USettingsWidget::HandleBindingChanged(const ELamplighterInputAction Action, const FKey NewKey)
{
	// The chip that is waiting shows its prompt; it refreshes when the capture ends.
	if (!bListeningForRebind)
	{
		RefreshBindingLabels();
	}
}

void URebindKeyProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->BeginRebind(Action);
	}
}

void USettingsWidget::RefreshValues()
{
	// Values are bound at construction time; no-op.
}

// --- Handlers ---

void USettingsWidget::OnRenderDistanceChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetRenderDistance((int32)V); }
}

void USettingsWidget::OnWindStrengthChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetWindStrength(V); }
}

void USettingsWidget::OnFOVChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetFOV((int32)V); }
}

void USettingsWidget::OnMouseSensitivityChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetMouseSensitivity(V); }
}

void USettingsWidget::OnSubtitleSizeChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetSubtitleSize(V); }
}

void USettingsWidget::OnCameraShakeChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetCameraShake(V); }
}

void USettingsWidget::OnUITextScaleChanged(float V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetUITextScale(V); }
}

void USettingsWidget::OnFastLeavesChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetFastLeaves(V); }
}

void USettingsWidget::OnLeafParticlesChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetLeafParticles(V); }
}

void USettingsWidget::OnMotionBlurChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetMotionBlur(V); }
}

void USettingsWidget::OnGraphicsPresetChanged(FString Item, ESelectInfo::Type Type)
{
	if (bUpdatingGraphicsControls)
	{
		return;
	}

	UGameSettingsSubsystem* S = GetSettings();
	if (!S || !GraphicsPresetCombo)
	{
		return;
	}

	const int32 Index = GraphicsPresetCombo->GetSelectedIndex();
	if (Index < 0)
	{
		return;
	}

	S->SetGraphicsPreset(static_cast<ELamplighterGraphicsPreset>(FMath::Clamp(Index, 0, 2)));

	bUpdatingGraphicsControls = true;
	if (ResolutionScaleSlider)
	{
		ResolutionScaleSlider->SetValue(static_cast<float>(S->GetResolutionScale()));
	}
	bUpdatingGraphicsControls = false;
}

void USettingsWidget::OnResolutionScaleChanged(float V)
{
	if (bUpdatingGraphicsControls)
	{
		return;
	}

	UGameSettingsSubsystem* S = GetSettings();
	if (!S)
	{
		return;
	}

	S->SetResolutionScale(FMath::RoundToInt(V));

	bUpdatingGraphicsControls = true;
	if (GraphicsPresetCombo)
	{
		GraphicsPresetCombo->SetSelectedIndex(static_cast<int32>(S->GetGraphicsPreset()));
	}
	bUpdatingGraphicsControls = false;
}

void USettingsWidget::OnUpscalerChanged(FString Item, ESelectInfo::Type Type)
{
	if (bUpdatingGraphicsControls)
	{
		return;
	}

	UGameSettingsSubsystem* S = GetSettings();
	if (!S || !UpscalerCombo)
	{
		return;
	}

	const int32 Index = UpscalerCombo->GetSelectedIndex();
	if (!UpscalerIds.IsValidIndex(Index))
	{
		return;
	}

	const int32 Requested = UpscalerIds[Index];
	S->SetUpscaler(Requested);
	UpdateUpscalerNote(S->GetUpscaler());

	if (FrameGenerationToggle)
	{
		bUpdatingGraphicsControls = true;
		FrameGenerationToggle->SetIsChecked(S->GetFrameGeneration());
		bUpdatingGraphicsControls = false;
	}

	// The subsystem refuses an unavailable upscaler; resync the dropdown if that happened.
	if (S->GetUpscaler() != Requested)
	{
		bUpdatingGraphicsControls = true;
		UpscalerCombo->SetSelectedIndex(UpscalerIds.IndexOfByKey(S->GetUpscaler()));
		bUpdatingGraphicsControls = false;
	}
}

void USettingsWidget::OnFrameGenerationChanged(bool V)
{
	if (bUpdatingGraphicsControls)
	{
		return;
	}

	UGameSettingsSubsystem* S = GetSettings();
	if (!S)
	{
		return;
	}

	S->SetFrameGeneration(V);

	bUpdatingGraphicsControls = true;
	if (S->GetFrameGeneration() && UpscalerCombo)
	{
		UpscalerCombo->SetSelectedIndex(UpscalerIds.IndexOfByKey(1));
	}
	if (FrameGenerationToggle)
	{
		FrameGenerationToggle->SetIsChecked(S->GetFrameGeneration());
	}
	bUpdatingGraphicsControls = false;
	UpdateUpscalerNote(S->GetUpscaler());
}

void USettingsWidget::UpdateUpscalerNote(const int32 UpscalerId)
{
	if (!UpscalerNoteText)
	{
		return;
	}

	switch (UpscalerId)
	{
	case 1:
		UpscalerNoteText->SetText(LOCTEXT("UpscalerNoteDLSS",
			"DLSS actif : la qualité suit la résolution interne (100 % = DLAA). Plugin NVIDIA requis."));
		break;

	case 2:
		UpscalerNoteText->SetText(LOCTEXT("UpscalerNoteFSR",
			"FSR actif : la résolution interne choisit le mode de qualité. FSR 4 sur Radeon compatibles, FSR 3.1 sinon."));
		break;

	case 3:
		UpscalerNoteText->SetText(LOCTEXT("UpscalerNoteTAA",
			"TAA natif : environ 14 % plus rapide que TSR en 1440p natif, avec un aliasing et un ghosting plus marqués."));
		break;

	default:
		UpscalerNoteText->SetText(LOCTEXT("UpscalerNoteTSR",
			"TSR actif : la résolution interne reconstruit l'image en résolution native."));
		break;
	}
}

void USettingsWidget::OnSubtitlesChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetSubtitles(V); }
}

void USettingsWidget::OnPauseInventoryChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetPauseInventory(V); }
}

void USettingsWidget::OnBulbFlickerChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetBulbFlickerMenus(V); }
}

void USettingsWidget::OnHUDBreathingChanged(bool V)
{
	if (UGameSettingsSubsystem* S = GetSettings()) { S->SetHUDBreathing(V); }
}

void USettingsWidget::OnColourblindChanged(FString Item, ESelectInfo::Type Type)
{
	if (UGameSettingsSubsystem* S = GetSettings())
	{
		// Find index
		const TArray<FString> Options = { "Aucun", "Deutéranopie", "Protanopie", "Tritanopie" };
		for (int32 i = 0; i < Options.Num(); i++)
		{
			if (Options[i] == Item)
			{
				S->SetColourblindMode(i);
				break;
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
