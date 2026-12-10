#include "Systems/Night/Scare/StoryRadio.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Core/Time/GameClockSubsystem.h"
#include "Core/Time/GameTimeMath.h"
#include "Core/GameFlow/HotelPhaseSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Sound/SoundBase.h"
#include "Systems/Day/Phone/UI/PhoneSubtitleWidget.h"
#include "Core/UI/UILayers.h"

AStoryRadio::AStoryRadio()
{
	PrimaryActorTick.bCanEverTick = false;
	
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);

	/*
	자동 재생이 꺼진 오디오 컴포넌트
	*/
	RadioAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RadioAudio"));
	RadioAudio->SetupAttachment(Mesh);
	RadioAudio->bAutoActivate = false;

	/*
	트리거 판정용 박스 영역
	*/
	CounterZone = CreateDefaultSubobject<UBoxComponent>(TEXT("CounterZone"));
	CounterZone->SetupAttachment(Mesh);
	CounterZone->SetBoxExtent(FVector(150.f, 150.f, 100.f));
	CounterZone->SetCollisionProfileName(TEXT("Trigger"));

	/*
	시점 카메라 배치
	*/
	ViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));
	ViewCamera->SetupAttachment(Mesh);
	ViewCamera->SetRelativeLocation(FVector(-60.f, 0.f, 25.f));
}

/*
Interactable
*/

bool AStoryRadio::CanInteract_Implementation(AActor* Interactor) const
{
	return State == EStoryRadioState::Static;
}

FText AStoryRadio::GetInteractPrompt_Implementation(AActor* Interactor) const
{
	return ListenPrompt;
}

void AStoryRadio::Interact_Implementation(AActor* Interactor)
{
	if (State != EStoryRadioState::Static)
	{
		return;
	}

	const APawn* Pawn = Cast<APawn>(Interactor);
	APlayerController* PC =
		Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;

	if (PC)
	{
		StartListening(PC);
	}
}

void AStoryRadio::StartListening(APlayerController* PC)
{
	SetState(EStoryRadioState::Listening);
	ListenerPC = PC;
	
	if (UGameClockSubsystem* Clock =
		GetWorld()->GetSubsystem<UGameClockSubsystem>())
	{
		Clock->StopClock();
	}

	/* 
	Phone과 동일
	*/
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	PC->SetViewTargetWithBlend(
		this, CameraBlendTime, VTBlend_EaseInOut, 2.0f);
	
	RadioAudio->Stop();

	const float TuningDuration =
		TuningSound ? TuningSound->GetDuration() : 0.f;

	if (TuningSound && TuningDuration > 0.f)
	{
		RadioAudio->SetSound(TuningSound);
		RadioAudio->Play();

		GetWorldTimerManager().SetTimer(
			ListenTimer, this, &AStoryRadio::PlayNews,
			TuningDuration, false);
	}
	else
	{
		PlayNews();
	}
}

void AStoryRadio::PlayNews()
{
	if (!NewsSound)
	{
		FinishListening();
		return;
	}
	
	RadioAudio->SetSound(NewsSound);
	RadioAudio->Play();
	
	if (APlayerController* PC = ListenerPC.Get())
	{
		if (NewsSubtitles.Num() > 0)
		{
			SubtitleWidget = CreateWidget<UPhoneSubtitleWidget>(
				PC, UPhoneSubtitleWidget::StaticClass());
			if (SubtitleWidget)
			{
				SubtitleWidget->AddToViewport(UILayer::PhoneSubtitle);
				SubtitleIndex = 0;

				const float FirstDelay = NewsSubtitles[0].StartTime;
				if (FirstDelay > 0.f)
				{
					GetWorldTimerManager().SetTimer(
						SubtitleTimer, this, &AStoryRadio::ShowNextSubtitle,
						FirstDelay, false);
				}
				else
				{
					ShowNextSubtitle();
				}
			}
		}
	}

	GetWorldTimerManager().SetTimer(
		ListenTimer, this, &AStoryRadio::FinishListening,
		NewsSound->GetDuration() + NewsTailSeconds, false);
}

void AStoryRadio::FinishListening()
{
	GetWorldTimerManager().ClearTimer(ListenTimer);
	RadioAudio->Stop();
	HideSubtitle();

	if (APlayerController* PC = ListenerPC.Get())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			PC->SetViewTargetWithBlend(
				Pawn, CameraBlendTime, VTBlend_EaseInOut, 2.0f);
		}
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
	}
	ListenerPC.Reset();
	
	if (UWorld* World = GetWorld())
	{
		if (UGameClockSubsystem* Clock =
			World->GetSubsystem<UGameClockSubsystem>())
		{
			Clock->ResumeClock();
		}
	}
	SetState(EStoryRadioState::Done);
}


void AStoryRadio::BeginPlay()
{
	Super::BeginPlay();
	CounterZone->OnComponentBeginOverlap.AddDynamic(this, &AStoryRadio::HandleCounterBeginOverlap);
	
	WindowStartSeconds = GameTime::GetDayStartSeconds(BroadcastDay - 1) + GameTime::HoursToSeconds(StartHour);
	WindowEndSeconds = WindowStartSeconds + GameTime::HoursToSeconds(WindowHours);
	
	if (UWorld* World = GetWorld())
	{
		if (UGameClockSubsystem* Clock = World->GetSubsystem<UGameClockSubsystem>())
		{
			Clock->OnTimeAdvanced.AddDynamic(this, &AStoryRadio::HandleTimeAdvanced);
        		
			const double Now = Clock->GetTotalGameSeconds();
			HandleTimeAdvanced(Now, Now);
		}
		if (UHotelPhaseSubsystem* Phase = World->GetSubsystem<UHotelPhaseSubsystem>())
		{
			Phase->OnPlayerDied.AddUniqueDynamic(this, &AStoryRadio::HandlePlayerDied);
		}
	}
}

void AStoryRadio::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (State == EStoryRadioState::Listening)
	{
		FinishListening();
	}
	
	if (UWorld* World = GetWorld())
	{
		if (UGameClockSubsystem* Clock = World->GetSubsystem<UGameClockSubsystem>())
		{
			Clock->OnTimeAdvanced.RemoveDynamic(
				this, &AStoryRadio::HandleTimeAdvanced);
		}
		if (UHotelPhaseSubsystem* Phase = World->GetSubsystem<UHotelPhaseSubsystem>())
		{
			Phase->OnPlayerDied.RemoveAll(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AStoryRadio::HandlePlayerDied(APlayerController* PC)
{
	GetWorldTimerManager().ClearTimer(ListenTimer);
	RadioAudio->Stop();
	HideSubtitle();

	if (APlayerController* Listener = ListenerPC.Get())
	{
		if (APawn* Pawn = Listener->GetPawn())
		{
			Listener->SetViewTargetWithBlend(Pawn, 0.f);
		}
		Listener->SetIgnoreMoveInput(false);
		Listener->SetIgnoreLookInput(false);
	}
	ListenerPC.Reset();

	StaticEndSeconds = 0.0;
	SetState(EStoryRadioState::Off);
}

void AStoryRadio::HandleTimeAdvanced(double PreviousSeconds, double CurrentSeconds)
{
	if (State == EStoryRadioState::Static && CurrentSeconds >= StaticEndSeconds)
	{
		StopRadioAudio(StaticFadeOutSeconds);
		SetState(EStoryRadioState::Done);
		return;
	}
	
	if (CurrentSeconds >= WindowEndSeconds)
	{
		if (State == EStoryRadioState::Off || State == EStoryRadioState::Waiting)
		{
			SetState(EStoryRadioState::Done);
		}
		return;
	}
	
	if (State == EStoryRadioState::Off && CurrentSeconds >= WindowStartSeconds)
	{
		SetState(EStoryRadioState::Waiting);
		
		if (IsPlayerInCounter())
		{
			StartStatic();
		}
	}
}

void AStoryRadio::SetState(EStoryRadioState NewState)
{
	if (State == NewState)
	{
		return;
	}

	State = NewState;
}

void AStoryRadio::HandleCounterBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	// 최초 진입만: Waiting일 때 딱 한 번
	if (State == EStoryRadioState::Waiting && IsPlayerActor(OtherActor))
	{
		StartStatic();
	}
}

bool AStoryRadio::IsPlayerActor(const AActor* Actor) const
{
	const APawn* Pawn = Cast<APawn>(Actor);
	return Pawn && Pawn->IsPlayerControlled();
}

bool AStoryRadio::IsPlayerInCounter() const
{
	TArray<AActor*> Overlapping;
	CounterZone->GetOverlappingActors(Overlapping, APawn::StaticClass());

	for (const AActor* Actor : Overlapping)
	{
		if (IsPlayerActor(Actor))
		{
			return true;
		}
	}
	return false;
}

void AStoryRadio::StartStatic()
{
	if (!StaticSound)
	{
		UE_LOG(LogTemp, Warning, TEXT("[StoryRadio] StaticSound 미지정"));
		return;
	}

	StaticEndSeconds =
		GetNowSeconds() + GameTime::HoursToSeconds(StaticHours);

	RadioAudio->SetSound(StaticSound);
	RadioAudio->FadeIn(StaticFadeInSeconds);

	SetState(EStoryRadioState::Static);
}

void AStoryRadio::StopRadioAudio(float FadeOutSeconds)
{
	if (RadioAudio->IsPlaying())
	{
		RadioAudio->FadeOut(FadeOutSeconds, 0.f);
	}
}

void AStoryRadio::ShowNextSubtitle()
{
	if (!SubtitleWidget || !NewsSubtitles.IsValidIndex(SubtitleIndex))
	{
		return;
	}

	const FStoryRadioSubtitleLine& Line = NewsSubtitles[SubtitleIndex];
	SubtitleWidget->SetSubtitle(Line.Text);

	const int32 NextIndex = SubtitleIndex + 1;
	if (NewsSubtitles.IsValidIndex(NextIndex))
	{
		const float Delay = FMath::Max(
			0.01f, NewsSubtitles[NextIndex].StartTime - Line.StartTime);

		SubtitleIndex = NextIndex;
		GetWorldTimerManager().SetTimer(
			SubtitleTimer, this, &AStoryRadio::ShowNextSubtitle,
			Delay, false);
	}
}

void AStoryRadio::HideSubtitle()
{
	GetWorldTimerManager().ClearTimer(SubtitleTimer);

	if (SubtitleWidget)
	{
		SubtitleWidget->RemoveFromParent();
		SubtitleWidget = nullptr;
	}
}

double AStoryRadio::GetNowSeconds() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const UGameClockSubsystem* Clock = World->GetSubsystem<UGameClockSubsystem>())
		{
			return Clock->GetTotalGameSeconds();
		}
	}
	return 0.0;
}