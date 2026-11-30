#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ChaseDoll.generated.h"

class USoundBase;

UENUM(BlueprintType)
enum class EChaseDollState : uint8
{
	Idle,
	Stalking,
	Chasing,
	Caught
};

UCLASS()
class THELASTCHECKIN_API AChaseDoll : public ACharacter
{
	GENERATED_BODY()
	
public:
	AChaseDoll();
	virtual void Tick(float DeltaTime) override;
	
	UFUNCTION(BlueprintCallable, Category = "ChaseDoll")
	void StartChase();
	
	UFUNCTION(BlueprintCallable, Category = "ChaseDoll")
	bool IsSeenByPlayer() const
	{
		return bSeen;
	}
	UFUNCTION(BlueprintCallable, Category = "ChaseDoll")
	void StartStalking();
	
	UFUNCTION(BlueprintImplementableEvent, Category = "ChaseDoll")
	void OnChaseStarted();
	UFUNCTION(BlueprintImplementableEvent, Category = "ChaseDoll")
	void OnSeenChanged(bool bNowSeen);
	UFUNCTION(BlueprintImplementableEvent, Category = "ChaseDoll")
	void OnCaughtPlayer();
	
	UFUNCTION(BlueprintPure, Category = "ChaseDoll")
	EChaseDollState GetState() const
	{
		return State;
	}
	
protected:
	virtual void BeginPlay() override;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (ClampMin = "0.1"))
	float SpeedMultiplier = 1.3f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (Units = "cm"))
	float CatchDistance = 90.f;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll")
	bool bChaseOnBeginPlay = false;
	
	/*
	머리 / 몸통 / 발. 하나라도 보이면 true
	*/
	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Look", meta = (MakeEditWidget))
	TArray<FVector> LookPoints = 
	{
		FVector(0, 0, 60), FVector::ZeroVector, FVector(0, 0, -60)
	};
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (Units = "cm"))
	float StalkDistance = 250.f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Sound")
	TObjectPtr<USoundBase> FootstepSound;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Sound", meta = (Units = "cm"))
	float StrideLength = 40.f;
private:
	void TickStalking();
	void TickChasing();
	void MoveToPlayer(float AcceptanceRadius);
	void UpdateFootsteps();
	void SetSeen(bool bNewSeen);
	void Catch();

	FVector LastStepLocation = FVector::ZeroVector;
	float StepAccum = 0.f;
	bool CheckSeen() const;
	
	EChaseDollState State = EChaseDollState::Idle;
	bool bSeen = false;
};