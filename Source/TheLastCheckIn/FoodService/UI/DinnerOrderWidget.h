#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "FoodService/Data/DiningTypes.h"
#include "DinnerOrderWidget.generated.h"

class AGuestScheduleManager;
class UFoodOrderSubsystem;
class UGameClockSubsystem;
class UReputationHUDSubsystem;
class UTextBlock;
class UVerticalBox;

// 석식 시간 중 접수된 주문만 표시한다. 주문과 시계 이벤트로 갱신한다.
UCLASS(meta = (DisableNativeTick))
class THELASTCHECKIN_API UDinnerOrderWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    explicit UDinnerOrderWidget(const FObjectInitializer& ObjectInitializer);

    void SetScheduleManager(AGuestScheduleManager* InManager);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_OrderCount;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> OrdersBox;

    UPROPERTY(EditDefaultsOnly, Category = "Dining|Style")
    FSlateFontInfo OrderFont;

    UPROPERTY(EditDefaultsOnly, Category = "Dining|Style")
    FLinearColor NormalTextColor = FLinearColor(0.84f, 0.84f, 0.82f, 1.0f);

    UPROPERTY(EditDefaultsOnly, Category = "Dining|Style")
    FLinearColor AccentColor = FLinearColor(0.74f, 0.62f, 0.40f, 1.0f);

    UPROPERTY(EditDefaultsOnly, Category = "Dining|Style")
    FLinearColor UrgentColor = FLinearColor(0.90f, 0.30f, 0.25f, 1.0f);

private:
    UFUNCTION()
    void RefreshOrders();

    UFUNCTION()
    void HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds);

    void HandleHUDVisibilityChanged(bool bVisible);
    void RebuildRows();
    void RefreshTimeTexts();
    UTextBlock* CreateText(const FText& Text);

    UPROPERTY(Transient)
    TWeakObjectPtr<AGuestScheduleManager> ScheduleManager;

    UPROPERTY(Transient)
    TObjectPtr<UFoodOrderSubsystem> Orders;

    UPROPERTY(Transient)
    TObjectPtr<UGameClockSubsystem> Clock;

    UPROPERTY(Transient)
    TObjectPtr<UReputationHUDSubsystem> HUDSubsystem;

    UPROPERTY(Transient)
    TMap<FGuid, TObjectPtr<UTextBlock>> TimeTexts;

    TArray<FDinnerOrderUIData> DisplayOrders;
    TMap<FGuid, int32> DisplayedMinutes;
};
