#include "Core/Interaction/PlayerInteractionComponent.h"
#include "Core/Interaction/InteractionExtension.h"
#include "Core/Interaction/Interactable.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "Components/InputComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Systems/Day/Memo/MemoNotebookActor.h"
#include "InputCoreTypes.h"

UPlayerInteractionComponent::UPlayerInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UInputAction> InteractFinder(TEXT("/Game/Core/Input/Actions/IA_Interact.IA_Interact"));
	if (InteractFinder.Succeeded())
	{
		InteractAction = InteractFinder.Object;
	}
	static ConstructorHelpers::FObjectFinder<UInputAction> UseFinder(TEXT("/Game/Core/Input/Actions/IA_Use.IA_Use"));
	if (UseFinder.Succeeded())
	{
		UseAction = UseFinder.Object;
	}
}

/*
Virtual 
*/
void UPlayerInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActiveInteraction.Reset();
	SetFocus(nullptr);
	if (APlayerController* PC = InputOwner.Get())
	{
		PC->PopInputComponent(InteractionInput);
	}
	Super::EndPlay(EndPlayReason);
}

void UPlayerInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	EnsureInputSetup(PC);
	UpdateFocus(PC);
	UpdateHold(DeltaTime);
	UpdatePrompt();
}

void UPlayerInteractionComponent::ClearInteractionFeedback()
{
	CancelHold();
	SetFocus(nullptr);
	LastPrompt.Reset();
	// 포커스가 이미 없어도 남아 있는 안내를 즉시 숨깁니다.
	OnPromptChanged.Broadcast(FText::GetEmpty());
}

/*
private
*/
APlayerController* UPlayerInteractionComponent::GetOwningPlayerController() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn ? Pawn->GetController<APlayerController>() : nullptr;
}

bool UPlayerInteractionComponent::IsInteractable(AActor* Actor)
{
	return Actor && Actor->Implements<UInteractable>();
}

bool UPlayerInteractionComponent::CanFocus(AActor* Actor) const
{
	if (!IsInteractable(Actor))
	{
		return false;
	}
	AActor* Pawn = GetOwner();
	return IInteractable::Execute_CanUse(Actor, Pawn) || IInteractable::Execute_CanInteract(Actor, Pawn);
}

bool UPlayerInteractionComponent::IsFocusBlockedFor(AActor* Target, bool bAllowExceptions) const
{
	for (const IInteractionExtension* Extension : GetExtensions())
	{
		if (!Extension->BlocksFocus())
		{
			continue;
		}

		if (!bAllowExceptions || !IsValid(Target) || !Extension->AllowsFocusOn(Target))
		{
			return true;
		}
	}
	return false;
}

void UPlayerInteractionComponent::EnsureInputSetup(APlayerController* PC)
{
	if (InputOwner.Get() == PC)
	{
		return;
	}
	if (APlayerController* OldPC = InputOwner.Get())
	{
		OldPC->PopInputComponent(InteractionInput);
	}
	if (!InteractionInput)
	{
		InteractionInput = NewObject<UEnhancedInputComponent>(GetOwner(), TEXT("HKInteractionInput"));
		InteractionInput->RegisterComponent();
		// EnhancedInput hides BindKey; explicitly use the base binding for this fixed key.
		InteractionInput->UInputComponent::BindKey(
			EKeys::RightMouseButton,
			IE_Pressed,
			this,
			&UPlayerInteractionComponent::HandleNotebookClose
		).bConsumeInput = false;
		if (InteractAction)
		{
			InteractionInput->BindAction(InteractAction, ETriggerEvent::Started, this, &UPlayerInteractionComponent::HandleInteractStarted);
		}
		if (UseAction)
		{
			InteractionInput->BindAction(UseAction, ETriggerEvent::Started, this, &UPlayerInteractionComponent::HandleUseStarted);
			InteractionInput->BindAction(UseAction, ETriggerEvent::Completed, this, &UPlayerInteractionComponent::HandleUseCompleted);
		}
	}
	PC->PushInputComponent(InteractionInput);
	InputOwner = PC;
}

void UPlayerInteractionComponent::UpdateFocus(APlayerController* PC)
{
	/*
	상호작용 중(아이템을 든 상태)이어도 시선 검사는 계속한다.
	E는 HandleInteractStarted에서 진행 중인 대상으로 가고, 사용(LMB) 가능한 대상만 포커스를 가져간다.
	*/
	AActor* Active = GetActiveInteraction();
	const TArray<IInteractionExtension*> Extensions = GetExtensions();
	const auto CanSelectTarget = [this, Active](AActor* Target)
	{
		// 카트 등 진행 중인 상호작용의 기존 포커스 규칙은 유지한다.
		if (!Active && IsFocusBlockedFor(Target))
		{
			return false;
		}
		return CanFocus(Target);
	};

	APawn* Pawn = Cast<APawn>(GetOwner());
	FVector ViewLocation;
	FRotator ViewRotation;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

	/*
	3인칭이면 카메라가 폰 뒤에 있으니 그만큼 거리를 증가
	*/
	const float CameraOffset = FVector::Dist(ViewLocation, Pawn->GetPawnViewLocation());
	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * (InteractRange + CameraOffset);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HKInteractTrace), false, Pawn);
	
	TArray<AActor*> IgnoredActors;
	for (const IInteractionExtension* Extension : Extensions)
	{
		Extension->GetIgnoredActors(IgnoredActors);
	}
	if (Active)
	{
		IgnoredActors.Add(Active); // 손에 든 아이템이 조준을 가리지 않도록
	}
	Params.AddIgnoredActors(IgnoredActors);

	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByChannel(Hits, ViewLocation, TraceEnd, FQuat::Identity, TraceChannel,
		FCollisionShape::MakeSphere(TraceRadius), Params);
	AActor* Found = nullptr;
	AActor* OverlapTarget = nullptr;
	FVector RayEnd = TraceEnd;
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.bBlockingHit)
		{
			RayEnd = Hit.Location;
			if (CanSelectTarget(Hit.GetActor()))
			{
				Found = Hit.GetActor();
				break;
			}
		}
		else if (!OverlapTarget && CanSelectTarget(Hit.GetActor()))
		{
			// An overlapping cart body remains selectable without hiding the items it carries.
			// Multi traces stop at the first blocking hit, so targets behind walls stay excluded.
			OverlapTarget = Hit.GetActor();
		}
	}
	if (!Found)
	{
		Found = OverlapTarget;
	}

	if (!Found)
	{
		for (const IInteractionExtension* Extension : Extensions)
		{
			AActor* Target = Extension->FindInteractionTarget(ViewLocation, RayEnd);
			if (CanSelectTarget(Target))
			{
				Found = Target;
				break;
			}
		}
	}

	if (Active)
	{
		SetFocus(Found && IInteractable::Execute_CanUse(Found, Pawn) ? Found : Active);
		return;
	}
	SetFocus(Found);
}

void UPlayerInteractionComponent::SetFocus(AActor* NewFocus)
{
	AActor* OldFocus = FocusedActor.Get();
	if (OldFocus == NewFocus)
	{
		return;
	}
	AActor* Pawn = GetOwner();
	if (IsInteractable(OldFocus))
	{
		IInteractable::Execute_OnInteractFocusEnd(OldFocus, Pawn);
	}
	FocusedActor = NewFocus;
	if (HoldTarget.Get() != GetActiveInteraction())
	{
		CancelHold();
	}
	FText Prompt;
	if (IsInteractable(NewFocus))
	{
		IInteractable::Execute_OnInteractFocusBegin(NewFocus, Pawn);

		Prompt = IInteractable::Execute_CanUse(NewFocus, Pawn)
			? IInteractable::Execute_GetUsePrompt(NewFocus, Pawn)
			: IInteractable::Execute_GetInteractPrompt(NewFocus, Pawn);
	}
	OnFocusChanged.Broadcast(NewFocus, Prompt);
}

void UPlayerInteractionComponent::UpdateHold(float DeltaTime)
{
	AActor* Target = HoldTarget.Get();
	if (!Target)
	{
		return;
	}
	const bool bActiveHold = Target == GetActiveInteraction();
	if ((!bActiveHold && Target != FocusedActor.Get()) /*시선이 벗어났거나*/ || !IsActionKeyDown(InteractAction) /*키를 뗐으면*/)
	{
		CancelHold();
		return;
	}
	HoldElapsed += DeltaTime;
	OnHoldProgress.Broadcast(FMath::Clamp(HoldElapsed / HoldDuration, 0.0f, 1.0f));
	if (HoldElapsed >= HoldDuration)
	{
		HoldTarget.Reset();
		ExecuteInteraction(Target);
	}
}

void UPlayerInteractionComponent::CancelHold()
{
	if (HoldTarget.IsValid())
	{
		HoldTarget.Reset();
		OnHoldProgress.Broadcast(0.0f);
	}
	HoldElapsed = 0.0f;
}

void UPlayerInteractionComponent::UpdatePrompt()
{
	FString Message;
	AActor* Active = GetActiveInteraction();
	AActor* Target = Active ? Active : FocusedActor.Get();

	// 진행 중인 상호작용은 기존 차단 규칙을 유지한다.
	const bool bBlocked = IsFocusBlockedFor(Target, Active == nullptr);
	if (!bBlocked && IsInteractable(Target))
	{
		AActor* Pawn = GetOwner();
		if (IInteractable::Execute_CanInteract(Target, Pawn))
		{
			Message = FString::Printf(TEXT("[E] %s"), *IInteractable::Execute_GetInteractPrompt(Target, Pawn).ToString());
		}
	}
	// 좌클릭 안내는 실제 사용 대상에 표시한다. E키 안내는 그대로 유지한다.
	AActor* UseTarget = FocusedActor.Get();
	if (IsInteractable(UseTarget)
		&& !IsFocusBlockedFor(UseTarget)
		&& IInteractable::Execute_CanUse(UseTarget, GetOwner()))
	{
		const FText UsePrompt = IInteractable::Execute_GetUsePrompt(UseTarget, GetOwner());
		if (!UsePrompt.IsEmpty())
		{
			if (!Message.IsEmpty())
			{
				Message += TEXT("   ");
			}
			Message += FString::Printf(TEXT("[LMB] %s"), *UsePrompt.ToString());
		}
	}
	if (const UHKCarryComponent* Carry = GetOwner()->FindComponentByClass<UHKCarryComponent>();
		Carry && Carry->IsCarrying())
	{
		if (!Message.IsEmpty())
		{
			Message += TEXT("   ");
		}
		Message += Carry->GetBlockingPrompt().ToString();
	}
	if (Message != LastPrompt)
	{
		LastPrompt = Message;
		OnPromptChanged.Broadcast(FText::FromString(Message));
	}
}


void UPlayerInteractionComponent::HandleInteractStarted()
{
	AActor* Pawn = GetOwner();
	AActor* Target = GetActiveInteraction();
	if (!Target)
	{
		Target = FocusedActor.Get();
		if (IsFocusBlockedFor(Target))
		{
			return;
		}
	}
	if (!IsInteractable(Target) || !IInteractable::Execute_CanInteract(Target, Pawn))
	{
		return;
	}
	const float Duration = IInteractable::Execute_GetInteractHoldDuration(Target, Pawn);
	if (Duration <= 0.0f)
	{
		ExecuteInteraction(Target);
	}
	else
	{
		HoldTarget = Target;
		HoldDuration = Duration;
		HoldElapsed = 0.0f;
	}
}

AActor* UPlayerInteractionComponent::GetActiveInteraction()
{
	AActor* Target = ActiveInteraction.Get();
	if (IsValid(Target) && IsInteractable(Target)
		&& IInteractable::Execute_IsInteractionActive(Target, GetOwner()))
	{
		return Target;
	}
	ActiveInteraction.Reset();
	return nullptr;
}

void UPlayerInteractionComponent::ExecuteInteraction(AActor* Target)
{
	if (!IsInteractable(Target))
	{
		return;
	}

	AActor* Active = GetActiveInteraction();
	if (!Active && IsFocusBlockedFor(Target))
	{
		return;
	}
	if (!IInteractable::Execute_CanInteract(Target, GetOwner()))
	{
		return;
	}

	IInteractable::Execute_Interact(Target, GetOwner());
	ActiveInteraction = IsValid(Target)
		&& IInteractable::Execute_IsInteractionActive(Target, GetOwner()) ? Target : nullptr;
}

void UPlayerInteractionComponent::HandleUseStarted()
{
	// 장착 도구부터 처리
	for (IInteractionExtension* Extension : GetExtensions())
	{
		if (Extension->TryHandleUseStarted())
		{
			return;
		}
	}
	
	AActor* Pawn = GetOwner();
	AActor* Target = FocusedActor.Get();
	if (!IsInteractable(Target) || !IInteractable::Execute_CanUse(Target, Pawn))
	{
		return;
	}
	if (IInteractable::Execute_Use(Target, Pawn))
	{
		OnUsed.Broadcast(Target);
		SetFocus(nullptr);
	}
}

void UPlayerInteractionComponent::HandleUseCompleted()
{
	for (IInteractionExtension* Extension : GetExtensions())
	{
		Extension->OnUseReleased();
	}
}

bool UPlayerInteractionComponent::IsActionKeyDown(const UInputAction* Action) const
{
	APlayerController* PC = InputOwner.Get();
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	if (!Action || !LocalPlayer)
	{
		return false;
	}
	if (const UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		for (const FKey& Key : Subsystem->QueryKeysMappedToAction(Action))
		{
			if (PC->IsInputKeyDown(Key))
			{
				return true;
			}
		}
	}
	return false;
}

TArray<IInteractionExtension*> UPlayerInteractionComponent::GetExtensions() const
{
	TArray<IInteractionExtension*> Extensions;
	for (UActorComponent* Component : GetOwner()->GetComponents())
	{
		if (IInteractionExtension* Extension = Cast<IInteractionExtension>(Component))
		{
			Extensions.Add(Extension);
		}
	}
	return Extensions;
}

void UPlayerInteractionComponent::HandleNotebookClose()
{
	// 다른 물건을 사용하는 중에는 수첩을 닫지 않습니다.
	if (GetActiveInteraction())
	{
		return;
	}

	AActor* Target = FocusedActor.Get();
	if (IsFocusBlockedFor(Target))
	{
		return;
	}

	AMemoNotebookActor* Notebook =
		Cast<AMemoNotebookActor>(Target);

	if (Notebook &&
		IInteractable::Execute_CanInteract(Notebook, GetOwner()))
	{
		Notebook->CloseNotebook();
	}
}
