#include "Cinematic/IntroCinematicDirector.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Cinematic/UI/CinematicSkipWidget.h"
#include "Components/InputComponent.h"
#include "Components/AudioComponent.h"
#include "Core/UI/UILayers.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Systems/Day/Phone/UI/PhoneSubtitleWidget.h"
#include "Sound/SoundBase.h"
#include "TheLastCheckIn.h"
#include "TheLastCheckInCharacter.h"

AIntroCinematicDirector::AIntroCinematicDirector()
{
	// 스킵 게이지를 채울 때만 틱을 켭니다.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AIntroCinematicDirector::BeginPlay()
{
	Super::BeginPlay();

	if (bPlayOnBeginPlay)
	{
		StartCinematic();
	}
}

void AIntroCinematicDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupPhoneDialogue();
	EndSkipInput();
	GetWorldTimerManager().ClearTimer(SkipFadeTimer);

	if (SequencePlayer)
	{
		SequencePlayer->OnPause.RemoveAll(this);
		SequencePlayer->OnFinished.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AIntroCinematicDirector::StartCinematic()
{
	if (Phase != EPhase::Idle || !Sequence)
	{
		return;
	}

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableMovementInput = true;
	Settings.bDisableLookAtInput = true;
	Settings.bHidePlayer = true;
	Settings.bHideHud = true;
	// 끝나도 마지막 프레임을 붙잡아 두고, 플레이어를 옮긴 뒤 직접 정지합니다.
	Settings.bPauseAtEnd = true;

	// CreateLevelSequencePlayer와 같은 순서로 직접 만듭니다.
	// 플레이어를 초기화하기 전에 CameraSettings를 바꿔야 하기 때문입니다.
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.bDeferConstruction = true;

	ALevelSequenceActor* CreatedActor = GetWorld()->SpawnActor<ALevelSequenceActor>(SpawnParams);

	if (!CreatedActor)
	{
		return;
	}

	CreatedActor->PlaybackSettings = Settings;
	CreatedActor->GetSequencePlayer()->SetPlaybackSettings(Settings);

	// 시퀀스는 기본적으로 가로 FOV 유지(MaintainXFOV)로 화면을 그리지만,
	// 게임플레이는 프로젝트 설정(세로 FOV 유지)을 따릅니다. 16:9가 아닌 화면에서
	// 전환 순간 배경 크기가 달라지므로, 시퀀스도 게임플레이와 같은 방식을 쓰게 합니다.
	CreatedActor->CameraSettings.bOverrideAspectRatioAxisConstraint = false;

	CreatedActor->SetSequence(Sequence);
	CreatedActor->InitializePlayer();
	CreatedActor->FinishSpawning(FTransform::Identity);

	SequenceActor = CreatedActor;
	SequencePlayer = CreatedActor->GetSequencePlayer();

	if (!SequencePlayer)
	{
		return;
	}

	SequencePlayer->OnPause.AddDynamic(this, &ThisClass::HandleSequencePaused);
	SequencePlayer->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);

	// 마커 프레임에 정확히 멈추도록 bExclusive를 끕니다.
	FMovieSceneSequencePlayToParams PlayToParams;
	PlayToParams.bExclusive = false;

	Phase = EPhase::PlayingToPhone;
	SequencePlayer->PlayTo(
		FMovieSceneSequencePlaybackParams(PhoneMarkerName, EUpdatePositionMethod::Play),
		PlayToParams);

	BeginSkipInput();
}

void AIntroCinematicDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bSkipping)
	{
		return;
	}

	// 누르는 동안 차오르고, 떼면 두 배 속도로 줄어듭니다.
	SkipHoldTime = bSkipKeyHeld
		? SkipHoldTime + DeltaSeconds
		: FMath::Max(0.f, SkipHoldTime - DeltaSeconds * 2.f);

	const float Progress = SkipHoldTime / SkipHoldDuration;

	if (SkipWidget)
	{
		SkipWidget->SetProgress(Progress);
	}

	if (Progress >= 1.f)
	{
		SkipCinematic();
	}
}

void AIntroCinematicDirector::BeginSkipInput()
{
	if (!bAllowSkip)
	{
		return;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);

	if (!PC)
	{
		return;
	}

	EnableInput(PC);

	if (InputComponent)
	{
		// 시네마틱 중에는 아래쪽(Pawn 등) 입력이 끼어들지 않게 막습니다.
		InputComponent->bBlockInput = true;
		InputComponent->BindKey(SkipKey, IE_Pressed, this, &ThisClass::HandleSkipPressed);
		InputComponent->BindKey(SkipKey, IE_Released, this, &ThisClass::HandleSkipReleased);
	}

	SkipWidget = CreateWidget<UCinematicSkipWidget>(PC, UCinematicSkipWidget::StaticClass());

	if (SkipWidget)
	{
		SkipWidget->SetPromptText(SkipPromptText);
		SkipWidget->SetProgress(0.f);
		SkipWidget->AddToViewport(UCinematicSkipWidget::ViewportZOrder);
	}

	bSkipKeyHeld = false;
	SkipHoldTime = 0.f;
	SetActorTickEnabled(true);
}

void AIntroCinematicDirector::EndSkipInput()
{
	SetActorTickEnabled(false);
	bSkipKeyHeld = false;
	SkipHoldTime = 0.f;

	if (InputComponent)
	{
		InputComponent->ClearActionBindings();
		InputComponent->KeyBindings.Reset();
	}

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		DisableInput(PC);
	}

	if (SkipWidget)
	{
		SkipWidget->RemoveFromParent();
		SkipWidget = nullptr;
	}
}

void AIntroCinematicDirector::HandleSkipPressed()
{
	bSkipKeyHeld = true;
}

void AIntroCinematicDirector::HandleSkipReleased()
{
	bSkipKeyHeld = false;
}

void AIntroCinematicDirector::SkipCinematic()
{
	const bool bPlaying = Phase == EPhase::PlayingToPhone
		|| Phase == EPhase::PhoneDialogue
		|| Phase == EPhase::PlayingToEnd;

	if (!bPlaying || bSkipping || !SequencePlayer)
	{
		return;
	}

	bSkipping = true;
	EndSkipInput();
	CleanupPhoneDialogue();

	// 페이드 아웃 동안 화면을 멈춰 둡니다. 이때 오는 OnPause는 bSkipping으로 무시합니다.
	SequencePlayer->Pause();

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);

	if (PC && PC->PlayerCameraManager && SkipFadeDuration > 0.f)
	{
		PC->PlayerCameraManager->StartCameraFade(
			0.f, 1.f, SkipFadeDuration, FLinearColor::Black, false, true);

		GetWorldTimerManager().SetTimer(
			SkipFadeTimer, this, &ThisClass::JumpToEndAfterSkip, SkipFadeDuration, false);
	}
	else
	{
		JumpToEndAfterSkip();
	}
}

void AIntroCinematicDirector::JumpToEndAfterSkip()
{
	if (!SequencePlayer)
	{
		return;
	}

	Phase = EPhase::Finished;

	// 끝까지 재생할 때와 같은 이유로 마지막 프레임 하나 앞에 둡니다(Camera Cut 유지).
	// Jump는 이벤트 트랙을 실행하지 않고 그 프레임 상태만 평가합니다.
	const FQualifiedFrameTime EndTime = SequencePlayer->GetEndTime();
	const FFrameTime LastFrame(EndTime.Time.FrameNumber - 1);

	SequencePlayer->SetPlaybackPosition(
		FMovieSceneSequencePlaybackParams(LastFrame, EUpdatePositionMethod::Jump));

	// 점프한 프레임의 카메라가 반영된 뒤 읽도록 다음 틱에 넘깁니다.
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::HandoffToPlayer);
}

void AIntroCinematicDirector::HandleSequencePaused()
{
	if (bSkipping)
	{
		return;
	}

	// OnPause는 다른 이유로도 호출될 수 있으므로 목표 지점으로 가던 중일 때만 반응합니다.
	if (Phase == EPhase::PlayingToPhone)
	{
		StartPhoneDialogue();
	}
	else if (Phase == EPhase::PlayingToEnd)
	{
		// 마지막 프레임 직전에서 멈춘 상태. Camera Cut이 아직 살아 있습니다.
		Phase = EPhase::Finished;
		HandoffToPlayer();
	}
}

void AIntroCinematicDirector::HandleSequenceFinished()
{
	if (Phase == EPhase::Finished)
	{
		return;
	}

	Phase = EPhase::Finished;
	CleanupPhoneDialogue();
	HandoffToPlayer();
}

void AIntroCinematicDirector::StartPhoneDialogue()
{
	Phase = EPhase::PhoneDialogue;

	if (PhoneSubtitles.Num() > 0)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			SubtitleWidget = CreateWidget<UPhoneSubtitleWidget>(
				PC, UPhoneSubtitleWidget::StaticClass());

			if (SubtitleWidget)
			{
				SubtitleWidget->AddToViewport(UILayer::PhoneSubtitle);
			}
		}

		// 첫 줄도 StartTime을 지킵니다. 0이면 바로 표시됩니다.
		LineIndex = INDEX_NONE;
		const float FirstDelay = PhoneSubtitles[0].StartTime;

		if (FirstDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(
				LineTimer, this, &ThisClass::ShowNextLine, FirstDelay, false);
		}
		else
		{
			ShowNextLine();
		}
	}

	if (PhoneVoice)
	{
		VoiceAudio = UGameplayStatics::SpawnSound2D(this, PhoneVoice);

		if (VoiceAudio)
		{
			// 대사의 끝은 음성의 끝입니다.
			VoiceAudio->OnAudioFinished.AddDynamic(this, &ThisClass::HandleVoiceFinished);
			return;
		}
	}

	// 음성이 없으면 마지막 자막 시작 시점 + 유지 시간 뒤에 끝냅니다.
	const float LastStart = PhoneSubtitles.Num() > 0 ? PhoneSubtitles.Last().StartTime : 0.f;

	GetWorldTimerManager().SetTimer(
		FallbackEndTimer, this, &ThisClass::FinishPhoneDialogue,
		LastStart + FallbackLineHold, false);
}

void AIntroCinematicDirector::ShowNextLine()
{
	++LineIndex;

	if (!PhoneSubtitles.IsValidIndex(LineIndex))
	{
		return;
	}

	if (SubtitleWidget)
	{
		SubtitleWidget->SetSubtitle(PhoneSubtitles[LineIndex].Text);
	}

	const int32 NextIndex = LineIndex + 1;

	if (PhoneSubtitles.IsValidIndex(NextIndex))
	{
		// 타이머는 음성 시작 기준이 아니라 현재 줄 기준이므로 두 StartTime의 차이만큼 기다립니다.
		const float Delay = FMath::Max(
			0.01f,
			PhoneSubtitles[NextIndex].StartTime - PhoneSubtitles[LineIndex].StartTime);

		GetWorldTimerManager().SetTimer(
			LineTimer, this, &ThisClass::ShowNextLine, Delay, false);
	}
}

void AIntroCinematicDirector::HandleVoiceFinished()
{
	FinishPhoneDialogue();
}

void AIntroCinematicDirector::FinishPhoneDialogue()
{
	if (Phase != EPhase::PhoneDialogue)
	{
		return;
	}

	CleanupPhoneDialogue();

	Phase = EPhase::PlayingToEnd;

	if (SequencePlayer)
	{
		// 끝까지 재생하면 종료 처리 중 Camera Cut이 풀려 화면이 플레이어에게 먼저 돌아갈 수 있습니다.
		// 그래서 마지막 프레임 하나 앞에서 멈추고, 그 상태에서 직접 전환합니다.
		const FQualifiedFrameTime EndTime = SequencePlayer->GetEndTime();
		const FFrameTime LastFrame(EndTime.Time.FrameNumber - 1);

		FMovieSceneSequencePlayToParams PlayToParams;
		PlayToParams.bExclusive = false;

		SequencePlayer->PlayTo(
			FMovieSceneSequencePlaybackParams(LastFrame, EUpdatePositionMethod::Play),
			PlayToParams);
	}
}

void AIntroCinematicDirector::CleanupPhoneDialogue()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LineTimer);
		World->GetTimerManager().ClearTimer(FallbackEndTimer);
	}

	if (VoiceAudio)
	{
		VoiceAudio->OnAudioFinished.RemoveAll(this);
		VoiceAudio->Stop();
		VoiceAudio = nullptr;
	}

	if (SubtitleWidget)
	{
		SubtitleWidget->RemoveFromParent();
		SubtitleWidget = nullptr;
	}

	LineIndex = INDEX_NONE;
}

void AIntroCinematicDirector::HandoffToPlayer()
{
	// 스킵 여부와 상관없이 여기부터는 건너뛸 수 없습니다.
	EndSkipInput();

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	if (!PC || !Pawn || !PC->PlayerCameraManager)
	{
		CompleteHandoff();
		return;
	}

	// 캐시된 화면 값 대신, 지금 뷰 타깃(시퀀스 카메라)의 카메라 컴포넌트에서 직접 읽습니다.
	AActor* ViewTarget = PC->GetViewTarget();
	const UCameraComponent* ViewCamera = ViewTarget && ViewTarget != Pawn
		? ViewTarget->FindComponentByClass<UCameraComponent>()
		: nullptr;

	if (ViewCamera)
	{
		HandoffCameraLocation = ViewCamera->GetComponentLocation();
		HandoffCameraRotation = ViewCamera->GetComponentRotation();
	}
	else
	{
		HandoffCameraLocation = PC->PlayerCameraManager->GetCameraLocation();
		HandoffCameraRotation = PC->PlayerCameraManager->GetCameraRotation();

		UE_LOG(LogTheLastCheckIn, Warning,
			TEXT("IntroCinematic: view target is not the sequence camera (%s); using cached camera"),
			*GetNameSafe(ViewTarget));
	}

	UE_LOG(LogTheLastCheckIn, Log,
		TEXT("IntroCinematic: handoff target %s / %s, pawn was at %s"),
		*HandoffCameraLocation.ToString(), *HandoffCameraRotation.ToString(),
		*Pawn->GetActorLocation().ToString());

	// 시점은 Control Rotation을 따르므로 Pitch까지 넣고, 몸통 Yaw도 바로 맞춥니다.
	PC->SetControlRotation(FRotator(HandoffCameraRotation.Pitch, HandoffCameraRotation.Yaw, 0.f));
	Pawn->SetActorRotation(FRotator(0.f, HandoffCameraRotation.Yaw, 0.f));

	PlacePawnEyeAtHandoffCamera(Pawn);

	// OnFinished 콜백 안에서 바로 Stop하지 않고 다음 틱으로 넘깁니다.
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::CompleteHandoff);
}

void AIntroCinematicDirector::CompleteHandoff()
{
	// Stop이 플레이어 표시, 입력, HUD를 원래대로 되돌립니다.
	if (SequencePlayer)
	{
		SequencePlayer->Stop();
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	// 스킵으로 어두워진 화면을 되돌립니다. Pawn이 없어 아래에서 끝나더라도 화면이 검게 남지 않게 먼저 합니다.
	if (bSkipping && PC && PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(
			1.f, 0.f, SkipFadeDuration, FLinearColor::Black, false, false);
	}

	if (!PC || !Pawn)
	{
		return;
	}

	// Camera Cut의 완료 설정과 상관없이 화면이 플레이어에게 오도록 직접 지정합니다.
	PC->SetViewTarget(Pawn);

	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::CorrectPawnEyeOffset);
}

void AIntroCinematicDirector::CorrectPawnEyeOffset()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	if (!Pawn)
	{
		return;
	}

	// 플레이어가 보이게 된 뒤라 머리 포즈가 아래를 보는 자세로 갱신되어 있습니다.
	const float ErrorCm = PlacePawnEyeAtHandoffCamera(Pawn);

	UE_LOG(LogTheLastCheckIn, Log,
		TEXT("IntroCinematic: handoff eye error before correction = %.2f cm, pawn now at %s"),
		ErrorCm, *Pawn->GetActorLocation().ToString());
}

float AIntroCinematicDirector::PlacePawnEyeAtHandoffCamera(APawn* Pawn) const
{
	const ATheLastCheckInCharacter* Character = Cast<ATheLastCheckInCharacter>(Pawn);
	const UCameraComponent* EyeCamera = Character
		? Character->GetFirstPersonCameraComponent()
		: Pawn->FindComponentByClass<UCameraComponent>();

	if (!EyeCamera)
	{
		return 0.f;
	}

	const FVector EyeLocation = EyeCamera->GetComponentLocation();
	const FVector EyeOffset = EyeLocation - Pawn->GetActorLocation();

	Pawn->SetActorLocation(
		HandoffCameraLocation - EyeOffset, false, nullptr, ETeleportType::TeleportPhysics);

	return FVector::Dist(EyeLocation, HandoffCameraLocation);
}
