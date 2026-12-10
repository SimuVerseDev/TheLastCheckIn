#include "CheckInInteractionComponent.h"
#include "TheLastCheckIn.h"
#include "Systems/Day/Tutorial/TutorialSubsystem.h"
#include "Core/UI/UILayers.h"
#include "CheckInCounter.h"
#include "Systems/Day/Desktop/DesktopSurfaceWidget.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/PrimitiveComponent.h"
#include "Components/TextBlock.h"
#include "Core/Economy/HotelEconomySubsystem.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Guests/GuestCharacter.h"
#include "Guests/Party/GuestParty.h"
#include "Systems/Day/Rooms/RoomActor.h"
#include "Systems/Day/Rooms/RoomQuery.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "TimerManager.h"

// Sets default values for this component's properties
UCheckInInteractionComponent::UCheckInInteractionComponent()
{

	PrimaryComponentTick.bCanEverTick = false;
}

void UCheckInInteractionComponent::BeginPlay()
{
    Super::BeginPlay();

    if (UHotelEconomySubsystem* Economy = GetWorld()->GetSubsystem<UHotelEconomySubsystem>())
    {
        Economy->OnCapitalChanged.AddUniqueDynamic(this, &ThisClass::HandleCapitalChanged);
    }

    // Blueprint components and their initial overlaps must finish initializing first.
    InitialCounterCheckTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
        this, &UCheckInInteractionComponent::CheckInitialCounterOverlap);
}

void UCheckInInteractionComponent::CheckInitialCounterOverlap()
{
    AActor* Owner = GetOwner();
    if (bInsideCounter || !IsValid(Owner))
    {
        return;
    }

    TArray<AActor*> OverlappingActors;
    Owner->GetOverlappingActors(OverlappingActors);

    for (AActor* Counter : OverlappingActors)
    {
        if (!IsValid(Counter))
        {
            continue;
        }

        // BP_CheckInCounter currently owns these members in Blueprint, not C++.
        // Only its player interaction volume should enable check-in.
        TInlineComponentArray<UPrimitiveComponent*> Primitives(Counter);
        for (UPrimitiveComponent* Primitive : Primitives)
        {
            if (Primitive->GetFName() != TEXT("PlayerInteractionBox")
                || !Primitive->IsOverlappingActor(Owner))
            {
                continue;
            }

            if (ACheckInCounter* CheckInCounter = Cast<ACheckInCounter>(Counter))
            {
                BeginCounterInteraction(CheckInCounter);
                return;
            }
        }
    }
}

void UCheckInInteractionComponent::BeginCounterInteraction(
    AActor* InCounterTarget)
{
    if (!IsValid(InCounterTarget) || !GetWorld())
    {
        return;
    }

    if (bInsideCounter && CounterTarget.Get() == InCounterTarget)
    {
        return;
    }

    EndCounterInteraction();

    CounterTarget = InCounterTarget;
    bInsideCounter = true;

    GetWorld()->GetTimerManager().SetTimer(
        CounterCheckTimer,
        this,
        &UCheckInInteractionComponent::CheckCounterState,
        FMath::Max(CheckInterval, 0.05f),
        true);


    CheckCounterState();
}

void UCheckInInteractionComponent::EndCounterInteraction()
{
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(
            CounterCheckTimer);
    }

    CloseCheckIn();

    bInsideCounter = false;

    CounterTarget.Reset();
    CurrentGuest.Reset();
}

AActor* UCheckInInteractionComponent::FindInteractionTarget(const FVector& Start, const FVector& End) const
{
    ACheckInCounter* Counter = Cast<ACheckInCounter>(CounterTarget.Get());

    const AActor* Owner = GetOwner();

    if (!bInsideCounter ||
        !IsValid(Owner) ||
        !IsValid(Counter) ||
        !Owner->IsOverlappingActor(Counter))
    {
        return nullptr;
    }

    return Counter;
}

bool UCheckInInteractionComponent::IsCarryingObject() const
{

    const UHKCarryComponent* Carry =
        GetOwner()->FindComponentByClass<UHKCarryComponent>();

    return Carry && Carry->IsCarrying();
}

AGuestCharacter* UCheckInInteractionComponent::FindWaitingGuest() const
{
    const ACheckInCounter* Counter =
        Cast<ACheckInCounter>(CounterTarget.Get());

    if (!IsValid(Counter))
    {
        return nullptr;
    }

    UGuestParty* Party = Counter->GetCurrentParty();

    if (!IsValid(Party) || !Party->CanCheckIn())
    {
        return nullptr;
    }

    AGuestCharacter* Leader = Party->GetLeader();

    if (!IsValid(Leader) ||
        Leader->IsHidden() ||
        Leader->GetInitialMoveTarget() != Counter)
    {
        return nullptr;
    }

    return Leader;
}

bool UCheckInInteractionComponent::IsCurrentGuestReady() const
{
    return CurrentGuest.IsValid() &&
        CurrentGuest.Get() == FindWaitingGuest();
}

bool UCheckInInteractionComponent::CanOpenCheckIn() const
{
    return
        bInsideCounter
        && !bCheckInOpen
        && CounterTarget.IsValid()
        && IsValid(LocalController)
        && CheckInWidgetClass.Get() != nullptr
        && !IsCarryingObject()
        && !LocalController->IsInputKeyDown(EKeys::LeftMouseButton)
        && FindWaitingGuest() != nullptr;
}

void UCheckInInteractionComponent::CheckCounterState()
{
    if (!bInsideCounter || !CounterTarget.IsValid())
    {
        EndCounterInteraction();
        return;
    }

    APawn* Pawn = Cast<APawn>(GetOwner());

    APlayerController* NewController =
        Pawn
        ? Cast<APlayerController>(Pawn->GetController())
        : nullptr;

    if (NewController && !NewController->IsLocalController())
    {
        NewController = nullptr;
    }
    
    if (LocalController.Get() != NewController)
    {
        CloseCheckIn();

        CheckInWidget = nullptr;
        LocalController = NewController;
    }

    if (!IsValid(LocalController))
    {
        return;
    }

    if (bCheckInOpen)
    {
        if (!bAssignedThisSession && !IsCurrentGuestReady())
        {
            CloseCheckIn();
            return;
        }

        RefreshRoomList();
    }
}

bool UCheckInInteractionComponent::OpenCheckIn()
{
    if (!CanOpenCheckIn())
    {
        return false;
    }

    AGuestCharacter* Guest = FindWaitingGuest();

    if (!IsValid(Guest))
    {
        return false;
    }

    if (!IsValid(CheckInWidget))
    {
        CheckInWidget = CreateWidget<UUserWidget>(
            LocalController.Get(),
            CheckInWidgetClass);
    }

    if (!IsValid(CheckInWidget))
    {
        UE_LOG(
            LogCheckIn,
            Warning,
            TEXT("CheckIn: Failed to create the sidebar widget."));

        return false;
    }

    CurrentGuest = Guest;
    bAssignedThisSession = false;
    bCheckInOpen = true;

    bPreviousMouseCursor =
        LocalController->bShowMouseCursor;

    CheckInWidget->AddToViewport(UILayer::CheckIn);

    LocalController->bShowMouseCursor = true;
    LocalController->SetIgnoreMoveInput(true);
    LocalController->SetIgnoreLookInput(true);

    UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(
        LocalController.Get(),
        CheckInWidget.Get(),
        EMouseLockMode::DoNotLock,
        true);

    CheckInWidget->SetUserFocus(LocalController.Get());

    RefreshRoomList();
    // Populate on every open, including changes that happened while the UI was closed.
    if (UHotelEconomySubsystem* Economy = GetWorld()->GetSubsystem<UHotelEconomySubsystem>())
    {
        HandleCapitalChanged(Economy->GetCapital());
    }
    return true;
}

void UCheckInInteractionComponent::HandleCapitalChanged(float NewCapital)
{
    if (!IsValid(CheckInWidget) || !bCheckInOpen) return;

    if (UTextBlock* MoneyText = Cast<UTextBlock>(CheckInWidget->GetWidgetFromName(TEXT("MoneyAmountText"))))
    {
        MoneyText->SetText(FText::AsNumber(FMath::RoundToInt(NewCapital)));
    }
}

void UCheckInInteractionComponent::CloseCheckIn()
{
    if (!bCheckInOpen)
    {
        return;
    }

    bCheckInOpen = false;
    bAssignedThisSession = false;

    CurrentGuest.Reset();

    if (IsValid(CheckInWidget))
    {
        CheckInWidget->RemoveFromParent();
    }

    if (IsValid(LocalController))
    {
        LocalController->SetIgnoreMoveInput(false);
        LocalController->SetIgnoreLookInput(false);

        LocalController->bShowMouseCursor =
            bPreviousMouseCursor;

        UWidgetBlueprintLibrary::SetInputMode_GameOnly(
            LocalController.Get(),
            true);
    }
}

ARoomActor* UCheckInInteractionComponent::FindUniqueRoom(int32 RoomNumber) const
{
    return RoomQuery::FindRoom(GetWorld(), RoomNumber);
}

void UCheckInInteractionComponent::GetRoomStatus(
    int32 RoomNumber,
    bool& bRoomExists,
    bool& bAssigned,
    bool& bSelectable) const
{
    bRoomExists = false;
    bAssigned = false;
    bSelectable = false;

    const ARoomActor* Room = FindUniqueRoom(RoomNumber);

    // The sidebar uses bRoomExists to show/collapse its pre-created room cards.
    // Locked rooms are not exposed in the check-in list until they are unlocked.
    if (!IsValid(Room) || !Room->IsUnlocked())
    {
        return;
    }

    bRoomExists = true;

    const ERoomState State = Room->GetRoomState();

    bAssigned =
        State == ERoomState::Assigned
        || State == ERoomState::Occupied;

    UGuestParty* Party = CurrentGuest.IsValid()
        ? CurrentGuest.Get()->GetParty()
        : nullptr;

    bSelectable =
        bInsideCounter
        && bCheckInOpen
        && !bAssignedThisSession
        && IsCurrentGuestReady()
        && IsValid(Party)
        && Party->CanAssignRoom(Room);
}

bool UCheckInInteractionComponent::IsRoomUnlocked(int32 RoomNumber) const
{
    const ARoomActor* Room = FindUniqueRoom(RoomNumber);
    return IsValid(Room) && Room->IsUnlocked();
}

void UCheckInInteractionComponent::RefreshRoomList()
{
    OnRoomListChanged.Broadcast();
    // Apply visibility and ordering AFTER the legacy Blueprint refresh has finished.
    if (bCheckInOpen)
    {
        if (auto* Sidebar = Cast<UDesktopSurfaceWidget>(CheckInWidget))
        {
            Sidebar->RefreshData();
        }
    }
}

bool UCheckInInteractionComponent::TryAssignRoomNumber(int32 RoomNumber)
{
    bool bRoomExists;
    bool bAssigned;
    bool bSelectable;

    GetRoomStatus(RoomNumber,bRoomExists,bAssigned,bSelectable);

    if (!bSelectable)
    {
        RefreshRoomList();
        return false;
    }

    AGuestCharacter* Guest = CurrentGuest.Get();
    ARoomActor* Room = FindUniqueRoom(RoomNumber);

    if (!IsValid(Guest) || !IsValid(Room))
    {
        RefreshRoomList();
        return false;
    }

    UGuestParty* Party = Guest->GetParty();

    const bool bSuccess =
        IsValid(Party)
        && Party->GetLeader() == Guest
        && Party->TryAssignRoom(Room);

    if (bSuccess)
    {
        if (UTutorialSubsystem* Tutorial = GetWorld()->GetSubsystem<UTutorialSubsystem>())
        {
            Tutorial->NotifyRoomAssigned(Room, Party->GetStayId());
        }
        CloseCheckIn();
    }
    else
    {
        UE_LOG(
            LogCheckIn,
            Warning,
            TEXT("CheckIn: Failed to assign room %d."),
            RoomNumber);
    }

    RefreshRoomList();

    return bSuccess;
}

void UCheckInInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (GetWorld())
    {
        if (UHotelEconomySubsystem* Economy = GetWorld()->GetSubsystem<UHotelEconomySubsystem>())
        {
            Economy->OnCapitalChanged.RemoveDynamic(this, &ThisClass::HandleCapitalChanged);
        }
        GetWorld()->GetTimerManager().ClearTimer(InitialCounterCheckTimer);
    }

    EndCounterInteraction();

    CheckInWidget = nullptr;
    LocalController = nullptr;

    Super::EndPlay(EndPlayReason);
}
