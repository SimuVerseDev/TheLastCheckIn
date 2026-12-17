#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "IntroCinematicDirector.generated.h"

class ALevelSequenceActor;
class APawn;
class UAudioComponent;
class UCinematicSkipWidget;
class ULevelSequence;
class ULevelSequencePlayer;
class UPhoneSubtitleWidget;
class USoundBase;

// 전화 대사 자막 한 줄. StartTime은 PhoneVoice 재생 시작 기준(초)이고,
// 다음 줄의 StartTime까지 화면에 남습니다.
USTRUCT(BlueprintType)
struct FIntroCinematicSubtitleLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", Units = "s"))
	float StartTime = 0.f;

	UPROPERTY(EditAnywhere, meta = (MultiLine = "true"))
	FText Text;
};

/**
 * 인트로 시네마틱을 재생하고, 전화 마커에서 멈춰 대사를 보여준 뒤 이어서 재생합니다.
 *
 * 흐름: PlayTo(마커) → OnPause → 음성 재생 + StartTime마다 자막 → 음성 종료 → PlayTo(끝) → 플레이어 전환
 * 스킵: SkipKey를 SkipHoldDuration 동안 누르면 페이드 아웃 → 마지막 프레임 직전으로 점프 → 플레이어 전환 → 페이드 인
 * 전화 대사는 HotelPhoneActor를 거치지 않습니다. 그 액터는 받는 순간
 * 뷰 타깃을 자기 카메라로 바꾸므로 시퀀서 카메라와 충돌합니다.
 */
UCLASS()
class THELASTCHECKIN_API AIntroCinematicDirector : public AActor
{
	GENERATED_BODY()

	// ── 에디터 설정 ──────────────────────────────

	UPROPERTY(EditAnywhere, Category = "Cinematic")
	TObjectPtr<ULevelSequence> Sequence;

	// BeginPlay에서 바로 재생할지 여부
	UPROPERTY(EditAnywhere, Category = "Cinematic")
	bool bPlayOnBeginPlay = true;

	// 시퀀서에 만든 마커 이름. 이 프레임에서 멈추고 전화 대사를 재생합니다.
	UPROPERTY(EditAnywhere, Category = "Cinematic|Phone")
	FString PhoneMarkerName = TEXT("PhoneCall");

	// 대사 전체가 담긴 음성 하나. 이 음성이 끝나면 시퀀스를 이어서 재생합니다.
	UPROPERTY(EditAnywhere, Category = "Cinematic|Phone")
	TObjectPtr<USoundBase> PhoneVoice;

	// StartTime 순서대로 정렬해 두세요.
	UPROPERTY(EditAnywhere, Category = "Cinematic|Phone")
	TArray<FIntroCinematicSubtitleLine> PhoneSubtitles;

	// PhoneVoice가 비어 있을 때 마지막 자막을 보여줄 시간
	UPROPERTY(EditAnywhere, Category = "Cinematic|Phone", meta = (ClampMin = "0.1", Units = "s"))
	float FallbackLineHold = 3.f;

	// 시네마틱을 건너뛸 수 있는지 여부
	UPROPERTY(EditAnywhere, Category = "Cinematic|Skip")
	bool bAllowSkip = true;

	UPROPERTY(EditAnywhere, Category = "Cinematic|Skip", meta = (EditCondition = "bAllowSkip"))
	FKey SkipKey = EKeys::SpaceBar;

	// 이 시간 동안 SkipKey를 누르고 있어야 건너뜁니다.
	UPROPERTY(EditAnywhere, Category = "Cinematic|Skip", meta = (EditCondition = "bAllowSkip", ClampMin = "0.1", Units = "s"))
	float SkipHoldDuration = 1.f;

	// 건너뛸 때 페이드 아웃·인에 각각 걸리는 시간
	UPROPERTY(EditAnywhere, Category = "Cinematic|Skip", meta = (EditCondition = "bAllowSkip", ClampMin = "0", Units = "s"))
	float SkipFadeDuration = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Cinematic|Skip", meta = (EditCondition = "bAllowSkip"))
	FText SkipPromptText = FText::FromString(TEXT("Space 길게 눌러 건너뛰기"));

	// ── 런타임 상태 ──────────────────────────────

	enum class EPhase : uint8
	{
		Idle,
		PlayingToPhone,
		PhoneDialogue,
		PlayingToEnd,
		Finished
	};

	EPhase Phase = EPhase::Idle;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> SequencePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> VoiceAudio;

	UPROPERTY(Transient)
	TObjectPtr<UPhoneSubtitleWidget> SubtitleWidget;

	UPROPERTY(Transient)
	TObjectPtr<UCinematicSkipWidget> SkipWidget;

	// SkipKey를 누르고 있는지, 얼마나 눌렀는지(초)
	bool bSkipKeyHeld = false;
	float SkipHoldTime = 0.f;
	// 건너뛰기를 시작했는지. 페이드 아웃 중 들어오는 시퀀스 콜백을 무시합니다.
	bool bSkipping = false;
	// 페이드 아웃이 끝나면 마지막 프레임으로 점프하는 타이머
	FTimerHandle SkipFadeTimer;

	// 지금 화면에 나와 있는 자막 줄
	int32 LineIndex = INDEX_NONE;
	// 다음 자막 줄을 띄우는 타이머
	FTimerHandle LineTimer;
	// 음성이 없을 때 대사를 끝내는 타이머
	FTimerHandle FallbackEndTimer;

	// 시퀀스 마지막 프레임의 카메라. 플레이어 눈을 여기에 맞춥니다.
	FVector HandoffCameraLocation = FVector::ZeroVector;
	FRotator HandoffCameraRotation = FRotator::ZeroRotator;

public:
	AIntroCinematicDirector();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

public:
	// 시네마틱을 처음부터 재생합니다. 이미 재생 중이면 무시합니다.
	UFUNCTION(BlueprintCallable, Category = "Cinematic")
	void StartCinematic();

	// 재생 중인 시네마틱을 건너뜁니다. 재생 중이 아니거나 이미 건너뛰는 중이면 무시합니다.
	UFUNCTION(BlueprintCallable, Category = "Cinematic")
	void SkipCinematic();

private:
	UFUNCTION()
	void HandleSequencePaused();

	UFUNCTION()
	void HandleSequenceFinished();

	UFUNCTION()
	void HandleVoiceFinished();

	void StartPhoneDialogue();
	// 다음 자막 줄을 띄우고, 그다음 줄의 StartTime에 맞춰 타이머를 겁니다.
	void ShowNextLine();
	void FinishPhoneDialogue();
	void CleanupPhoneDialogue();

	// 마지막 프레임 카메라를 읽고 플레이어 회전·위치를 맞춥니다.
	void HandoffToPlayer();
	// 다음 틱: 시퀀스를 정지하고 화면을 플레이어 카메라로 넘깁니다.
	void CompleteHandoff();
	// 그다음 틱: 갱신된 머리 포즈로 위치를 다시 맞추고 오차를 기록합니다.
	void CorrectPawnEyeOffset();

	// 스킵 입력과 안내 위젯을 켜고 끕니다.
	void BeginSkipInput();
	void EndSkipInput();
	void HandleSkipPressed();
	void HandleSkipReleased();
	// 페이드 아웃이 끝난 뒤: 마지막 프레임 직전으로 점프합니다.
	void JumpToEndAfterSkip();

	// 플레이어 눈 카메라가 HandoffCameraLocation에 오도록 Pawn을 옮기고, 옮기기 전 오차(cm)를 돌려줍니다.
	float PlacePawnEyeAtHandoffCamera(APawn* Pawn) const;
};
