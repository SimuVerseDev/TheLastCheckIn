#include "FoodService/DinnerOrderInteractionComponent.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Core/Interaction/PlayerInteractionComponent.h"
#include "Core/UI/UILayers.h"
#include "Engine/World.h"
#include "FoodService/Data/DiningTypes.h"
#include "FoodService/GuestDiningComponent.h"
#include "FoodService/Data/FoodDefinition.h"
#include "FoodService/Orders/FoodOrderSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Guests/GuestCharacter.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "InputCoreTypes.h"
#include "Systems/Day/Phone/UI/PhoneSubtitleWidget.h"

UDinnerOrderInteractionComponent::UDinnerOrderInteractionComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

UCameraComponent* UDinnerOrderInteractionComponent::FindOrderCamera() const
{
    AActor* Owner = GetOwner();
    if (!IsValid(Owner))
    {
        return nullptr;
    }

    UCameraComponent* Result = nullptr;

    TInlineComponentArray<UCameraComponent*> Cameras(Owner);
    for (UCameraComponent* Camera : Cameras)
    {
        if (!IsValid(Camera) || !Camera->ComponentHasTag(CameraTag))
        {
            continue;
        }

        // 같은 태그가 여러 카메라에 붙어 있으면 시작하지 않는다.
        if (Result)
        {
            return nullptr;
        }

        Result = Camera;
    }

    return Result;
}

bool UDinnerOrderInteractionComponent::CanStart(AActor* Interactor) const
{
    const AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    const APawn* Pawn = Cast<APawn>(Interactor);

    const APlayerController* PC = Pawn
        ? Cast<APlayerController>(Pawn->GetController())
        : nullptr;

    if (IsPlaying()
        || !GetWorld()
        || !IsValid(Guest)
        || Guest->IsActorBeingDestroyed()
        || !IsValid(Pawn)
        || Pawn->IsActorBeingDestroyed()
        || Pawn->GetWorld() != GetWorld()
        || !IsValid(PC)
        || !PC->IsLocalController()
        || !PC->PlayerCameraManager)
    {
        return false;
    }

    // 전화, 다른 카메라 연출, 마우스를 사용하는 화면과 겹치지 않게 한다.
    if (PC->GetViewTarget() != Pawn
        || PC->IsMoveInputIgnored()
        || PC->IsLookInputIgnored()
        || PC->bShowMouseCursor)
    {
        return false;
    }

    const UHotelPhaseSubsystem* CurrentPhase =
        GetWorld()->GetSubsystem<UHotelPhaseSubsystem>();

    if (CurrentPhase
        && CurrentPhase->GetCurrentPhase() == EHotelPhase::Settlement)
    {
        return false;
    }

    // 물건을 들거나 다른 상호작용을 하는 중에는 시작하지 않는다.
    const UHKCarryComponent* Carry =
        Pawn->FindComponentByClass<UHKCarryComponent>();

    if (Carry && Carry->IsCarrying())
    {
        return false;
    }

    UPlayerInteractionComponent* Interaction =
        Pawn->FindComponentByClass<UPlayerInteractionComponent>();

    if (Interaction && Interaction->HasActiveInteraction())
    {
        return false;
    }

    const UGuestDiningComponent* Dining = Guest->GetDiningComponent();

    return IsValid(Dining)
        && Dining->CanTakeDinnerOrder()
        && IsValid(FindOrderCamera());
}

bool UDinnerOrderInteractionComponent::Start(AActor* Interactor)
{
    if (!CanStart(Interactor))
    {
        return false;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    APawn* Pawn = Cast<APawn>(Interactor);
    APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
    UCameraComponent* SourceCamera = FindOrderCamera();

    UFoodOrderSubsystem* OrderSubsystem =
        GetWorld()->GetSubsystem<UFoodOrderSubsystem>();

    FFoodOrderRecord Order;
    if (!IsValid(OrderSubsystem)
        || !Guest->GetDiningComponent()->GetDinnerOrder(Order))
    {
        return false;
    }

    // BP 카메라의 위치와 회전을 복사해 고정 카메라를 만든다.
    // 손님에게 부착하지 않으므로 애니메이션이나 이동을 따라가지 않는다.
    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = Guest;
    SpawnParams.ObjectFlags |= RF_Transient;
    SpawnParams.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    ViewCamera = GetWorld()->SpawnActor<ACameraActor>(
        ACameraActor::StaticClass(),
        SourceCamera->GetComponentLocation(),
        SourceCamera->GetComponentRotation(),
        SpawnParams);

    if (!IsValid(ViewCamera.Get()))
    {
        return false;
    }

    ViewCamera->GetCameraComponent()->SetFieldOfView(
        SourceCamera->FieldOfView);

    PlayerController = PC;
    PlayerPawn = Pawn;
    PreviousViewTarget = PC->GetViewTarget();
    OriginalOrderId = Order.OrderId;

    Orders = OrderSubsystem;
    Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>();

    Stage = EOrderCameraStage::MovingToGuest;
    
    // 주문 카메라에 플레이어의 몸이 보이지 않도록 숨긴다.
    HiddenPlayerForOrder = nullptr;

    if (!PC->HiddenActors.Contains(Pawn))
    {
        PC->HiddenActors.Add(Pawn);
        HiddenPlayerForOrder = Pawn;
    }

    // 플레이어 이동과 시점 조작을 막는다.
    PC->SetIgnoreMoveInput(true);
    PC->SetIgnoreLookInput(true);

    if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent())
    {
        Movement->StopMovementImmediately();
    }

    // 기존 게임 입력을 차단하고 Esc 취소만 허용한다.
    InputBlocker = NewObject<UInputComponent>(this);
    InputBlocker->Priority = MAX_int32;
    InputBlocker->bBlockInput = true;

    InputBlocker->BindKey(
        EKeys::Escape,
        IE_Pressed,
        this,
        &ThisClass::Cancel);

    InputBlocker->RegisterComponent();
    PC->PushInputComponent(InputBlocker.Get());

    // 풀에 대기 중인 모든 손님이 이벤트를 받을 필요는 없다.
    // 주문 연출을 시작한 손님만 구독한다.
    OrderSubsystem->OnOrdersChanged.AddUniqueDynamic(
        this, &ThisClass::HandleOrdersChanged);

    if (UHotelPhaseSubsystem* CurrentPhase = Phase.Get())
    {
        CurrentPhase->OnPhaseChanged.AddUniqueDynamic(
            this, &ThisClass::HandlePhaseChanged);
    }

    PC->OnPossessedPawnChanged.AddUniqueDynamic(
        this, &ThisClass::HandlePawnChanged);

    const float Blend = FMath::Max(0.01f, CameraBlendTime);

    PC->SetViewTargetWithBlend(
        ViewCamera.Get(), Blend, VTBlend_EaseInOut, 2.0f);

    // 반복하지 않고, 카메라 전환이 끝날 때 한 번만 호출한다.
    GetWorld()->GetTimerManager().SetTimer(
        SequenceTimer,
        this,
        &ThisClass::BeginOrderView,
        Blend,
        false);

    return true;
}

bool UDinnerOrderInteractionComponent::IsSessionValid() const
{
    const APlayerController* PC = PlayerController.Get();
    const APawn* Pawn = PlayerPawn.Get();

    if (!IsPlaying()
        || !IsValid(GetOwner())
        || GetOwner()->IsActorBeingDestroyed()
        || !IsValid(PC)
        || !IsValid(Pawn)
        || Pawn->IsActorBeingDestroyed()
        || PC->GetPawn() != Pawn
        || !IsValid(ViewCamera.Get()))
    {
        return false;
    }

    const UHotelPhaseSubsystem* CurrentPhase = Phase.Get();

    if (CurrentPhase
        && CurrentPhase->GetCurrentPhase() == EHotelPhase::Settlement)
    {
        return false;
    }

    // 다른 연출로 시점이 바뀌었다면 주문 연출을 계속하지 않는다.
    return PC->GetViewTarget() == ViewCamera.Get();
}

bool UDinnerOrderInteractionComponent::IsOriginalOrderPending() const
{
    const AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());

    if (!IsValid(Guest) || Guest->IsActorBeingDestroyed())
    {
        return false;
    }

    const UGuestDiningComponent* Dining = Guest->GetDiningComponent();

    if (!IsValid(Dining) || !Dining->CanTakeDinnerOrder())
    {
        return false;
    }

    FFoodOrderRecord Order;

    return Dining->GetDinnerOrder(Order)
        && Order.OrderId == OriginalOrderId
        && Order.State == EFoodOrderState::PendingAcceptance;
}

void UDinnerOrderInteractionComponent::BeginOrderView()
{
    if (Stage != EOrderCameraStage::MovingToGuest)
    {
        return;
    }

    if (!IsSessionValid() || !IsOriginalOrderPending())
    {
        Cancel();
        return;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    UGuestDiningComponent* Dining = Guest
        ? Guest->GetDiningComponent()
        : nullptr;

    FFoodOrderRecord Order;

    if (!IsValid(Dining)
        || !Dining->GetDinnerOrder(Order)
        || Order.OrderId != OriginalOrderId
        || Order.Items.IsEmpty())
    {
        Cancel();
        return;
    }

    // 석식은 손님 한 명당 음식 하나만 주문한다.
    if (Order.Items.Num() != 1)
    {
        Cancel();
        return;
    }

    const FFoodOrderLine& Item = Order.Items[0];
    const UFoodDefinition* Food = Item.Food.Get();

    if (!IsValid(Food)
        || Food->DisplayName.IsEmpty()
        || Item.Quantity != 1)
    {
        Cancel();
        return;
    }

    const FText Subtitle = FText::Format(
        NSLOCTEXT(
            "DinnerOrder",
            "RequestOneFood",
            "{0} 하나 부탁드려요."),
        Food->DisplayName);

    // 혹시 남아 있는 이전 자막을 먼저 정리한다.
    HideOrderSubtitle();

    OrderSubtitleWidget = CreateWidget<UPhoneSubtitleWidget>(
        PlayerController.Get(),
        UPhoneSubtitleWidget::StaticClass());

    if (!IsValid(OrderSubtitleWidget.Get()))
    {
        Cancel();
        return;
    }
    

    OrderSubtitleWidget->SetSubtitle(Subtitle);

    // 대사는 화면 표시만 담당하며 마우스 입력을 받지 않는다.
    OrderSubtitleWidget->SetVisibility(
        ESlateVisibility::HitTestInvisible);

    Stage = EOrderCameraStage::ViewingGuest;

    OrderSubtitleWidget->AddToViewport(UILayer::PhoneSubtitle);

    // 대사를 보여준 뒤 기존 주문 접수 단계로 넘어간다.
    GetWorld()->GetTimerManager().SetTimer(
        SequenceTimer,
        this,
        &ThisClass::CompleteOrder,
        FMath::Max(0.1f, OrderViewDuration),
        false);
}

void UDinnerOrderInteractionComponent::HideOrderSubtitle()
{
    if (IsValid(OrderSubtitleWidget.Get()))
    {
        OrderSubtitleWidget->RemoveFromParent();
    }

    OrderSubtitleWidget = nullptr;
}

void UDinnerOrderInteractionComponent::CompleteOrder()
{
    if (Stage != EOrderCameraStage::ViewingGuest)
    {
        return;
    }

    if (!IsSessionValid() || !IsOriginalOrderPending())
    {
        Cancel();
        return;
    }

    AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    const FGuid ExpectedOrderId = OriginalOrderId;

    // 정상 접수도 OnOrdersChanged를 발생시킨다.
    // 그 알림을 외부 취소로 오인하지 않도록 먼저 상태를 바꾼다.
    Stage = EOrderCameraStage::AcceptingOrder;

    const bool bAccepted =
        Guest->GetDiningComponent()->TakeDinnerOrder();

    // 접수 알림 처리 중 손님이 제거되거나 연출이 취소될 수 있다.
    if (!IsPlaying() || OriginalOrderId != ExpectedOrderId)
    {
        return;
    }

    if (!bAccepted || !IsSessionValid())
    {
        Cancel();
        return;
    }
    
    // 주문 접수가 끝나면 대사를 지우고 플레이어 시점으로 돌아간다.
    HideOrderSubtitle();

    APlayerController* PC = PlayerController.Get();
    AActor* ReturnTarget = PreviousViewTarget.Get();

    if (!IsValid(ReturnTarget))
    {
        ReturnTarget = PC->GetPawn();
    }

    if (!IsValid(ReturnTarget))
    {
        Cancel();
        return;
    }

    ReturnViewTarget = ReturnTarget;
    Stage = EOrderCameraStage::Returning;

    const float Blend = FMath::Max(0.01f, CameraBlendTime);

    PC->SetViewTargetWithBlend(
        ReturnTarget, Blend, VTBlend_EaseInOut, 2.0f);

    // 시점 복귀가 끝날 때까지 입력 잠금을 유지한다.
    GetWorld()->GetTimerManager().SetTimer(
        SequenceTimer,
        this,
        &ThisClass::Finish,
        Blend,
        false);
}

void UDinnerOrderInteractionComponent::Finish()
{
    if (Stage == EOrderCameraStage::Returning)
    {
        // 정상 종료도 동일한 복구 경로를 사용한다.
        Cancel();
    }
}

void UDinnerOrderInteractionComponent::HandleOrdersChanged()
{
    if (!IsPlaying())
    {
        return;
    }

    const AGuestCharacter* Guest = Cast<AGuestCharacter>(GetOwner());
    const UGuestDiningComponent* Dining = IsValid(Guest)
        ? Guest->GetDiningComponent()
        : nullptr;

    FFoodOrderRecord Order;

    if (!IsValid(Dining)
        || !Dining->GetDinnerOrder(Order)
        || Order.OrderId != OriginalOrderId
        || Order.State == EFoodOrderState::Cancelled)
    {
        Cancel();
        return;
    }

    // 카메라 연출 도중 다른 경로에서 주문을 접수했다면 중단한다.
    // 이 컴포넌트가 직접 접수하는 순간과 복귀 중에는 허용한다.
    if ((Stage == EOrderCameraStage::MovingToGuest
        || Stage == EOrderCameraStage::ViewingGuest)
        && !IsOriginalOrderPending())
    {
        Cancel();
    }
}

void UDinnerOrderInteractionComponent::HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase)
{
    if (NewPhase == EHotelPhase::Settlement)
    {
        Cancel();
    }
}

void UDinnerOrderInteractionComponent::HandlePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
    if (IsPlaying() && NewPawn != PlayerPawn.Get())
    {
        Cancel();
    }
}

void UDinnerOrderInteractionComponent::Cancel()
{
    if (!IsPlaying())
    {
        return;
    }

    const bool bWasReturning = Stage == EOrderCameraStage::Returning;

    // 정리 도중 같은 함수가 다시 호출되어도 중복 해제하지 않는다.
    Stage = EOrderCameraStage::Idle;
    
    // Esc, 주문 취소, 손님 제거 때도 대사가 남지 않도록 정리한다.
    HideOrderSubtitle();

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(SequenceTimer);
    }

    // 연출이 끝나면 이벤트 구독도 해제한다.
    if (UFoodOrderSubsystem* OrderSubsystem = Orders.Get())
    {
        OrderSubsystem->OnOrdersChanged.RemoveDynamic(
            this, &ThisClass::HandleOrdersChanged);
    }

    if (UHotelPhaseSubsystem* CurrentPhase = Phase.Get())
    {
        CurrentPhase->OnPhaseChanged.RemoveDynamic(
            this, &ThisClass::HandlePhaseChanged);
    }

    if (APlayerController* PC = PlayerController.Get())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(
            this, &ThisClass::HandlePawnChanged);

        const bool bUsingOrderCamera =
            IsValid(ViewCamera.Get())
            && PC->GetViewTarget() == ViewCamera.Get();

        const bool bReturningToPlayer =
            bWasReturning
            && ReturnViewTarget.IsValid()
            && PC->GetViewTarget() == ReturnViewTarget.Get();

        // 다른 시스템이 가져간 시점은 덮어쓰지 않는다.
        if (bUsingOrderCamera || bReturningToPlayer)
        {
            AActor* ReturnTarget = PreviousViewTarget.Get();

            if (!IsValid(ReturnTarget)
                || PC->GetPawn() != PlayerPawn.Get())
            {
                ReturnTarget = PC->GetPawn();
            }

            if (IsValid(ReturnTarget))
            {
                PC->SetViewTargetWithBlend(ReturnTarget, 0.0f);
            }
            
        }
        
        // 카메라 복귀 후, 이번 연출에서 추가한 숨김만 해제한다.
        if (HiddenPlayerForOrder.Get() != nullptr)
        {
            PC->HiddenActors.Remove(HiddenPlayerForOrder.Get());
        }

        if (IsValid(InputBlocker.Get()))
        {
            PC->PopInputComponent(InputBlocker.Get());
        }

        // 이 연출이 추가한 잠금만 한 번씩 해제한다.
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
    }

    if (IsValid(InputBlocker.Get()))
    {
        InputBlocker->DestroyComponent();
    }
    InputBlocker = nullptr;

    if (IsValid(ViewCamera.Get()))
    {
        ViewCamera->Destroy();
    }
    ViewCamera = nullptr;
    
    HiddenPlayerForOrder = nullptr;
    PlayerController.Reset();
    PlayerPawn.Reset();
    PreviousViewTarget.Reset();
    ReturnViewTarget.Reset();
    Orders.Reset();
    Phase.Reset();
    OriginalOrderId.Invalidate();
}

void UDinnerOrderInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // 손님 제거나 레벨 종료 시 타이머와 입력 잠금을 남기지 않는다.
    Cancel();

    Super::EndPlay(EndPlayReason);
}