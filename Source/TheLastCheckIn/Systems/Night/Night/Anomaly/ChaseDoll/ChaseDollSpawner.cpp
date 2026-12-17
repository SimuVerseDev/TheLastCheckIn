#include "Systems/Night/Night/Anomaly/ChaseDoll/ChaseDollSpawner.h"

#include "Systems/Night/Night/Anomaly/ChaseDoll/ChaseDoll.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Core/GameFlow/HotelPhaseSettings.h"

void AChaseDollSpawner::BeginPlay()
{
	Super::BeginPlay();
	if (TestTriggerDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(TestTimer, this, &AChaseDollSpawner::Trigger, TestTriggerDelay, false);
	}
	if (UGameClockSubsystem* Clock = GetWorld()->GetSubsystem<UGameClockSubsystem>())
	{
		Clock->OnTimeAdvanced.AddDynamic(this, &AChaseDollSpawner::HandleTimeAdvanced);
	}
	Phase = GetWorld()->GetSubsystem<UHotelPhaseSubsystem>();
	if (Phase)
	{
		Phase->OnPlayerDied.AddDynamic(this, &ThisClass::HandleDollCaught);
		Phase->OnPhaseChanged.AddDynamic(this, &ThisClass::HandlePhaseChanged);
	}
}

void AChaseDollSpawner::Trigger()
{
	if (!DollClass || IsValid(SpawnedDoll)) return;
	
	/*
	암전
	*/
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Cam->StartCameraFade(0.f, 1.f, 0.05f, FLinearColor::Black, false, true);
	}
	if (GiggleSound)
	{
		GiggleAudio = UGameplayStatics::SpawnSound2D(this, GiggleSound);
	}
	GetWorldTimerManager().SetTimer(BlackoutTimer, this, &AChaseDollSpawner::SpawnBehindPlayer, BlackoutDuration, false);
}

void AChaseDollSpawner::SpawnBehindPlayer()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	FVector SpawnLoc;
	if (Player && FindSpawnPoint(SpawnLoc))
	{
		const FRotator FacePlayer = (Player->GetActorLocation() - SpawnLoc).GetSafeNormal2D().Rotation();

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		SpawnedDoll = GetWorld()->SpawnActor<AChaseDoll>(DollClass, SpawnLoc, FacePlayer, Params);
		if (SpawnedDoll)
		{
			SpawnedDoll->StartStalking();
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[ChaseDoll] 플레이어 뒤에 스폰할 자리를 못 찾음"));
	}
	
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Cam->StartCameraFade(1.f, 0.f, 0.3f, FLinearColor::Black, false, false);
	}

	if (IsValid(GiggleAudio))
	{
		GiggleAudio->FadeOut(0.3f, 0.f);
	}
	GiggleAudio = nullptr;
}

bool AChaseDollSpawner::FindSpawnPoint(FVector& OutLocation) const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Player || !Nav) return false;

	const float HalfHeight = DollClass->GetDefaultObject<AChaseDoll>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector PlayerLoc = Player->GetActorLocation();
	const FVector Back = -Player->GetActorForwardVector().GetSafeNormal2D();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChaseDollSpawn), false, Player);

	for (const float Dist : SpawnDistances)
	{
		FNavLocation NavLoc;
		if (!Nav->ProjectPointToNavigation(PlayerLoc + Back * Dist, NavLoc)) continue;

		const FVector Candidate = NavLoc.Location + FVector(0, 0, HalfHeight);
		
		if (GetWorld()->LineTraceTestByChannel(PlayerLoc, Candidate, ECC_Visibility, Params)) continue;

		OutLocation = Candidate;
		return true;
	}
	return false;
}

void AChaseDollSpawner::DespawnDoll()
{
	if (!IsValid(SpawnedDoll) || GetWorldTimerManager().IsTimerActive(BlackoutTimer)) return;

	SetBlackout(true, 0.05f);
	GetWorldTimerManager().SetTimer(BlackoutTimer, this, &AChaseDollSpawner::FinishTimedDespawn, 0.3f, false);
}

void AChaseDollSpawner::FinishTimedDespawn()
{
	if (IsValid(SpawnedDoll) && SpawnedDoll->GetState() == EChaseDollState::Caught)
	{
		SetBlackout(false, 0.3f);
		return;
	}
	FinishDespawn();
}

void AChaseDollSpawner::HandleDollCaught(APlayerController* PC)
{
	FinishDespawn();
}

void AChaseDollSpawner::FinishDespawn()
{
	if (IsValid(SpawnedDoll))
	{
		SpawnedDoll->Destroy();
	}
	SpawnedDoll = nullptr;
	SetBlackout(false, 0.3f);
}

void AChaseDollSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameClockSubsystem* Clock = GetWorld()->GetSubsystem<UGameClockSubsystem>())
	{
		Clock->OnTimeAdvanced.RemoveDynamic(this, &AChaseDollSpawner::HandleTimeAdvanced);
	}
	if (Phase)
	{
		Phase->OnPlayerDied.RemoveAll(this);
	}
	if (IsValid(GiggleAudio))
	{
		GiggleAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

void AChaseDollSpawner::HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds)
{
	if (!IsValid(SpawnedDoll) || SpawnedDoll->GetState() == EChaseDollState::Caught) return;

	const UGameClockSubsystem* Clock = GetWorld()->GetSubsystem<UGameClockSubsystem>();
	const int32 Hour = Clock->GetHour();
	
	if (Hour >= DespawnHour && Hour < UHotelPhaseSettings::Get()->DayStartHour)
	{
		DespawnDoll();
	}
}

void AChaseDollSpawner::HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase)
{
	if (NewPhase == EHotelPhase::Night) return;
	if (IsValid(SpawnedDoll) && SpawnedDoll->GetState() == EChaseDollState::Caught) return;

	const bool bPendingBlackout = GetWorldTimerManager().IsTimerActive(BlackoutTimer);
	GetWorldTimerManager().ClearTimer(BlackoutTimer);

	if (IsValid(GiggleAudio))
	{
		GiggleAudio->Stop();
	}
	GiggleAudio = nullptr;

	if (IsValid(SpawnedDoll))
	{
		FinishDespawn();
	}
	else if (bPendingBlackout)
	{
		SetBlackout(false, 0.3f);
	}
}

void AChaseDollSpawner::SetBlackout(bool bOn, float FadeTime)
{
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Cam->StartCameraFade(bOn ? 0.f : 1.f, bOn ? 1.f : 0.f, FadeTime, FLinearColor::Black, false, bOn);
	}
}