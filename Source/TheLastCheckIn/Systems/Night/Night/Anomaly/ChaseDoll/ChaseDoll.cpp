#include "Systems/Night/Night/Anomaly/ChaseDoll/ChaseDoll.h"

#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "LevelSequence.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Components/CapsuleComponent.h"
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

	GetCapsuleComponent()->SetNotifyRigidBodyCollision(true);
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
	
	LastStepLocation = GetActorLocation();

	GetCapsuleComponent()->OnComponentHit.AddDynamic(this, &AChaseDoll::HandleCapsuleHit);
	
	Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>();
}

void AChaseDoll::StartChase()
{
	if (State != EChaseDollState::Idle) return;
	State = EChaseDollState::Chasing;
}

void AChaseDoll::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateFootsteps();

	switch (State)
	{
	case EChaseDollState::Stalking: 
		TickStalking(); 
		break;
	case EChaseDollState::Chasing:  
		TickChasing();  
		break;
	default: 
		break;
	}
}

void AChaseDoll::TickStalking()
{
	if (CheckSeen())
	{
		State = EChaseDollState::Chasing;
		SetSeen(true);
		OnChaseStarted();
		return;
	}
	MoveToPlayer(StalkDistance);
}

void AChaseDoll::TickChasing()
{
	SetSeen(CheckSeen());
	if (bSeen) return;

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) return;

	if (FVector::Dist(GetActorLocation(), Player->GetActorLocation()) <= CatchDistance)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ChaseDollCatch), false, this);
		Params.AddIgnoredActor(Player);
		if (!GetWorld()->LineTraceTestByChannel(GetActorLocation(), Player->GetActorLocation(), ECC_Visibility, Params))
		{
			Catch();
			return;
		}
	}
	MoveToPlayer(CatchDistance * 0.5f);
}

void AChaseDoll::MoveToPlayer(float AcceptanceRadius)
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	AAIController* AI = Cast<AAIController>(GetController());
	if (!Player || !AI) return;

	if (AI->GetMoveStatus() != EPathFollowingStatus::Moving)
	{
		AI->MoveToActor(Player, AcceptanceRadius);
	}
}

void AChaseDoll::UpdateFootsteps()
{
	const FVector Loc = GetActorLocation();
	if (GetCharacterMovement()->IsMovingOnGround())
	{
		StepAccum += FVector::Dist2D(Loc, LastStepLocation);
		if (StepAccum >= StrideLength)
		{
			StepAccum = 0.f;
			if (FootstepSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, Loc);
			}
		}
	}
	LastStepLocation = Loc;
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
	PlayCatchSequence();
}

void AChaseDoll::PlayCatchSequence()
{
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!CatchSequence || !PC || !PC->PlayerCameraManager)
	{
		HandleCatchSequenceFinished();
		return;
	}

	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableMovementInput = true;
	Settings.bDisableLookAtInput = true;
	Settings.bHidePlayer = true;
	Settings.bHideHud = true;
	Settings.bPauseAtEnd = true;

	ALevelSequenceActor* SequenceActor = nullptr;
	CatchSequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(GetWorld(), CatchSequence, Settings, SequenceActor);
	if (!CatchSequencePlayer || !SequenceActor)
	{
		HandleCatchSequenceFinished();
		return;
	}

	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator CamYaw(0.f, PC->PlayerCameraManager->GetCameraRotation().Yaw, 0.f);

	SequenceActor->bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* Data = Cast<UDefaultLevelSequenceInstanceData>(SequenceActor->DefaultInstanceData))
	{
		Data->TransformOrigin = FTransform(CamYaw, CamLoc);
	}

	CatchSequencePlayer->OnFinished.AddDynamic(this, &AChaseDoll::HandleCatchSequenceFinished);
	CatchSequencePlayer->Play();
}

void AChaseDoll::HandleCatchSequenceFinished()
{
	OnCaughtPlayer();
	/*
	GetController()는 인형 자신의 컨트롤러를 돌려주기때문에 (this, 0)으로
	*/
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
	{
		return;
	}
	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);

	// 끝 프레임에 멈춘 시퀀스 해제 → 카메라·플레이어 숨김 원래대로
	if (CatchSequencePlayer)
	{
		CatchSequencePlayer->Stop();
		CatchSequencePlayer = nullptr;
	}

	if (Phase)
	{
		Phase->NotifyPlayerDied(PC);
	}
}

void AChaseDoll::StartStalking()
{
	if (State != EChaseDollState::Idle) return;
	State = EChaseDollState::Stalking;
}

void AChaseDoll::HandleCapsuleHit(UPrimitiveComponent* HitComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (State != EChaseDollState::Chasing) return;
	if (!OtherComp || !OtherComp->IsSimulatingPhysics()) return;

	const FVector OtherVel = OtherComp->GetPhysicsLinearVelocity();
	const float Speed = OtherVel.Size();
	if (Speed < MinKnockbackSpeed) return;

	const float Strength = FMath::Min(Speed * OtherComp->GetMass() * KnockbackScale, MaxKnockbackSpeed);
	const FVector Launch = OtherVel.GetSafeNormal2D() * Strength + FVector(0, 0, KnockbackUpSpeed);

	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
	LaunchCharacter(Launch, true, true);
	OnKnockedBack();
}