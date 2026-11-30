#pragma once

#include "CoreMinimal.h"
#include "Scare/ScareBase.h"
#include "ChaseDollSpawner.generated.h"

class AChaseDoll;
class USoundBase;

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

protected:
	virtual void BeginPlay() override;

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
	void SpawnBehindPlayer();
	bool FindSpawnPoint(FVector& OutLocation) const;

	UPROPERTY()
	TObjectPtr<AChaseDoll> SpawnedDoll;

	FTimerHandle BlackoutTimer;
	FTimerHandle TestTimer;
};