#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/GameFlow/Enums/HotelPhaseTypes.h"
#include "Systems/Night/Night/Anomaly/AnomalyTypes.h"
#include "Systems/Night/Night/Anomaly/AnomalyNightPlan.h"
#include "AnomalyManagerSubsystem.generated.h"

class AAnomalyBase;
class UGameClockSubsystem;
class UHotelPhaseSubsystem;
class UDailySettlementSubsystem;
class APlayerController;

UCLASS()
class THELASTCHECKIN_API UAnomalyManagerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category="Night|Anomaly")
	void RegisterAnomaly(AAnomalyBase* Anomaly);

	UFUNCTION(BlueprintCallable, Category="Night|Anomaly")
	bool StartAnomalyById(FName AnomalyId);

	UFUNCTION(BlueprintPure, Category="Night|Anomaly")
	AAnomalyBase* FindAnomaly(FName AnomalyId) const;
	UFUNCTION(BlueprintPure, Category="Night|Anomaly")
	TArray<AAnomalyBase*> GetRunningAnomalies() const;

#if !UE_BUILD_SHIPPING
	// 시간 이동 후 남은 일정 갱신 및 예약 건수 반환
	int32 RefreshDebugSchedule(bool bRewindSameDay);
#endif

private:
	UFUNCTION() void HandleAnomalyStateChanged(AAnomalyBase* Anomaly, EAnomalyState OldState, EAnomalyState NewState);
	UFUNCTION() void HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds);
	UFUNCTION() void HandlePhaseChanged(EHotelPhase OldPhase, EHotelPhase NewPhase);
	UFUNCTION() void HandlePlayerDied(APlayerController* PC);
	void RecordResult(const AAnomalyBase* Anomaly);
	void FailRunningAnomalies();
	
	UFUNCTION() void HandleDayStarted(int32 Day);
	// Hour가 DayStartHour 이전이면 다음 날 새벽으로 계산
	double GetScheduleSeconds(int32 Day, int32 Hour, int32 Minute) const;

	/*
	오늘 시간표에서 예약된 이벤트 하나
	*/
	struct FPlannedEvent
	{
		EScheduleEventKind Kind = EScheduleEventKind::Anomaly;
		FName EventId;
		double Seconds = 0.0;
	};
	TArray<FPlannedEvent> PlannedEvents;

	void FireEvent(const FPlannedEvent& Event, double CurrentSeconds);
	bool PlayOmen(FName AnomalyId);
	int32 PlayScare(FName ScareId);

	UPROPERTY() TObjectPtr<UGameClockSubsystem> Clock;
	UPROPERTY() TObjectPtr<UHotelPhaseSubsystem> Phase;
	UPROPERTY() TObjectPtr<UDailySettlementSubsystem> Settlement;
	UPROPERTY() TArray<TWeakObjectPtr<AAnomalyBase>> Anomalies;
	TMap<TWeakObjectPtr<AAnomalyBase>, double> StartSeconds;

	int32 PlanDay = 0;
};
