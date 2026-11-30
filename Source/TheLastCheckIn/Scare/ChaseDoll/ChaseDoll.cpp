#include "Scare/ChaseDoll/ChaseDoll.h"

#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"

AChaseDoll::AChaseDoll()
{
	PrimaryActorTick.bCanEverTick = true;

	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();

	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
}

void AChaseDoll::BeginPlay()
{
	Super::BeginPlay();
	
	if (const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		GetCharacterMovement()->MaxWalkSpeed =
			Player->GetCharacterMovement()->MaxWalkSpeed * SpeedMultiplier;
	}

	if (bChaseOnBeginPlay)
	{
		StartChase();
	}
}

void AChaseDoll::StartChase()
{
	if (State != EChaseDollState::Idle) return;
	State = EChaseDollState::Chasing;
}

void AChaseDoll::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State != EChaseDollState::Chasing)
	{
		return;
	}
	
	SetSeen(CheckSeen());
	if (bSeen)
	{
		return;
	}
	
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	AAIController* AI = Cast<AAIController>(GetController());
	if (!Player || !AI)
	{
		return;
	}
	if (FVector::Dist(GetActorLocation(), Player->GetActorLocation()) <= CatchDistance)
	{
		Catch();
		return;
	}
	if (AI->GetMoveStatus() != EPathFollowingStatus::Moving)
	{
		AI->MoveToActor(Player, CatchDistance * 0.5f);
	}
}

bool AChaseDoll::CheckSeen() const
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !PC->PlayerCameraManager) return false;

	int32 SizeX = 0, SizeY = 0;
	PC->GetViewportSize(SizeX, SizeY);
	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChaseDollLook), false, this);
	Params.AddIgnoredActor(PC->GetPawn());

	for (const FVector& Local : LookPoints)
	{
		const FVector Point = GetActorTransform().TransformPosition(Local);

		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Point, Screen)) continue;
		if (Screen.X < 0 || Screen.Y < 0 || Screen.X > SizeX || Screen.Y > SizeY) continue;

		if (!GetWorld()->LineTraceTestByChannel(CamLoc, Point, ECC_Visibility, Params))
		{
			return true;
		}
	}
	return false;
}

void AChaseDoll::SetSeen(bool bNewSeen)
{
	if (bSeen == bNewSeen) return;
	bSeen = bNewSeen;

	if (bSeen)
	{
		if (AAIController* AI = Cast<AAIController>(GetController()))
		{
			AI->StopMovement();
		}
		if (GetCharacterMovement()->IsMovingOnGround())
		{
			GetCharacterMovement()->StopMovementImmediately();
		}
	}
	OnSeenChanged(bSeen);
}

void AChaseDoll::Catch()
{
	State = EChaseDollState::Caught;
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
	OnCaughtPlayer();
}