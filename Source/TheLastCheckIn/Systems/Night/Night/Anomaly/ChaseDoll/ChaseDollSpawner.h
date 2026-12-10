#pragma once

#include "CoreMinimal.h"
#include "Systems/Night/Scare/ScareBase.h"
#include "Core/GameFlow/Enums/HotelPhaseTypes.h"
#include "ChaseDollSpawner.generated.h"

class APlayerController; 
class UHotelPhaseSubsystem;
class AChaseDoll;
class USoundBase;
class UAudioComponent;

/*
DT
*/
UCLASS()
class THELASTCHECKIN_API AChaseDollSpawner : public AScareBase
{
	GENERATED_BODY()
public:
	virtual void Trigger() override;

	UFUNCTION(BlueprintCallable, Category = "ChaseDoll")
	void DespawnDoll();
	
	UFUNCTION() 
	void HandleDollCaught(APlayerController* PC);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (ClampMin = "1", ClampMax = "5"))
	int32 DespawnHour = 3;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll")
	TSubclassOf<AChaseDoll> DollClass;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll")
	TObjectPtr<USoundBase> GiggleSound;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (Units = "s"))
	float BlackoutDuration = 2.f;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll")
	TArray<float> SpawnDistances = { 300.f, 200.f, 120.f };

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Test", meta = (Units = "s"))
	float TestTriggerDelay = 0.f;

private:
	UPROPERTY() 
	TObjectPtr<UHotelPhaseSubsystem> Phase;
	
	UFUNCTION()
	void HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds);

	UFUNCTION()
	void HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase);

	void FinishDespawn();
	void FinishTimedDespawn();
	void SetBlackout(bool bOn, float FadeTime);
	void SpawnBehindPlayer();
	bool FindSpawnPoint(FVector& OutLocation) const;

	UPROPERTY()
	TObjectPtr<AChaseDoll> SpawnedDoll;

	UPROPERTY()
	TObjectPtr<UAudioComponent> GiggleAudio;

	FTimerHandle BlackoutTimer;
	FTimerHandle TestTimer;
};