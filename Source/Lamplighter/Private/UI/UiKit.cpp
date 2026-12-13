#include "UI/UiKit.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "UI/IconLibrary.h"
#include "UI/LamplighterUIStyle.h"

namespace
{
	FSlateBrush SolidBrush(const FLinearColor& Color)
	{
		FSlateBrush Brush = *FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.TintColor = FSlateColor(Color);
		return Brush;
	}

	FButtonStyle SquareStyle(const FLinearColor& Normal, const FLinearColor& Hovered,
		const FLinearColor& Pressed)
	{
		FButtonStyle Style;
		Style.SetNormal(SolidBrush(Normal));
		Style.SetHovered(SolidBrush(Hovered));
		Style.SetPressed(SolidBrush(Pressed));
		Style.SetDisabled(SolidBrush(LamplighterUI::Ash() * 0.35f));
		Style.NormalPadding = FMargin(7.0f);
		Style.PressedPadding = FMargin(7.0f);
		return Style;
	}

	/** Authored steel plaque for primary actions; flat fallback if the PNG is missing. */
	FButtonStyle PlaqueButtonStyle()
	{
		FButtonStyle Style;

		if (UTexture2D* Texture = LamplighterIcons::GetPanel(TEXT("button_steel")))
		{
			const FVector2D ImageSize(
				static_cast<float>(Texture->GetSizeX()),
				static_cast<float>(Texture->GetSizeY()));

			auto StateBrush = [Texture, ImageSize](const FLinearColor& Tint)
			{
				FSlateBrush Brush;
				Brush.SetResourceObject(Texture);
				Brush.ImageSize = ImageSize;
				Brush.DrawAs = ESlateBrushDrawType::Box;
				Brush.Margin = FMargin(0.021f, 0.066f);
				Brush.TintColor = FSlateColor(Tint);
				return Brush;
			};

			Style.SetNormal(StateBrush(FLinearColor::White));
			Style.SetHovered(StateBrush(FLinearColor(1.25f, 1.22f, 1.15f)));
			Style.SetPressed(StateBrush(FLinearColor(1.20f, 0.95f, 0.70f)));
			Style.SetDisabled(StateBrush(FLinearColor(0.45f, 0.45f, 0.45f)));
		}
		else
		{
			Style = LamplighterUI::MakeButtonStyle();
		}

		Style.NormalPadding = FMargin(12.0f, 8.0f);
		Style.PressedPadding = FMargin(12.0f, 9.0f);
		return Style;
	}
}

UBorder* LamplighterUI::FramePanel(UWidgetTree* Tree, UBorder* Panel, const FName Name)
{
	if (!Tree || !Panel)
	{
		return Panel;
	}

	UBorder* Frame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
	Frame->SetBrushColor(Raised() * 0.9f);
	Frame->SetPadding(FMargin(1.0f));
	Frame->SetContent(Panel);
	return Frame;
}

FButtonStyle LamplighterUI::MakeButtonStyle()
{
	FButtonStyle Style;
	Style.SetNormal(SolidBrush(Surface() * 0.9f));
	Style.SetHovered(SolidBrush(Raised() * 0.95f));
	Style.SetPressed(SolidBrush(Sodium() * 0.32f));
	Style.SetDisabled(SolidBrush(Void() * 0.8f));
	Style.NormalPadding = FMargin(12.0f, 8.0f);
	Style.PressedPadding = FMargin(12.0f, 9.0f);
	return Style;
}

UButton* LamplighterUI::MakeTextButton(UWidgetTree* Tree, const FName Name,
	const FText& Label, const FSlateFontInfo& Font, const FName IconKey)
{
	if (!Tree)
	{
		return nullptr;
	}

	UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Button->SetStyle(PlaqueButtonStyle());

	UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), FName(*(Name.ToString() + TEXT("_Row"))));

	if (!IconKey.IsNone())
	{
		if (UTexture2D* Texture = LamplighterIcons::GetIcon(IconKey))
		{
			USizeBox* IconSize = Tree->ConstructWidget<USizeBox>(
				USizeBox::StaticClass(), FName(*(Name.ToString() + TEXT("_IconSize"))));
			IconSize->SetWidthOverride(18.0f);
			IconSize->SetHeightOverride(18.0f);
			UImage* Icon = Tree->ConstructWidget<UImage>(
				UImage::StaticClass(), FName(*(Name.ToString() + TEXT("_Icon"))));
			Icon->SetBrushFromTexture(Texture, false);
			Icon->SetColorAndOpacity(FLinearColor::White);
			IconSize->SetContent(Icon);
			if (UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconSize))
			{
				IconSlot->SetVerticalAlignment(VAlign_Center);
				IconSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
			}
		}
	}

	UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Label"))));
	Text->SetText(Label);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Bone()));
	if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(Text))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
		TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	Button->SetContent(Row);
	return Button;
}

UButton* LamplighterUI::MakeCloseButton(UWidgetTree* Tree, const FName Name)
{
	if (!Tree)
	{
		return nullptr;
	}

	UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Button->SetStyle(SquareStyle(Surface() * 0.55f, Rust() * 0.75f, Rust()));
	Button->SetToolTipText(FText::FromString(TEXT("Fermer")));

	if (UTexture2D* Texture = LamplighterIcons::GetIcon(TEXT("ui_close")))
	{
		USizeBox* IconSize = Tree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(), FName(*(Name.ToString() + TEXT("_Size"))));
		IconSize->SetWidthOverride(20.0f);
		IconSize->SetHeightOverride(20.0f);
		UImage* Icon = Tree->ConstructWidget<UImage>(
			UImage::StaticClass(), FName(*(Name.ToString() + TEXT("_Icon"))));
		Icon->SetBrushFromTexture(Texture, false);
		IconSize->SetContent(Icon);
		Button->SetContent(IconSize);
	}
	else
	{
		UTextBlock* Glyph = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Glyph"))));
		Glyph->SetText(FText::FromString(TEXT("×")));
		Glyph->SetFont(MonoFont(18));
		Glyph->SetColorAndOpacity(FSlateColor(Bone()));
		Button->SetContent(Glyph);
	}

	return Button;
}

UButton* LamplighterUI::MakeGlyphButton(UWidgetTree* Tree, const FName Name,
	const FText& Glyph, const FSlateFontInfo& Font)
{
	if (!Tree)
	{
		return nullptr;
	}

	UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Button->SetStyle(SquareStyle(Surface() * 0.7f, Raised(), Sodium() * 0.4f));

	UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Glyph"))));
	Text->SetText(Glyph);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Bone()));
	Text->SetJustification(ETextJustify::Center);
	Button->SetContent(Text);
	return Button;
}

FSlateBrush LamplighterUI::MakePanelBrush(const FName Key, const FMargin Margin,
	const FLinearColor Tint)
{
	if (UTexture2D* Texture = LamplighterIcons::GetPanel(Key))
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = FVector2D(
			static_cast<float>(Texture->GetSizeX()),
			static_cast<float>(Texture->GetSizeY()));
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.Margin = Margin;
		Brush.TintColor = FSlateColor(Tint);
		return Brush;
	}

	return SolidBrush(Surface());
}

void LamplighterUI::ApplyPanelSkin(UBorder* Panel, const FName Key, const FMargin Margin)
{
	if (!Panel)
	{
		return;
	}

	Panel->SetBrush(MakePanelBrush(Key, Margin));
	Panel->SetBrushColor(FLinearColor::White);
}

UButton* LamplighterUI::MakeCompactButton(UWidgetTree* Tree, const FName Name,
	const FText& Label, const FSlateFontInfo& Font, const FName IconKey)
{
	if (!Tree)
	{
		return nullptr;
	}

	UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	FButtonStyle Style = PlaqueButtonStyle();
	Style.NormalPadding = FMargin(9.0f, 4.0f);
	Style.PressedPadding = FMargin(9.0f, 5.0f);
	Button->SetStyle(Style);

	UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), FName(*(Name.ToString() + TEXT("_Row"))));

	if (!IconKey.IsNone())
	{
		if (UTexture2D* Texture = LamplighterIcons::GetIcon(IconKey))
		{
			USizeBox* IconSize = Tree->ConstructWidget<USizeBox>(
				USizeBox::StaticClass(), FName(*(Name.ToString() + TEXT("_IconSize"))));
			IconSize->SetWidthOverride(12.0f);
			IconSize->SetHeightOverride(12.0f);
			UImage* Icon = Tree->ConstructWidget<UImage>(
				UImage::StaticClass(), FName(*(Name.ToString() + TEXT("_Icon"))));
			Icon->SetBrushFromTexture(Texture, false);
			IconSize->SetContent(Icon);
			if (UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconSize))
			{
				IconSlot->SetVerticalAlignment(VAlign_Center);
				IconSlot->SetPadding(FMargin(0.0f, 0.0f, 7.0f, 0.0f));
			}
		}
	}

	UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Label"))));
	Text->SetText(Label);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Bone()));
	if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(Text))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}
	Button->SetContent(Row);
	return Button;
}

FSliderStyle LamplighterUI::MakeSliderStyle()
{
	FSliderStyle Style;
	Style.BarThickness = 3.0f;
	Style.NormalBarImage = SolidBrush(Ash() * 0.30f);
	Style.HoveredBarImage = SolidBrush(Ash() * 0.45f);
	Style.DisabledBarImage = SolidBrush(Ash() * 0.12f);

	auto Thumb = [](const FLinearColor& Color)
	{
		FSlateBrush Brush = SolidBrush(Color);
		Brush.ImageSize = FVector2D(9.0f, 15.0f);
		return Brush;
	};
	Style.NormalThumbImage = Thumb(Sodium() * 0.85f);
	Style.HoveredThumbImage = Thumb(Bone());
	Style.DisabledThumbImage = Thumb(Ash() * 0.4f);
	return Style;
}

FCheckBoxStyle LamplighterUI::MakeCheckBoxStyle()
{
	auto Box = [](const FLinearColor& Color)
	{
		FSlateBrush Brush = SolidBrush(Color);
		Brush.ImageSize = FVector2D(13.0f, 13.0f);
		return Brush;
	};

	FCheckBoxStyle Style;
	Style.CheckBoxType = ESlateCheckBoxType::CheckBox;
	Style.UncheckedImage = Box(Ash() * 0.42f);
	Style.UncheckedHoveredImage = Box(Ash() * 0.62f);
	Style.UncheckedPressedImage = Box(Sodium() * 0.35f);
	Style.CheckedImage = Box(Sodium() * 0.85f);
	Style.CheckedHoveredImage = Box(Sodium());
	Style.CheckedPressedImage = Box(Bone());
	Style.UndeterminedImage = Box(Ash() * 0.3f);
	Style.UndeterminedHoveredImage = Box(Ash() * 0.6f);
	Style.UndeterminedPressedImage = Box(Ash() * 0.8f);
	Style.Padding = FMargin(0.0f);
	return Style;
}

FComboBoxStyle LamplighterUI::MakeComboBoxStyle()
{
	FComboBoxStyle Style = FComboBoxStyle::GetDefault();
	FButtonStyle Button = MakeButtonStyle();
	Button.SetNormal(SolidBrush(Raised() * 0.75f));
	Button.SetHovered(SolidBrush(Raised()));
	Button.SetPressed(SolidBrush(Sodium() * 0.3f));
	Style.ComboButtonStyle.ButtonStyle = Button;

	if (const FSlateBrush* Arrow = FCoreStyle::Get().GetBrush(TEXT("Icons.ArrowDown")))
	{
		FSlateBrush ArrowBrush = *Arrow;
		ArrowBrush.TintColor = FSlateColor(Bone());
		Style.ComboButtonStyle.DownArrowImage = ArrowBrush;
	}
	Style.ComboButtonStyle.MenuBorderBrush = SolidBrush(Surface());
	Style.ComboButtonStyle.MenuBorderPadding = FMargin(1.0f);
	Style.ContentPadding = FMargin(12.0f, 8.0f);
	Style.MenuRowPadding = FMargin(8.0f, 4.0f);
	return Style;
}

FTableRowStyle LamplighterUI::MakeTableRowStyle()
{
	FTableRowStyle Style = FTableRowStyle::GetDefault();
	Style.EvenRowBackgroundBrush = SolidBrush(Surface() * 1.10f);
	Style.OddRowBackgroundBrush = SolidBrush(Surface() * 0.95f);
	Style.EvenRowBackgroundHoveredBrush = SolidBrush(Sodium() * 0.22f);
	Style.OddRowBackgroundHoveredBrush = SolidBrush(Sodium() * 0.22f);
	Style.ActiveBrush = SolidBrush(Sodium() * 0.30f);
	Style.ActiveHoveredBrush = SolidBrush(Sodium() * 0.38f);
	Style.InactiveBrush = SolidBrush(Surface());
	Style.InactiveHoveredBrush = SolidBrush(Raised());
	Style.SelectorFocusedBrush = SolidBrush(Sodium() * 0.28f);
	Style.TextColor = FSlateColor(Bone());
	Style.SelectedTextColor = FSlateColor(Bone());
	return Style;
}

FProgressBarStyle LamplighterUI::MakeProgressBarStyle()
{
	FProgressBarStyle Style;
	Style.BackgroundImage = SolidBrush(Ash() * 0.5f);
	Style.FillImage = SolidBrush(Sodium() * 0.85f);
	Style.MarqueeImage = SolidBrush(Sodium());
	return Style;
}

FScrollBarStyle LamplighterUI::MakeScrollBarStyle()
{
	FScrollBarStyle Style;
	Style.VerticalBackgroundImage = SolidBrush(Void() * 0.8f);
	Style.VerticalTopSlotImage = SolidBrush(Void() * 0.8f);
	Style.VerticalBottomSlotImage = SolidBrush(Void() * 0.8f);
	Style.NormalThumbImage = SolidBrush(Raised() * 0.9f);
	Style.HoveredThumbImage = SolidBrush(Sodium() * 0.7f);
	Style.DraggedThumbImage = SolidBrush(Sodium());
	Style.Thickness = 4.0f;
	return Style;
}

FEditableTextBoxStyle LamplighterUI::MakeTextBoxStyle(const FSlateFontInfo& Font)
{
	FEditableTextBoxStyle Style;
	Style.BackgroundImageNormal = SolidBrush(Surface() * 0.85f);
	Style.BackgroundImageHovered = SolidBrush(Raised() * 0.8f);
	Style.BackgroundImageFocused = SolidBrush(Raised());
	Style.BackgroundImageReadOnly = SolidBrush(Surface() * 0.6f);
	Style.Padding = FMargin(10.0f, 8.0f);
	Style.ForegroundColor = FSlateColor(Bone());
	Style.FocusedForegroundColor = FSlateColor(Bone());
	Style.ReadOnlyForegroundColor = FSlateColor(Ash());
	Style.SetFont(Font);
	Style.ScrollBarStyle = MakeScrollBarStyle();
	return Style;
}

UWidget* LamplighterUI::MakeBookGlyph(UWidgetTree* Tree, const FName Name, const float Height)
{
	if (!Tree)
	{
		return nullptr;
	}

	USizeBox* Box = Tree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), FName(*(Name.ToString() + TEXT("_Size"))));
	Box->SetWidthOverride(22.0f);
	Box->SetHeightOverride(Height + 2.0f);

	UBorder* Outline = Tree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), FName(*(Name.ToString() + TEXT("_Outline"))));
	Outline->SetBrushColor(Void());
	Outline->SetPadding(FMargin(1.0f));

	UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), FName(*(Name.ToString() + TEXT("_Row"))));

	auto AddBar = [&](const TCHAR* Suffix, const float Width, const FLinearColor& Color)
	{
		USizeBox* BarSize = Tree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(), FName(*(Name.ToString() + Suffix)));
		BarSize->SetWidthOverride(Width);
		BarSize->SetHeightOverride(Height);
		UBorder* Bar = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Bar->SetBrushColor(Color);
		BarSize->SetContent(Bar);
		Row->AddChildToHorizontalBox(BarSize);
	};
	AddBar(TEXT("_Spine"), 3.0f, Sodium() * 0.8f);
	AddBar(TEXT("_Cover"), 14.0f, Bone() * 0.8f);
	AddBar(TEXT("_Pages"), 3.0f, Bone() * 0.45f);

	Outline->SetContent(Row);
	Box->SetContent(Outline);
	return Box;
}

UWidget* LamplighterUI::MakeFilterGlyph(UWidgetTree* Tree, const FName Name)
{
	if (!Tree)
	{
		return nullptr;
	}

	UVerticalBox* Column = Tree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), Name);
	const float Widths[] = { 16.0f, 11.0f, 6.0f };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		USizeBox* BarSize = Tree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(), FName(*(Name.ToString() + FString::Printf(TEXT("_Bar%d"), Index))));
		BarSize->SetWidthOverride(Widths[Index]);
		BarSize->SetHeightOverride(2.0f);
		UBorder* Bar = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Bar->SetBrushColor(Bone() * 0.8f);
		BarSize->SetContent(Bar);
		if (UVerticalBoxSlot* Slot = Column->AddChildToVerticalBox(BarSize))
		{
			Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 3.0f));
			Slot->SetHorizontalAlignment(HAlign_Center);
		}
	}
	return Column;
}

UTextBlock* LamplighterUI::MakeHeading(UWidgetTree* Tree, const FName Name,
	const FText& Text, const FSlateFontInfo& Font, const FLinearColor& Color)
{
	if (!Tree)
	{
		return nullptr;
	}
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
	Label->SetText(Text);
	Label->SetFont(Font);
	Label->SetColorAndOpacity(FSlateColor(Color));
	return Label;
}
