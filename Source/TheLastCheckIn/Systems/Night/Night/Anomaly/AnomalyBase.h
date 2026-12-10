#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/Night/Night/Anomaly/AnomalyTypes.h"
#include "AnomalyBase.generated.h"

class AAnomalyBase;
class AHotelPhoneActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FAnomalyStateChanged,
	AAnomalyBase*, Anomaly,
	EAnomalyState, OldState,
	EAnomalyState, NewState);

// Base for every anomaly. Children only decide how it looks and how it is solved.
UCLASS(Abstract)
class THELASTCHECKIN_API AAnomalyBase : public AActor
{
	GENERATED_BODY()
public:
	AAnomalyBase();

	/*
	called by the manager.
	*/
	UFUNCTION(BlueprintCallable, Category="Night|Anomaly")
	virtual bool StartAnomaly();
	UFUNCTION(BlueprintCallable, Category="Night|Anomaly")
	virtual bool Escalate();
	UFUNCTION(BlueprintCallable, Category="Night|Anomaly")
	virtual bool Fail();

	/*
	Called by the child when the player solves it.
	*/
	UFUNCTION(BlueprintCallable, Category="Night|Anomaly")
	virtual bool Resolve();

	bool CancelForRestore();

	UFUNCTION(BlueprintPure, Category="Night|Anomaly")
	EAnomalyState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category="Night|Anomaly")
	bool IsRunning() const;

	UPROPERTY(BlueprintAssignable, Category="Night|Anomaly")
	FAnomalyStateChanged OnStateChanged;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly")
	FName AnomalyId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly")
	FText DisplayName;
	
	/*
	Game minutes after start before it escalates (60 = 1 game hour).
	*/
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly", meta=(ClampMin="1"))
	int32 EscalateAfterMinutes = 60;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly|Schedule")
	bool bAutoSchedule = true;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly|Schedule", meta=(ClampMin="0", ClampMax="23"))
	int32 EarliestStartHour = 22; // if rest, 20
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly|Schedule", meta=(ClampMin="0", ClampMax="23"))
	int32 LatestStartHour = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Night|Anomaly|Schedule", meta=(ClampMin="0", ClampMax="1"))
	float SpawnChance = 1.0f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void RaiseComplaint(const FText& Message);
	void ClearComplaint();
	bool HasComplaint() const { return bComplaintActive; }
	void ApplyComplaintPenalty() const;

	UPROPERTY(EditInstanceOnly, Category="Night|Anomaly|Complaint")
	TObjectPtr<AHotelPhoneActor> Phone;

	UFUNCTION(BlueprintImplementableEvent, Category="Night|Anomaly")
	void OnAnomalyStarted();
	UFUNCTION(BlueprintImplementableEvent, Category="Night|Anomaly")
	void OnAnomalyEscalated();
	UFUNCTION(BlueprintImplementableEvent, Category="Night|Anomaly")
	void OnAnomalyResolved();
	UFUNCTION(BlueprintImplementableEvent, Category="Night|Anomaly")
	void OnAnomalyFailed();

private:
	bool TrySetState(EAnomalyState NewState);

	EAnomalyState State = EAnomalyState::Idle;
	bool bComplaintActive = false;
};