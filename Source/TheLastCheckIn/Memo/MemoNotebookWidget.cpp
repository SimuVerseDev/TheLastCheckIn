#include "Memo/MemoNotebookWidget.h"
#include "Memo/MemoNotebookActor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"

UMemoNotebookWidget::UMemoNotebookWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UFont> FontAsset(
        TEXT("/Game/Desktop/Fonts/NanumSonPyeonJiCe_Font.NanumSonPyeonJiCe_Font"));
    KoreanFont = FontAsset.Object;
}

TSharedRef<SWidget> UMemoNotebookWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NotebookRoot"));
        WidgetTree->RootWidget = Root;
        UCanvasPanel* Details = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MemoDetails"));
        MemoDetails = Details;
        UCanvasPanelSlot* DetailsSlot = Root->AddChildToCanvas(Details);
        DetailsSlot->SetAnchors(FAnchors(0, 0, 1, 1));
        DetailsSlot->SetOffsets(FMargin(0));
        UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
        Blur->SetBlurStrength(8.0f);
        UCanvasPanelSlot* BlurSlot = Details->AddChildToCanvas(Blur);
        BlurSlot->SetAnchors(FAnchors(0, 0, 1, 1));
        BlurSlot->SetOffsets(FMargin(0));

        UBorder* Page = WidgetTree->ConstructWidget<UBorder>();
        Page->SetBrushColor(FLinearColor::Transparent);
        Page->SetPadding(FMargin(40));
        UCanvasPanelSlot* PageSlot = Details->AddChildToCanvas(Page);
        PageSlot->SetAnchors(FAnchors(0.18f, 0.12f, 0.82f, 0.88f));
        PageSlot->SetOffsets(FMargin(0));
        UVerticalBox* Contents = WidgetTree->ConstructWidget<UVerticalBox>();
        Page->SetContent(Contents);
        TXT_Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TXT_Title"));
        TXT_Title->SetFont(FSlateFontInfo(KoreanFont, 30));
        TXT_Title->SetColorAndOpacity(FSlateColor(FLinearColor(0.09f, 0.07f, 0.04f)));
        TXT_Title->SetAutoWrapText(true);
        Contents->AddChildToVerticalBox(TXT_Title)->SetPadding(FMargin(0, 0, 0, 24));
        Scroll_Body = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Scroll_Body"));
        Contents->AddChildToVerticalBox(Scroll_Body)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        TXT_Body = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TXT_Body"));
        TXT_Body->SetFont(FSlateFontInfo(KoreanFont, 24));
        TXT_Body->SetColorAndOpacity(FSlateColor(FLinearColor(0.09f, 0.07f, 0.04f)));
        TXT_Body->SetAutoWrapText(true);
        Scroll_Body->AddChild(TXT_Body);
        BTN_Back = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("BTN_Back"));
        UTextBlock* Hint = WidgetTree->ConstructWidget<UTextBlock>();
        Hint->SetFont(FSlateFontInfo(KoreanFont, 18));
        Hint->SetText(NSLOCTEXT("MemoNotebook", "BackHint", "돌아가기  [E / Esc / 우클릭]"));
        BTN_Back->SetContent(Hint);
        Contents->AddChildToVerticalBox(BTN_Back)->SetPadding(FMargin(0, 24, 0, 0));
    }
    return Super::RebuildWidget();
}

void UMemoNotebookWidget::InitializeNotebook(AMemoNotebookActor* Notebook)
{
    NotebookReference = Notebook;
}

void UMemoNotebookWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (BTN_Back) BTN_Back->OnClicked.AddUniqueDynamic(this, &ThisClass::ExitReader);
}

void UMemoNotebookWidget::NativeDestruct()
{
    if (BTN_Back) BTN_Back->OnClicked.RemoveDynamic(this, &ThisClass::ExitReader);
    NotebookReference.Reset();
    Super::NativeDestruct();
}

void UMemoNotebookWidget::ExitReader()
{
    if (AMemoNotebookActor* Notebook = NotebookReference.Get()) Notebook->CloseReader();
}

FReply UMemoNotebookWidget::NativeOnPreviewKeyDown(
    const FGeometry& Geometry, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();

    if (Key == EKeys::E || Key == EKeys::Escape)
    {
        if (!Event.IsRepeat())
        {
            ExitReader();
        }
        return FReply::Handled();
    }

    if (Key == EKeys::Left || Key == EKeys::Right)
    {
        if (!Event.IsRepeat())
        {
            if (AMemoNotebookActor* Notebook =
                NotebookReference.Get())
            {
                Notebook->TurnPage(
                    Key == EKeys::Right ? 1 : -1);
            }
        }
        return FReply::Handled();
    }

    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply UMemoNotebookWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() == EKeys::RightMouseButton)
    {
        ExitReader();
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geometry, Event);
}
