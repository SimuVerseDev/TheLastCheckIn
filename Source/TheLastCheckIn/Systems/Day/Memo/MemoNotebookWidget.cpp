#include "Systems/Day/Memo/MemoNotebookWidget.h"
#include "Systems/Day/Memo/MemoNotebookActor.h"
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
#include "Styling/SlateTypes.h"

UMemoNotebookWidget::UMemoNotebookWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UFont> FontAsset(
        TEXT("/Game/Systems/Day/Desktop/Fonts/NanumSonPyeonJiCe_Font.NanumSonPyeonJiCe_Font"));
    KoreanFont = FontAsset.Object;
    static ConstructorHelpers::FObjectFinder<UFont> InterfaceFontAsset(
    TEXT("/Game/Systems/Day/Desktop/Fonts/Pretendard-Regular_Font.Pretendard-Regular_Font"));

    InterfaceFont = InterfaceFontAsset.Object;
}

TSharedRef<SWidget> UMemoNotebookWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        UCanvasPanel* Root =
            WidgetTree->ConstructWidget<UCanvasPanel>();

        WidgetTree->RootWidget = Root;

        UCanvasPanel* Details =
            WidgetTree->ConstructWidget<UCanvasPanel>(
                UCanvasPanel::StaticClass(), TEXT("MemoDetails"));

        MemoDetails = Details;

        // 캔버스에 위젯을 배치하는 공통 함수입니다.
        auto Place = [](
            UCanvasPanel* Parent,
            UWidget* Child,
            FAnchors Anchors,
            FMargin Offsets)
        {
            UCanvasPanelSlot* Slot = Parent->AddChildToCanvas(Child);
            Slot->SetAnchors(Anchors);
            Slot->SetOffsets(Offsets);
            return Slot;
        };

        Place(Root, Details,
            FAnchors(0, 0, 1, 1), FMargin(0));

        // 전체 화면 블러
        UBackgroundBlur* Blur =
            WidgetTree->ConstructWidget<UBackgroundBlur>();

        Blur->SetBlurStrength(8.0f);
        Blur->SetVisibility(ESlateVisibility::HitTestInvisible);

        Place(Details, Blur,
            FAnchors(0, 0, 1, 1), FMargin(0));

        // 글자 생성
        auto MakeText = [&](FName Name, UFont* Font, int32 Size)
        {
            UTextBlock* Text =
                WidgetTree->ConstructWidget<UTextBlock>(
                    UTextBlock::StaticClass(), Name);

            Text->SetFont(FSlateFontInfo(Font, Size));
            Text->SetColorAndOpacity(
                FSlateColor(FLinearColor::White));

            Text->SetAutoWrapText(true);
            return Text;
        };

        // 페이지 한 면 생성: 흰 테두리 + 안쪽 여백
        auto MakePage = [&](FAnchors Anchors)
        {
            UCanvasPanel* Frame =
                WidgetTree->ConstructWidget<UCanvasPanel>();

            Place(Details, Frame, Anchors, FMargin(0));

            auto AddLine = [&](FAnchors LineAnchors, FMargin Offsets)
            {
                UBorder* Line =
                    WidgetTree->ConstructWidget<UBorder>();

                Line->SetBrushColor(FLinearColor::White);
                Line->SetVisibility(
                    ESlateVisibility::HitTestInvisible);

                Place(Frame, Line, LineAnchors, Offsets);
            };

            // 위 / 아래 / 왼쪽 / 오른쪽 테두리
            AddLine(FAnchors(0, 0, 1, 0), FMargin(0, 0, 0, 1));
            AddLine(FAnchors(0, 1, 1, 1), FMargin(0, -1, 0, 1));
            AddLine(FAnchors(0, 0, 0, 1), FMargin(0, 0, 1, 0));
            AddLine(FAnchors(1, 0, 1, 1), FMargin(-1, 0, 1, 0));

            UCanvasPanel* Inner =
                WidgetTree->ConstructWidget<UCanvasPanel>();

            Place(Frame, Inner,
                FAnchors(0, 0, 1, 1), FMargin(24));

            return Inner;
        };

        // 페이지 위치: 화면 비율 기준
        UCanvasPanel* LeftPage =
            MakePage(FAnchors(0.17f, 0.07f, 0.49f, 0.89f));

        UCanvasPanel* RightPage =
            MakePage(FAnchors(0.51f, 0.07f, 0.83f, 0.89f));

        // 제목은 왼쪽 페이지 위에 표시
        TXT_Title = MakeText(TEXT("TXT_Title"), KoreanFont, 45);

        Place(LeftPage, TXT_Title,
            FAnchors(0, 0, 1, 0), FMargin(0, 0, 0, 56));

        // 왼쪽 본문
        Scroll_Body =
            WidgetTree->ConstructWidget<UScrollBox>(
                UScrollBox::StaticClass(), TEXT("Scroll_Body"));

        Place(LeftPage, Scroll_Body,
            FAnchors(0, 0, 1, 1), FMargin(0, 64, 0, 40));

        TXT_Body = MakeText(TEXT("TXT_Body"), KoreanFont, 40);
        Scroll_Body->AddChild(TXT_Body);

        // 오른쪽 본문
        RightScroll =
            WidgetTree->ConstructWidget<UScrollBox>();

        Place(RightPage, RightScroll,
            FAnchors(0, 0, 1, 1), FMargin(0, 64, 0, 40));

        RightBodyText =
            MakeText(TEXT("RightBodyText"), KoreanFont, 40);

        RightScroll->AddChild(RightBodyText);

        // 페이지 번호: 각 페이지의 오른쪽 아래
        auto AddPageNumber = [&](UCanvasPanel* Parent, FName Name)
        {
            UTextBlock* Text = MakeText(Name, InterfaceFont, 16);
            Text->SetAutoWrapText(false);
            Text->SetJustification(ETextJustify::Right);

            UCanvasPanelSlot* Slot = Place(
                Parent, Text,
                FAnchors(1, 1),
                FMargin(0, 0, 120, 28));

            Slot->SetAlignment(FVector2D(1, 1));
            return Text;
        };

        LeftPageText =
            AddPageNumber(LeftPage, TEXT("LeftPageText"));

        RightPageText =
            AddPageNumber(RightPage, TEXT("RightPageText"));

        // 돌아가기: 왼쪽 아래, 배경 없는 버튼
        BTN_Back = WidgetTree->ConstructWidget<UButton>(
            UButton::StaticClass(), TEXT("BTN_Back"));

        FButtonStyle BackStyle = BTN_Back->GetStyle();
        BackStyle.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
        BackStyle.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
        BackStyle.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
        BackStyle.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
        BTN_Back->SetStyle(BackStyle);

        UTextBlock* Hint =
            MakeText(TEXT("BackHint"), InterfaceFont, 18);

        Hint->SetAutoWrapText(false);
        Hint->SetText(NSLOCTEXT(
            "MemoNotebook", "BackOnly",
            "돌아가기  [E / Esc]"));

        BTN_Back->SetContent(Hint);

        UCanvasPanelSlot* BackSlot = Place(
            Details, BTN_Back,
            FAnchors(0.04f, 0.95f),
            FMargin(0));

        BackSlot->SetAutoSize(true);
        BackSlot->SetAlignment(FVector2D(0, 1));

        // 조작 안내
        UTextBlock* Controls =
            MakeText(TEXT("ControlsHint"), InterfaceFont, 16);

        Controls->SetAutoWrapText(false);
        Controls->SetJustification(ETextJustify::Right);
        Controls->SetText(NSLOCTEXT(
            "MemoNotebook", "Controls",
            "← / → 페이지 이동    우클릭: 수첩 닫기"));

        UCanvasPanelSlot* ControlsSlot = Place(
            Details, Controls,
            FAnchors(0.96f, 0.95f),
            FMargin(0));

        ControlsSlot->SetAutoSize(true);
        ControlsSlot->SetAlignment(FVector2D(1, 1));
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

FReply UMemoNotebookWidget::NativeOnPreviewMouseButtonDown(
    const FGeometry& Geometry,
    const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() == EKeys::RightMouseButton)
    {
        if (AMemoNotebookActor* Notebook = NotebookReference.Get())
        {
            Notebook->CloseNotebook();
        }

        return FReply::Handled();
    }

    return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

bool UMemoNotebookWidget::DisplaySpread(
    const FText& Title,
    const FText& LeftBody,
    const FText& RightBody,
    int32 LeftPageNumber,
    bool bHasRightPage)
{
    if (!RightBodyText || !LeftPageText ||
        !RightPageText || !RightScroll)
    {
        return false;
    }

    // 기존 메모 표시 기능으로 왼쪽 본문과 제목을 설정합니다.
    if (!DisplayMemo(Title, LeftBody))
    {
        return false;
    }

    RightBodyText->SetText(
        bHasRightPage ? RightBody : FText::GetEmpty());

    RightScroll->ScrollToStart();

    LeftPageText->SetText(FText::Format(
        NSLOCTEXT("MemoNotebook", "PageNumber", "{0}Page"),
        FText::AsNumber(LeftPageNumber)));

    RightPageText->SetText(
        bHasRightPage
            ? FText::Format(
                NSLOCTEXT("MemoNotebook", "PageNumber", "{0}Page"),
                FText::AsNumber(LeftPageNumber + 1))
            : FText::GetEmpty());

    return true;
}
