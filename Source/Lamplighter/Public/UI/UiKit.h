// LAMPLIGHTER - shared native UI kit: framed panels, themed buttons, glyphs.
//
// Everything is built from UMG primitives and the Lamplighter palette; the only imported
// textures are the authored item/UI icons under Content/UI/Icons. This keeps the panels,
// buttons and header glyphs consistent without one-off Blueprint widgets.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UBorder;
class UButton;
class UTextBlock;
class UWidget;
class UWidgetTree;
namespace LamplighterUI
{
	/** Outer 1 px frame + inner surface. Add panel content to `Inner`. */
	struct LAMPLIGHTER_API FThemedPanel
	{
		UBorder* Frame = nullptr;
		UBorder* Inner = nullptr;
	};

	/** 1 px raised edge around an existing Surface panel. Returns the outer frame. */
	LAMPLIGHTER_API UBorder* FramePanel(UWidgetTree* Tree, UBorder* Panel, FName Name);

	/** Solid-fill button style with distinct normal/hover/pressed tints. */
	LAMPLIGHTER_API FButtonStyle MakeButtonStyle();

	/**
	 * Themed text button: sodium accent bar, optional 18 px icon and a mono/display label.
	 * `IconKey` resolves through LamplighterIcons (e.g. "ui_craft").
	 */
	LAMPLIGHTER_API UButton* MakeTextButton(
		UWidgetTree* Tree,
		FName Name,
		const FText& Label,
		const FSlateFontInfo& Font,
		FName IconKey = NAME_None);

	/** Square 30 px close button using the authored `ui_close` glyph, rust on hover. */
	LAMPLIGHTER_API UButton* MakeCloseButton(UWidgetTree* Tree, FName Name);

	/** Square text-glyph button (arrows, check, play, …). */
	LAMPLIGHTER_API UButton* MakeGlyphButton(
		UWidgetTree* Tree,
		FName Name,
		const FText& Glyph,
		const FSlateFontInfo& Font);

	/** Native book glyph (spine + cover + pages), 20 x 18 by default. */
	LAMPLIGHTER_API UWidget* MakeBookGlyph(UWidgetTree* Tree, FName Name, float Height = 18.0f);

	/** Compact square-ish chip used for list-row actions (`PRENDRE`). */
	LAMPLIGHTER_API UButton* MakeCompactButton(
		UWidgetTree* Tree,
		FName Name,
		const FText& Label,
		const FSlateFontInfo& Font,
		FName IconKey = NAME_None);

	/** Themed control styles for settings and HUD widgets. */
	LAMPLIGHTER_API FSliderStyle MakeSliderStyle();
	LAMPLIGHTER_API FCheckBoxStyle MakeCheckBoxStyle();
	LAMPLIGHTER_API FComboBoxStyle MakeComboBoxStyle();
	LAMPLIGHTER_API FProgressBarStyle MakeProgressBarStyle();
	LAMPLIGHTER_API FScrollBarStyle MakeScrollBarStyle();
	LAMPLIGHTER_API FEditableTextBoxStyle MakeTextBoxStyle(const FSlateFontInfo& Font);

	/** Native filter glyph (three decreasing bars). */
	LAMPLIGHTER_API UWidget* MakeFilterGlyph(UWidgetTree* Tree, FName Name);

	/** Mono kicker/heading helper. */
	LAMPLIGHTER_API UTextBlock* MakeHeading(
		UWidgetTree* Tree,
		FName Name,
		const FText& Text,
		const FSlateFontInfo& Font,
		const FLinearColor& Color);
}
