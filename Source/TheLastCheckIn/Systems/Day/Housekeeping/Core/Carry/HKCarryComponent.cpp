#include "Systems/Day/Housekeeping/Core/Carry/HKCarryComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Systems/Day/Housekeeping/Core/Carry/HKPhysicsPickupActor.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "Systems/Day/Housekeeping/Objects/Blanket/HKBlanketActor.h"
#include "EngineUtils.h"
#include "Core/Interaction/PlayerInteractionComponent.h"
#include "Core/Interaction/Interactable.h"
#include "Systems/Day/Housekeeping/Objects/Trash/HKTrashBinComponent.h"
#include "Components/SceneComponent.h"

UHKCarryComponent::UHKCarryComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

/*
virtual
*/
void UHKCarryComponent::BeginPlay()
{
	Super::BeginPlay();
	PhysicsHandle = NewObject<UPhysicsHandleComponent>(GetOwner(), TEXT("HKPhysicsHandle"));
	PhysicsHandle->RegisterComponent();
}

void UHKCarryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Drop();
	Super::EndPlay(EndPlayReason);
}

void UHKCarryComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsCarrying())
	{
		return;
	}
	FVector HoldLocation;
	FRotator ViewRotation;
	if (!GetViewTransform(HoldLocation, ViewRotation))
	{
		Release(false);
		return;
	}
	if (DeltaTime > KINDA_SMALL_NUMBER)
	{
		const FVector FrameVelocity = (HoldLocation - LastHoldLocation) / DeltaTime;
		HoldVelocity = FMath::VInterpTo(HoldVelocity, FrameVelocity, DeltaTime, 20.0f);
	}
	LastHoldLocation = HoldLocation;
	/*
	if picking blanket
	*/
	if (AHKBlanketActor* Blanket = CarriedBlanket.Get())
	{
		Blanket->SetGrabTarget(HoldLocation);
		return;
	}

	// A = CarriedComponent->GetComponentLocation(): 들고 있는 물체가 지금 실제로 있는 위치
	// B = HoldLocation: 물체가 있어야 할 위치
	// FVector::Dist(A, B)는 두 점 사이의 거리(cm)를 구하는 함수  
	if (!IsValid(CarriedComponent) || !CarriedComponent->IsSimulatingPhysics() || FVector::Dist(CarriedComponent->GetComponentLocation(), HoldLocation) > BreakDistance)
	{
		Release(false);
		return;
	}

	const FQuat YawQuat = FRotator(0.0f, ViewRotation.Yaw, 0.0f).Quaternion();
	PhysicsHandle->SetTargetLocationAndRotation(HoldLocation, (YawQuat * RotationOffset).Rotator());
}

bool UHKCarryComponent::TryPickup(UPrimitiveComponent* Target)
{
	// 기존 코드의 맨 처음 있던 IsSimulatingPhysics() 조건은 이불 때문에 제거하거나 아래로 내려야 합니다.
	if (IsCarrying() || !PhysicsHandle || !IsValid(Target))
	{
		return false;
	}
	FVector HoldLocation;
	FRotator ViewRotation;
	if (!GetViewTransform(HoldLocation, ViewRotation))
	{
		return false;
	}
	
	/*
	blanket
	*/
	if (AHKBlanketActor* Blanket = Cast<AHKBlanketActor>(Target->GetOwner()))
	{
		const APawn* Pawn = Cast<APawn>(GetOwner());
		const FVector RayStart = Pawn->GetPawnViewLocation();
		const FVector RayEnd = RayStart + ViewRotation.Vector() * 300.0f;
		const int32 ParticleIndex = Blanket->FindParticleNearRay(RayStart, RayEnd, 30.0f); // 이불을 이루는 점(파티클) 중 몇 번째 점
		if (ParticleIndex == INDEX_NONE)
		{
			return false;
		}

		Blanket->Grab(ParticleIndex);
		CarriedBlanket = Blanket;
		CarriedComponent = Target;
		LastHoldLocation = HoldLocation;
		HoldVelocity = FVector::ZeroVector;
		
		OnPickedUp.Broadcast(Target);
		return true;
	}
	
	// else
	if (!Target->IsSimulatingPhysics() || Target->GetMass() > MaxCarryMass)
	{
		return false;
	}
    
	CarriedComponent = Target;
	LastHoldLocation = HoldLocation;
	HoldVelocity = FVector::ZeroVector;
	const FQuat YawQuat = FRotator(0.0f, ViewRotation.Yaw, 0.0f).Quaternion();
	
	FQuat TargetQuat = Target->GetComponentQuat();
	AHKPhysicsPickupActor* Pickup = Cast<AHKPhysicsPickupActor>(Target->GetOwner());
	if (Pickup && Pickup->ShouldStayUprightWhileCarried())
	{
		TargetQuat = FRotator(0.0f, Target->GetComponentRotation().Yaw, 0.0f).Quaternion();
	}
	RotationOffset = YawQuat.Inverse() * TargetQuat;
    
	SavedPawnResponse = Target->GetCollisionResponseToChannel(ECC_Pawn);
	Target->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Target->WakeRigidBody();
	PhysicsHandle->GrabComponentAtLocationWithRotation(Target, NAME_None, Target->GetComponentLocation(), Target->GetComponentRotation());
	
	if (Pickup)
	{
		Pickup->NotifyPickedUp(GetOwner());
	}
	OnPickedUp.Broadcast(Target);
	return true;
}

void UHKCarryComponent::Drop()
{
	if (IsCarrying())
	{
		Release(true);
	}
}

UHKTrashBinComponent* UHKCarryComponent::GetHeldTrashBin() const
{
	AActor* Owner = GetOwner();

	if (!IsValid(Owner))
	{
		return nullptr;
	}

	// BP 도구처럼 E로 들고 있는 액터를 먼저 확인합니다.
	if (UPlayerInteractionComponent* Interaction =
		Owner->FindComponentByClass<UPlayerInteractionComponent>())
	{
		AActor* ActiveActor = Interaction->GetActiveInteraction();

		if (IsValid(ActiveActor))
		{
			if (UHKTrashBinComponent* Bin =
				ActiveActor->FindComponentByClass<UHKTrashBinComponent>())
			{
				return Bin;
			}
		}
	}

	// 플레이어의 물리 핸들로 들고 있는 경우도 확인합니다.
	TInlineComponentArray<UPhysicsHandleComponent*> Handles(Owner);

	for (const UPhysicsHandleComponent* Handle : Handles)
	{
		if (!IsValid(Handle))
		{
			continue;
		}

		const UPrimitiveComponent* Grabbed =
			Handle->GetGrabbedComponent();

		AActor* HeldActor =
			IsValid(Grabbed) ? Grabbed->GetOwner() : nullptr;

		if (!IsValid(HeldActor))
		{
			continue;
		}

		if (UHKTrashBinComponent* Bin =
			HeldActor->FindComponentByClass<UHKTrashBinComponent>())
		{
			return Bin;
		}
	}

	return nullptr;
}

bool UHKCarryComponent::CanAbsorbTrash() const
{
	const USceneComponent* Target = GetTrashAbsorbTarget();

	AActor* TargetOwner =
		IsValid(Target) ? Target->GetOwner() : nullptr;

	const UHKTrashBinComponent* Bin = IsValid(TargetOwner)
		? TargetOwner->FindComponentByClass<UHKTrashBinComponent>()
		: nullptr;

	return IsValid(Bin) && Bin->CanAcceptTrash(1);
}

USceneComponent* UHKCarryComponent::GetTrashAbsorbTarget() const
{
	// 손에 든 쓰레기통의 투입구를 우선합니다.
	if (const UHKTrashBinComponent* Bin = GetHeldTrashBin())
	{
		AActor* BinActor = Bin->GetOwner();

		if (!IsValid(BinActor))
		{
			return nullptr;
		}

		TInlineComponentArray<USceneComponent*> Components(BinActor);

		for (USceneComponent* Component : Components)
		{
			if (IsValid(Component)
				&& Component->ComponentHasTag(TrashAbsorbPointTag))
			{
				return Component;
			}
		}

		// 들고 있는 쓰레기통에 투입구가 없으면 흡수하지 않습니다.
		return nullptr;
	}

	// 기존에 별도로 등록한 투입구를 확인합니다.
	if (USceneComponent* Target = TrashAbsorbTarget.Get())
	{
		return Target;
	}

	// 기존 플레이어 물리 핸들 기반의 투입구 탐색을 유지합니다.
	TInlineComponentArray<UPhysicsHandleComponent*> Handles(GetOwner());

	for (const UPhysicsHandleComponent* Handle : Handles)
	{
		if (!IsValid(Handle))
		{
			continue;
		}

		const UPrimitiveComponent* Grabbed =
			Handle->GetGrabbedComponent();

		AActor* HeldActor =
			IsValid(Grabbed) ? Grabbed->GetOwner() : nullptr;

		if (!IsValid(HeldActor))
		{
			continue;
		}

		TInlineComponentArray<USceneComponent*> Components(HeldActor);

		for (USceneComponent* Component : Components)
		{
			if (IsValid(Component)
				&& Component->ComponentHasTag(TrashAbsorbPointTag))
			{
				return Component;
			}
		}
	}

	return nullptr;
}

bool UHKCarryComponent::AllowsFocusOn(AActor* Target) const
{
	if (!IsValid(CarriedComponent)
		|| !IsValid(Target)
		|| Target == CarriedComponent->GetOwner()
		|| !Target->Implements<UInteractable>())
	{
		return false;
	}

	AActor* Interactor = GetOwner();
	return IInteractable::Execute_CanInteractWhileCarrying(Target, Interactor)
		&& IInteractable::Execute_CanInteract(Target, Interactor);
}

bool UHKCarryComponent::ReleaseForPlacement(UPrimitiveComponent* ExpectedComponent)
{
	if (!IsValid(ExpectedComponent)
		|| CarriedComponent != ExpectedComponent
		|| CarriedBlanket.IsValid())
	{
		return false;
	}

	// 일반 Drop과 달리 손의 이동 속도를 전달하지 않는다.
	Release(false);
	if (IsCarrying())
	{
		return false;
	}

	if (IsValid(ExpectedComponent) && ExpectedComponent->IsSimulatingPhysics())
	{
		ExpectedComponent->SetPhysicsLinearVelocity(FVector::ZeroVector);
		ExpectedComponent->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	return true;
}

void UHKCarryComponent::GetIgnoredActors(TArray<AActor*>& IgnoredActors) const
{
	if (IsValid(CarriedComponent))
	{
		AActor* HeldActor = CarriedComponent->GetOwner();
		if (IsValid(HeldActor))
		{
			IgnoredActors.AddUnique(HeldActor);
			TArray<AActor*> AttachedActors;
			HeldActor->GetAttachedActors(AttachedActors, true, true);
			IgnoredActors.Append(AttachedActors);
		}
	}

	// 기존 쓰레기 투입구 예외는 유지한다.
	if (const USceneComponent* Target = GetTrashAbsorbTarget())
	{
		IgnoredActors.AddUnique(Target->GetOwner());
	}
}

AActor* UHKCarryComponent::FindInteractionTarget(const FVector& Start, const FVector& End) const
{
	for (TActorIterator<AHKBlanketActor> It(GetWorld()); It; ++It)
	{
		if (!It->IsGrabbed() && It->FindParticleNearRay(Start, End, BlanketGrabRadius) != INDEX_NONE)
		{
			return *It;
		}
	}
	return nullptr;
}

FText UHKCarryComponent::GetBlockingPrompt() const
{
	return NSLOCTEXT("Housekeeping", "CarryReleasePrompt", "[LMB 떼기] 놓기");
}

bool UHKCarryComponent::GetViewTransform(FVector& OutHoldLocation, FRotator& OutViewRotation) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (!Controller)
	{
		return false;
	}
	// GetPawnViewLocation() : 위치 정보 반환 || GetControlRotation() : 회전 정보 반환
	OutViewRotation = Controller->GetControlRotation();
	OutHoldLocation = Pawn->GetPawnViewLocation() + OutViewRotation.Vector() * HoldDistance;
	return true;
}

void UHKCarryComponent::Release(bool bInheritHandVelocity)
{
	UPrimitiveComponent* Released = CarriedComponent;
	CarriedComponent = nullptr;
	/*
	blanket
	*/
	if (AHKBlanketActor* Blanket = CarriedBlanket.Get())
	{
		CarriedBlanket.Reset();
		const FVector ThrowVelocity = bInheritHandVelocity ? (HoldVelocity * ThrowVelocityScale).GetClampedToMaxSize(MaxThrowSpeed) : FVector::ZeroVector;
		Blanket->Release(ThrowVelocity);
		
		HoldVelocity = FVector::ZeroVector;
		OnReleased.Broadcast(Released, ThrowVelocity.Size() >= ThrowSpeedThreshold);
		return;
	}
	
	if (PhysicsHandle)
	{
		PhysicsHandle->ReleaseComponent();
	}
	if (!IsValid(Released))
	{
		return;
	}
	Released->SetCollisionResponseToChannel(ECC_Pawn, SavedPawnResponse);
	bool bThrown = false;
	if (bInheritHandVelocity)
	{
		const FVector ThrowVelocity = (HoldVelocity * ThrowVelocityScale).GetClampedToMaxSize(MaxThrowSpeed);
		Released->SetPhysicsLinearVelocity(ThrowVelocity);
		bThrown = ThrowVelocity.Size() >= ThrowSpeedThreshold;
	}
	HoldVelocity = FVector::ZeroVector;
	OnReleased.Broadcast(Released, bThrown);
	if (AHKPhysicsPickupActor* Pickup = Cast<AHKPhysicsPickupActor>(Released->GetOwner()))
	{
		Pickup->NotifyReleased(bThrown);
	}
}


