#include "Systems/Night/Night/NightFlowComponent.h"
#include "Core/UI/UILayers.h"
#include "Systems/Night/Night/NightBedActor.h"
#include "Systems/Night/Night/Settlement/DailySettlementSubsystem.h"
#include "Systems/Night/Night/Settlement/SettlementWidget.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Core/GameFlow/HotelPhaseSettings.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/Interaction/PlayerInteractionComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"
#include "Components/InputComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogNightFlow, Log, All);

void UNightBlackoutWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BlackBackground"));
	Background->SetBrushColor(FLinearColor::Black);
	WidgetTree->RootWidget = Background;
}

UNightFlowComponent::UNightFlowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// 화면 전환 중에만 프레임 마지막에 투명도를 갱신합니다.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SettlementWidgetClass = USettlementWidget::StaticClass();
}

void UNightSleepPromptWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.75f));
	Background->SetPadding(FMargin(18.0f, 10.0f));
	UCanvasPanelSlot* PromptSlot = Canvas->AddChildToCanvas(Background);
	PromptSlot->SetAnchors(FAnchors(0.5f, 0.58f));
	PromptSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	PromptSlot->SetPosition(FVector2D::ZeroVector);
	PromptSlot->SetAutoSize(true);
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SleepPromptText"));
	Label->SetText(NSLOCTEXT("Night", "SleepKeyPrompt", "[E 잠자기]"));
	Label->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 24));
	Label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Label->SetJustification(ETextJustify::Center);
	Background->SetContent(Label);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

UNightFlowComponent* UNightFlowComponent::FindForActor(AActor* Actor)
{
	if (!IsValid(Actor)) return nullptr;
	if (const APawn* Pawn = Cast<APawn>(Actor))
	{
		if (AController* Controller = Pawn->GetController())
		{
			if (UNightFlowComponent* Flow = Controller->FindComponentByClass<UNightFlowComponent>()) return Flow;
		}
	}
	return Actor->FindComponentByClass<UNightFlowComponent>();
}

APlayerController* UNightFlowComponent::GetPlayerController() const
{
	if (APlayerController* PC = Cast<APlayerController>(GetOwner())) return PC;
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn ? Pawn->GetController<APlayerController>() : nullptr;
}

void UNightFlowComponent::BeginPlay()
{
	Super::BeginPlay();
	// 블루프린트 기본값과 관계없이 평소에는 Tick을 사용하지 않습니다.
	SetComponentTickEnabled(false);
	APlayerController* PC = GetPlayerController();
	if (!PC || !PC->IsLocalController()) return;
	// Ignore an older manually-added Pawn/Blueprint component when a controller instance exists.
	if (const UNightFlowComponent* Existing = PC->FindComponentByClass<UNightFlowComponent>(); Existing && Existing != this) return;
	if (!SettlementWidgetClass) SettlementWidgetClass = USettlementWidget::StaticClass();
	Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>();
	Settlement = GetWorld()->GetSubsystem<UDailySettlementSubsystem>();
	if (Phase)
	{
		RequestSleepSettlement.BindUObject(Phase.Get(), &UHotelPhaseSubsystem::RequestSleepSettlement);
		Phase->OnPhaseChanged.AddDynamic(this, &ThisClass::HandlePhaseChanged);
		Phase->OnDayStarted.AddDynamic(this, &ThisClass::HandleDayStarted);
		Phase->OnRunCompleted.AddDynamic(this, &ThisClass::HandleRunCompleted);
		if (Phase->GetCurrentPhase() == EHotelPhase::Settlement) ShowSettlement();
	}
}

void UNightFlowComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateDayTransition(DeltaTime);
}

void UNightFlowComponent::SetSleepPromptVisible(bool bVisible)
{
	if (bVisible && !SleepPromptWidget)
	{
		SleepPromptWidget = CreateWidget<UNightSleepPromptWidget>(GetPlayerController());
		if (SleepPromptWidget) SleepPromptWidget->AddToPlayerScreen(UILayer::SleepPrompt);
	}
	if (SleepPromptWidget)
	{
		SleepPromptWidget->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

bool UNightFlowComponent::CanShowSleepPrompt() const
{
	const APlayerController* PC = GetPlayerController();
	return PC && PC->IsLocalController() && Phase
		&& !bRunCompleted && !bBlackout && !bInputLocked
		&& Phase->CanSleep();
}

bool UNightFlowComponent::CanSleep() const
{
	return CanShowSleepPrompt() && Settlement
		&& SettlementWidgetClass && RequestSleepSettlement.IsBound();
}

bool UNightFlowComponent::RequestSleep()
{
	if (!CanSleep()) return false;
	BlackoutWidget = CreateWidget<UNightBlackoutWidget>(GetPlayerController());
	if (!BlackoutWidget) return false;
	bBlackout = true;
	LockInput();
	BlackoutWidget->AddToPlayerScreen(UILayer::Blackout);
	// Only input is blocked. Game time continues throughout the blackout.
	GetWorld()->GetTimerManager().SetTimer(BlackoutTimer, this, &ThisClass::FinishBlackout,
		FMath::Max(0.01f, BlackoutSeconds), false);
	return true;
}

void UNightFlowComponent::FinishBlackout()
{
	bBlackout = false;
	if (Phase && Phase->GetCurrentPhase() != EHotelPhase::Settlement && RequestSleepSettlement.IsBound())
	{
		Settlement->SetPendingEndReason(EDayEndReason::Sleep);
		RequestSleepSettlement.Execute();
	}
	if (Phase && Phase->GetCurrentPhase() == EHotelPhase::Settlement)
	{
		ShowSettlement();
	}
	else
	{
		Settlement->SetPendingEndReason(EDayEndReason::Automatic);
		UE_LOG(LogNightFlow, Warning, TEXT("Sleep entry did not enter Settlement. Check RequestSleepSettlement binding."));
		ClearPresentation();
		UnlockInput();
	}
}

void UNightFlowComponent::HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase)
{
	if (NewPhase != EHotelPhase::Settlement) return;
	// Capture immediately at 05:00, but finish the existing 0.5 s blackout first.
	if (Settlement) Settlement->FinalizeDay();
	if (!bBlackout) ShowSettlement();
}

void UNightFlowComponent::ShowSettlement()
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !PC->IsLocalController() || bRunCompleted) return;
	if (SettlementWidget) return;
	if (!SettlementWidgetClass || !Settlement || !Settlement->FinalizeDay())
	{
		UE_LOG(LogNightFlow, Warning, TEXT("Cannot show settlement: assign SettlementWidgetClass and check the phase."));
		ClearPresentation();
		UnlockInput();
		return;
	}
	SettlementWidget = CreateWidget<USettlementWidget>(PC, SettlementWidgetClass);
	if (!SettlementWidget)
	{
		ClearPresentation();
		UnlockInput();
		return;
	}
	LockInput();
	SettlementWidget->SetResult(Settlement->GetLastResult(), Phase->GetCurrentDay() >= UHotelPhaseSettings::Get()->MaxDays);
	SettlementWidget->OnConfirmed.AddUObject(this, &ThisClass::ConfirmSettlement);
	SettlementWidget->AddToPlayerScreen(UILayer::Settlement);
	if (BlackoutWidget) BlackoutWidget->RemoveFromParent();
	BlackoutWidget = nullptr;
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(SettlementWidget->TakeWidget());
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}

void UNightFlowComponent::ConfirmSettlement()
{
	if (!Phase || bBlackout || bRunCompleted || IsDayTransitioning()
		|| Phase->GetCurrentPhase() != EHotelPhase::Settlement)
	{
		return;
	}

	// 마지막 날은 다음 날 전환 없이 기존 결과 확인과 엔딩 처리를 진행합니다.
	if (Phase->GetCurrentDay() >= UHotelPhaseSettings::Get()->MaxDays)
	{
		Phase->ConfirmSettlement();
		return;
	}

	APlayerController* PC = GetPlayerController();
	BlackoutWidget = CreateWidget<UNightBlackoutWidget>(PC);
	if (!BlackoutWidget)
	{
		// 연출 위젯을 만들지 못해도 다음 날 진행은 막지 않습니다.
		Phase->ConfirmSettlement();
		return;
	}

	TransitionStage = EDayTransitionStage::FadeToBlack;
	TransitionElapsed = 0.0f;
	BlackoutWidget->SetRenderOpacity(0.0f);
	BlackoutWidget->AddToPlayerScreen(UILayer::DayTransition);
	if (PC) PC->bShowMouseCursor = false;
	SetComponentTickEnabled(true);
}

void UNightFlowComponent::UpdateDayTransition(float DeltaTime)
{
	if (!IsDayTransitioning())
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (!BlackoutWidget || !Phase)
	{
		FinishDayTransition();
		return;
	}

	TransitionElapsed += FMath::Max(DeltaTime, 0.0f);
	switch (TransitionStage)
	{
	case EDayTransitionStage::FadeToBlack:
	{
		const float Alpha = FMath::Clamp(
			TransitionElapsed / FMath::Max(FadeToBlackSeconds, 0.01f), 0.0f, 1.0f);
		BlackoutWidget->SetRenderOpacity(Alpha);
		if (Alpha >= 1.0f)
		{
			// 날짜 변경 이벤트보다 먼저 단계를 바꿔 검은 화면과 입력 잠금을 유지합니다.
			TransitionStage = EDayTransitionStage::HoldBlack;
			TransitionElapsed = 0.0f;
			TGuardValue<bool> CommittingGuard(bCommittingNextDay, true);
			Phase->ConfirmSettlement();
		}
		break;
	}
	case EDayTransitionStage::HoldBlack:
		if (TransitionElapsed >= FMath::Max(BlackHoldSeconds, 0.0f))
		{
			TransitionStage = EDayTransitionStage::FadeFromBlack;
			TransitionElapsed = 0.0f;
		}
		break;
	case EDayTransitionStage::FadeFromBlack:
	{
		const float Alpha = FMath::Clamp(
			TransitionElapsed / FMath::Max(FadeFromBlackSeconds, 0.01f), 0.0f, 1.0f);
		BlackoutWidget->SetRenderOpacity(1.0f - Alpha);
		if (Alpha >= 1.0f) FinishDayTransition();
		break;
	}
	default:
		break;
	}
}

void UNightFlowComponent::FinishDayTransition()
{
	if (BlackoutWidget) BlackoutWidget->RemoveFromParent();
	BlackoutWidget = nullptr;
	TransitionStage = EDayTransitionStage::None;
	TransitionElapsed = 0.0f;
	SetComponentTickEnabled(false);

	if (Phase && Phase->GetCurrentPhase() == EHotelPhase::Settlement)
	{
		// 정산이 유지되는 경우에는 게임 입력을 풀지 않습니다.
		if (APlayerController* PC = GetPlayerController()) PC->bShowMouseCursor = true;
	}
	else
	{
		UnlockInput();
	}
	OnDayTransitionFinished.Broadcast();
}

void UNightFlowComponent::LockInput()
{
	APlayerController* PC = GetPlayerController();
	if (bInputLocked || !PC) return;
	SetSleepPromptVisible(false);
	bInputLocked = true;
	LockedController = PC;
	bPreviousCursor = PC->bShowMouseCursor;
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	if (APawn* Pawn = PC->GetPawn())
	{
		if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent()) Movement->StopMovementImmediately();
		PausedInteraction = Pawn->FindComponentByClass<UPlayerInteractionComponent>();
		if (PausedInteraction.IsValid())
		{
			bInteractionWasTicking = PausedInteraction->IsComponentTickEnabled();
			// 갱신을 멈추기 전에 기존 상호작용 안내와 누르기 진행 상태를 지웁니다.
			PausedInteraction->ClearInteractionFeedback();
			PausedInteraction->SetComponentTickEnabled(false);
		}
	}
	InputBlocker = NewObject<UInputComponent>(GetOwner(), TEXT("NightInputBlocker"));
	InputBlocker->Priority = MAX_int32;
	InputBlocker->bBlockInput = true;
	InputBlocker->RegisterComponent();
	PC->PushInputComponent(InputBlocker);
	PC->SetInputMode(FInputModeUIOnly());
	PC->bShowMouseCursor = false;
	// 정산 단계에 들어가기 전인 잠자기 암전에서도 조준점을 즉시 숨깁니다.
	OnInputLockChanged.Broadcast(true);
}

void UNightFlowComponent::UnlockInput()
{
	if (!bInputLocked) return;
	if (APlayerController* PC = LockedController.Get())
	{
		if (InputBlocker) PC->PopInputComponent(InputBlocker);
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = bPreviousCursor;
	}
	if (InputBlocker) InputBlocker->DestroyComponent();
	InputBlocker = nullptr;
	// 다음 날에는 현재 시선과 소지 상태를 기준으로 안내를 다시 계산합니다.
	if (PausedInteraction.IsValid()) PausedInteraction->SetComponentTickEnabled(bInteractionWasTicking);
	PausedInteraction.Reset();
	LockedController.Reset();
	bInputLocked = false;
	OnInputLockChanged.Broadcast(false);
}

void UNightFlowComponent::ClearPresentation()
{
	SetComponentTickEnabled(false);
	TransitionStage = EDayTransitionStage::None;
	TransitionElapsed = 0.0f;
	SetSleepPromptVisible(false);
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(BlackoutTimer);
	bBlackout = false;
	if (BlackoutWidget) BlackoutWidget->RemoveFromParent();
	BlackoutWidget = nullptr;
	if (SettlementWidget)
	{
		SettlementWidget->OnConfirmed.RemoveAll(this);
		SettlementWidget->RemoveFromParent();
	}
	SettlementWidget = nullptr;
}

void UNightFlowComponent::HandleDayStarted(int32 Day)
{
	bRunCompleted = false;
	if (bCommittingNextDay)
	{
		// 화면이 완전히 검어진 상태에서는 정산창만 닫고 페이드를 계속합니다.
		if (SettlementWidget)
		{
			SettlementWidget->OnConfirmed.RemoveAll(this);
			SettlementWidget->RemoveFromParent();
			SettlementWidget = nullptr;
		}
		return;
	}

	const bool bWasTransitioning = IsDayTransitioning();
	ClearPresentation();
	UnlockInput();
	if (bWasTransitioning) OnDayTransitionFinished.Broadcast();
}

void UNightFlowComponent::HandleRunCompleted(int32 Day)
{
	bRunCompleted = true;
	if (IsDayTransitioning()) FinishDayTransition();
	// Leave the last result visible with its button disabled until the ending UI takes over.
	OnRunCompleted.Broadcast(Day);
}

void UNightFlowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 월드 종료 중에는 사라지는 위젯에 입력 상태 변경을 알리지 않습니다.
	OnInputLockChanged.Clear();
	SetComponentTickEnabled(false);
	if (SleepPromptWidget) SleepPromptWidget->RemoveFromParent();
	SleepPromptWidget = nullptr;
	if (Phase)
	{
		Phase->OnPhaseChanged.RemoveAll(this);
		Phase->OnDayStarted.RemoveAll(this);
		Phase->OnRunCompleted.RemoveAll(this);
	}
	ClearPresentation();
	UnlockInput();
	RequestSleepSettlement.Unbind();
	Super::EndPlay(EndPlayReason);
}
