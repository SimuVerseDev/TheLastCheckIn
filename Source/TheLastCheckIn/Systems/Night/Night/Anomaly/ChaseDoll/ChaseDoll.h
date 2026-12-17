#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ChaseDoll.generated.h"

class USoundBase;
class ULevelSequence;
class ULevelSequencePlayer;
class UHotelPhaseSubsystem;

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
	UFUNCTION(BlueprintImplementableEvent, Category = "ChaseDoll")
	void OnKnockedBack();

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

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Knockback", meta = (Units = "cm/s"))
	float MinKnockbackSpeed = 300.f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Knockback")
	float KnockbackScale = 0.1f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Knockback", meta = (Units = "cm/s"))
	float MaxKnockbackSpeed = 1000.f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Knockback", meta = (Units = "cm/s"))
	float KnockbackUpSpeed = 150.f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Catch")
	TObjectPtr<ULevelSequence> CatchSequence;
private:
	UPROPERTY() 
	TObjectPtr<UHotelPhaseSubsystem> Phase;

	// bPauseAtEnd로 멈춰 있는 포획 시퀀스. 사망 처리 때 Stop()으로 카메라·플레이어 숨김 복구
	UPROPERTY()
	TObjectPtr<ULevelSequencePlayer> CatchSequencePlayer;
	
	UFUNCTION()
	void HandleCatchSequenceFinished();
	void PlayCatchSequence();

	UFUNCTION()
	void HandleCapsuleHit(UPrimitiveComponent* HitComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);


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