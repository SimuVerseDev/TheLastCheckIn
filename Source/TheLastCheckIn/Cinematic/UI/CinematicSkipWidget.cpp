#include "Cinematic/UI/CinematicSkipWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

void UCinematicSkipWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;

	UBorder* Box = WidgetTree->ConstructWidget<UBorder>();
	Box->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.45f));
	Box->SetPadding(FMargin(14.f, 8.f));

	UCanvasPanelSlot* BoxSlot = Canvas->AddChildToCanvas(Box);
	BoxSlot->SetAnchors(FAnchors(1.f, 1.f));
	BoxSlot->SetAlignment(FVector2D(1.f, 1.f));
	BoxSlot->SetPosition(FVector2D(-40.f, -40.f));
	BoxSlot->SetAutoSize(true);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Box->SetContent(Row);

	Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 14));
	Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.85f)));

	UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Label);
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));

	USizeBox* GaugeSize = WidgetTree->ConstructWidget<USizeBox>();
	GaugeSize->SetWidthOverride(80.f);
	GaugeSize->SetHeightOverride(6.f);

	UHorizontalBoxSlot* GaugeSlot = Row->AddChildToHorizontalBox(GaugeSize);
	GaugeSlot->SetVerticalAlignment(VAlign_Center);

	Gauge = WidgetTree->ConstructWidget<UProgressBar>();
	Gauge->SetFillColorAndOpacity(FLinearColor::White);
	Gauge->SetPercent(0.f);
	GaugeSize->SetContent(Gauge);
}

void UCinematicSkipWidget::SetPromptText(const FText& Text)
{
	if (Label)
	{
		Label->SetText(Text);
	}
}

void UCinematicSkipWidget::SetProgress(float Progress)
{
	if (Gauge)
	{
		Gauge->SetPercent(FMath::Clamp(Progress, 0.f, 1.f));
	}
}
