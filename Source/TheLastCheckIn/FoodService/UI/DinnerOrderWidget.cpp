#include "FoodService/UI/DinnerOrderWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/Reputation/UI/ReputationHUDSubsystem.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Engine/World.h"
#include "FoodService/GuestDiningComponent.h"
#include "FoodService/Orders/FoodOrderSubsystem.h"
#include "Guests/GuestCharacter.h"
#include "Guests/Schedule/GuestScheduleManager.h"
#include "Styling/CoreStyle.h"

UDinnerOrderWidget::UDinnerOrderWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    OrderFont = FCoreStyle::GetDefaultFontStyle("Regular", 14);
}

void UDinnerOrderWidget::SetScheduleManager(AGuestScheduleManager* InManager)
{
    ScheduleManager = InManager;
}

void UDinnerOrderWidget::NativeConstruct()
{
    Super::NativeConstruct();
    SetVisibility(ESlateVisibility::Collapsed);

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    Orders = World->GetSubsystem<UFoodOrderSubsystem>();
    Clock = World->GetSubsystem<UGameClockSubsystem>();
    HUDSubsystem = World->GetSubsystem<UReputationHUDSubsystem>();

    if (Orders)
    {
        Orders->OnOrdersChanged.AddUniqueDynamic(this, &ThisClass::RefreshOrders);
    }
    if (Clock)
    {
        Clock->OnTimeAdvanced.AddUniqueDynamic(this, &ThisClass::HandleTimeAdvanced);
    }
    if (HUDSubsystem)
    {
        HUDSubsystem->OnHUDVisibilityChanged.AddUObject(this, &ThisClass::HandleHUDVisibilityChanged);
    }

    RefreshOrders();
}

void UDinnerOrderWidget::NativeDestruct()
{
    if (Orders)
    {
        Orders->OnOrdersChanged.RemoveDynamic(this, &ThisClass::RefreshOrders);
    }
    if (Clock)
    {
        Clock->OnTimeAdvanced.RemoveDynamic(this, &ThisClass::HandleTimeAdvanced);
    }
    if (HUDSubsystem)
    {
        HUDSubsystem->OnHUDVisibilityChanged.RemoveAll(this);
    }
    if (OrdersBox)
    {
        OrdersBox->ClearChildren();
    }

    TimeTexts.Reset();
    DisplayedMinutes.Reset();
    DisplayOrders.Reset();
    Orders = nullptr;
    Clock = nullptr;
    HUDSubsystem = nullptr;
    Super::NativeDestruct();
}

void UDinnerOrderWidget::HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds)
{
    RefreshOrders();
}

void UDinnerOrderWidget::HandleHUDVisibilityChanged(bool bVisible)
{
    RefreshOrders();
}

void UDinnerOrderWidget::RefreshOrders()
{
    const AGuestScheduleManager* Manager = ScheduleManager.Get();
    if (!IsValid(Manager) || !IsValid(Orders.Get()) || !IsValid(Clock.Get())
        || !OrdersBox || !Text_OrderCount)
    {
        SetVisibility(ESlateVisibility::Collapsed);
        return;
    }

    // 다른 HUD가 숨겨지거나 석식 시간이 끝나면 주문창도 숨긴다.
    const bool bHUDVisible = !HUDSubsystem || HUDSubsystem->IsHUDVisible();
    if (!bHUDVisible || !Manager->IsDinnerTime(Clock->GetTotalGameSeconds()))
    {
        SetVisibility(ESlateVisibility::Collapsed);
        return;
    }

    TArray<FDinnerOrderUIData> NewOrders;
    for (const FFoodOrderRecord& Order : Orders->GetOpenOrders())
    {
        if (Order.Service != EFoodOrderService::Restaurant
            || Order.State != EFoodOrderState::Accepted)
        {
            continue;
        }

        const AGuestCharacter* Guest = Order.Guest.Get();
        const UGuestDiningComponent* Dining = IsValid(Guest) ? Guest->GetDiningComponent() : nullptr;
        FDinnerOrderUIData Data;
        if (IsValid(Dining) && Dining->GetDinnerOrderUIData(Order.OrderId, Data))
        {
            NewOrders.Add(MoveTemp(Data));
        }
    }

    // 같은 테이블을 모으고 L, R 순서로 표시한다.
    NewOrders.Sort([](const FDinnerOrderUIData& A, const FDinnerOrderUIData& B)
    {
        if (A.TableNumber != B.TableNumber)
        {
            return A.TableNumber < B.TableNumber;
        }
        if (A.SeatSide != B.SeatSide)
        {
            return static_cast<uint8>(A.SeatSide) < static_cast<uint8>(B.SeatSide);
        }
        return A.OrderId.ToString() < B.OrderId.ToString();
    });

    bool bRebuild = NewOrders.Num() != DisplayOrders.Num();
    if (!bRebuild)
    {
        for (int32 Index = 0; Index < NewOrders.Num(); ++Index)
        {
            const FDinnerOrderUIData& NewOrder = NewOrders[Index];
            const FDinnerOrderUIData& OldOrder = DisplayOrders[Index];
            if (NewOrder.OrderId != OldOrder.OrderId
                || NewOrder.TableNumber != OldOrder.TableNumber
                || NewOrder.SeatSide != OldOrder.SeatSide
                || !NewOrder.MenuName.EqualTo(OldOrder.MenuName))
            {
                bRebuild = true;
                break;
            }
        }
    }

    DisplayOrders = MoveTemp(NewOrders);
    if (bRebuild)
    {
        RebuildRows();
    }
    if (DisplayOrders.IsEmpty())
    {
        SetVisibility(ESlateVisibility::Collapsed);
        return;
    }

    RefreshTimeTexts();
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

UTextBlock* UDinnerOrderWidget::CreateText(const FText& Text)
{
    UTextBlock* TextBlock = WidgetTree->ConstructWidget<UTextBlock>();
    TextBlock->SetText(Text);
    TextBlock->SetFont(OrderFont);
    TextBlock->SetColorAndOpacity(FSlateColor(NormalTextColor));
    return TextBlock;
}

void UDinnerOrderWidget::RebuildRows()
{
    // 주문 구성이 바뀔 때만 행을 다시 만든다.
    OrdersBox->ClearChildren();
    TimeTexts.Reset();
    DisplayedMinutes.Reset();
    Text_OrderCount->SetText(FText::Format(
        NSLOCTEXT("DinnerOrders", "OrderCount", "{0}건"),
        FText::AsNumber(DisplayOrders.Num())));

    int32 PreviousTableNumber = INDEX_NONE;
    bool bFirstTable = true;
    for (const FDinnerOrderUIData& Order : DisplayOrders)
    {
        if (bFirstTable || Order.TableNumber != PreviousTableNumber)
        {
            const FText TableText = Order.TableNumber > 0
                ? FText::Format(NSLOCTEXT("DinnerOrders", "TableNumber", "{0}번 테이블"),
                    FText::AsNumber(Order.TableNumber))
                : NSLOCTEXT("DinnerOrders", "UnassignedTable", "테이블 미지정");
            UTextBlock* Header = CreateText(TableText);
            Header->SetColorAndOpacity(FSlateColor(AccentColor));
            FSlateFontInfo HeaderFont = OrderFont;
            HeaderFont.Size += 1;
            Header->SetFont(HeaderFont);
            UVerticalBoxSlot* HeaderSlot = OrdersBox->AddChildToVerticalBox(Header);
            HeaderSlot->SetPadding(FMargin(0.0f, bFirstTable ? 0.0f : 10.0f, 0.0f, 5.0f));
            PreviousTableNumber = Order.TableNumber;
            bFirstTable = false;
        }

        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        OrdersBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 2.0f));

        FText SideText = NSLOCTEXT("DinnerOrders", "UnassignedSide", "미지정");
        if (Order.SeatSide == EDiningSeatSide::Left)
        {
            SideText = NSLOCTEXT("DinnerOrders", "LeftSide", "L");
        }
        else if (Order.SeatSide == EDiningSeatSide::Right)
        {
            SideText = NSLOCTEXT("DinnerOrders", "RightSide", "R");
        }

        UTextBlock* Side = CreateText(SideText);
        Side->SetMinDesiredWidth(44.0f);
        Row->AddChildToHorizontalBox(Side)->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

        UTextBlock* Menu = CreateText(Order.MenuName.IsEmpty()
            ? NSLOCTEXT("DinnerOrders", "UnassignedMenu", "메뉴 미지정") : Order.MenuName);
        Menu->SetAutoWrapText(true);
        UHorizontalBoxSlot* MenuSlot = Row->AddChildToHorizontalBox(Menu);
        MenuSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        MenuSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

        UTextBlock* Time = CreateText(FText::GetEmpty());
        Time->SetMinDesiredWidth(85.0f);
        Time->SetJustification(ETextJustify::Right);
        Row->AddChildToHorizontalBox(Time);
        TimeTexts.Add(Order.OrderId, Time);
    }
}

void UDinnerOrderWidget::RefreshTimeTexts()
{
    for (const FDinnerOrderUIData& Order : DisplayOrders)
    {
        const TObjectPtr<UTextBlock>* FoundText = TimeTexts.Find(Order.OrderId);
        if (!FoundText || !IsValid(FoundText->Get()))
        {
            continue;
        }

        // 화면에 표시되는 분이 바뀔 때만 텍스트를 갱신한다.
        const int32 Minutes = Order.bWaitTimePaused
            ? -1 : FMath::CeilToInt(Order.RemainingGameSeconds / 60.0);
        const int32* PreviousMinutes = DisplayedMinutes.Find(Order.OrderId);
        if (PreviousMinutes && *PreviousMinutes == Minutes)
        {
            continue;
        }

        UTextBlock* Time = FoundText->Get();
        if (Order.bWaitTimePaused)
        {
            Time->SetText(NSLOCTEXT("DinnerOrders", "TutorialTime", "튜토리얼"));
            Time->SetColorAndOpacity(FSlateColor(NormalTextColor));
        }
        else
        {
            Time->SetText(FText::Format(
                NSLOCTEXT("DinnerOrders", "RemainingMinutes", "{0}분 남음"), FText::AsNumber(Minutes)));
            Time->SetColorAndOpacity(FSlateColor(
                Minutes <= 5 ? UrgentColor : Minutes <= 15 ? AccentColor : NormalTextColor));
        }
        DisplayedMinutes.Add(Order.OrderId, Minutes);
    }
}
