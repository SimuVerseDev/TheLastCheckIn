#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Core/GameFlow/HotelPhaseSettings.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/Time/GameTimeMath.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Systems/Night/Night/Anomaly/AnomalyManagerSubsystem.h"

namespace HotelDebugCommands
{
	// 정수 형식과 입력 범위 확인
	static bool ParseNumber(const FString& Text, int32 Min, int32 Max, int32& OutValue)
	{
		int64 Value = 0;
		for (TCHAR Digit : Text)
		{
			if (Digit < '0' || Digit > '9')
			{
				return false;
			}

			Value = Value * 10 + (Digit - '0');
			if (Value > Max)
			{
				return false;
			}
		}

		OutValue = static_cast<int32>(Value);
		return !Text.IsEmpty() && Value >= Min;
	}

	static void SetGameTime(const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
	{
		const UHotelPhaseSettings* Settings = UHotelPhaseSettings::Get();
		int32 Day, Hour, Minute;
		if (Args.Num() != 3 || !ParseNumber(Args[0], 1, Settings->MaxDays, Day)
			|| !ParseNumber(Args[1], 0, 23, Hour) || !ParseNumber(Args[2], 0, 59, Minute))
		{
			Out.Logf(TEXT("SetGameTime <일차 1~%d> <시 0~23> <분 0~59>  예) SetGameTime 2 0 50"),
				Settings->MaxDays);
			return;
		}

		if (!World || !World->IsGameWorld())
		{
			Out.Log(TEXT("게임 실행 중에만 시간 변경 가능"));
			return;
		}

		if (Hour >= Settings->SettlementStartHour && Hour < Settings->DayStartHour)
		{
			Out.Log(TEXT("정산 시간대로 이동 불가"));
			return;
		}

		auto* Phase = World->GetSubsystem<UHotelPhaseSubsystem>();
		auto* Clock = World->GetSubsystem<UGameClockSubsystem>();
		auto* Anomalies = World->GetSubsystem<UAnomalyManagerSubsystem>();
		if (!Phase || !Clock || !Anomalies)
		{
			Out.Log(TEXT("게임 시간 또는 이상현상 시스템 초기화 필요"));
			return;
		}

		if (!Anomalies->GetRunningAnomalies().IsEmpty())
		{
			Out.Log(TEXT("진행 중인 이상현상 종료 후 시간 변경 가능"));
			return;
		}

		// 자정 이후 새벽도 같은 영업일에 포함
		const int32 AdjustedHour = Hour < Settings->DayStartHour ? Hour + 24 : Hour;
		const double TargetSeconds = GameTime::GetDayStartSeconds(Day - 1)
			+ GameTime::HoursToSeconds(AdjustedHour) + GameTime::MinutesToSeconds(Minute);
		const bool bRewindSameDay = Day == Phase->GetCurrentDay()
			&& TargetSeconds < Clock->GetTotalGameSeconds();

		if (!Phase->TrySetDebugTime(Day, TargetSeconds))
		{
			Out.Log(TEXT("현재 게임 상태에서는 시간 변경 불가"));
			return;
		}

		const int32 Remaining = Anomalies->RefreshDebugSchedule(bRewindSameDay);
		Out.Logf(TEXT("%d일차 %02d:%02d 이동 완료 (남은 예약 %d건)"), Day, Hour, Minute, Remaining);
	}

	static FAutoConsoleCommandWithWorldArgsAndOutputDevice SetGameTimeCommand(
		TEXT("SetGameTime"),
		TEXT("SetGameTime <Day> <Hour> <Minute>"),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&SetGameTime),
		ECVF_Cheat);
}

#endif
