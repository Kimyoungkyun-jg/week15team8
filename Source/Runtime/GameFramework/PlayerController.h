#pragma once

#include "GameFramework/Actor.h"
#include "Input/InputSystem.h"
#include "Input/MouseCapture.h"
#include "Network/LanProtocol.h"
#include "PlayerController.generated.h"

class APawn;
class APlayerCameraManager;
class AGameHUD;
class UCurveFloat;

enum class EPlayerMouseMode : uint8
{
	Default,
	RightDragLook,
};

UCLASS()
class APlayerController : public AActor
{
	GENERATED_BODY()
public:
	APlayerController();
	void Tick(float DeltaTime) override;
	void ProcessPlayerInput(float DeltaTime);
	virtual bool ApplyInputCommand(const FLanPlayerInputCommand& Command, float DeltaTime);
	bool IsLocalController() const { return bIsLocalController; }
	void SetIsLocalController(bool bInLocal) { bIsLocalController = bInLocal; }
	uint32 GetNetPlayerId() const { return NetPlayerId; }
	void SetNetPlayerId(uint32 InPlayerId) { NetPlayerId = InPlayerId; }
	uint32 GetLastProcessedInputSequence() const { return LastProcessedInputSequence; }
	virtual bool UsesReliableLanInput() const { return false; }
	void BindClientReplicatedPawn(APawn* InPawn);
	void Possess(APawn* InPawn);
	void UnPossess();
	APawn* GetPawn() const { return PossessedPawn; }
	virtual void InputKey(int32 Key, bool bDown);
	// ESC를 컨트롤러가 처리했으면 true (일시 정지 메뉴 등). false면 뷰포트가 게임 종료를 요청한다
	virtual bool HandleEscapeKey() { return false; }
	bool IsKeyDown(int32 Key) const { return Key >= 0 && Key < 256 && bKeyDown[Key]; }
	// MouseX/MouseY는 시점 회전에 쓴다. MouseWheel(칸 단위, 위 +)은 기본 처리 없음 — 필요한 컨트롤러가 재정의한다.
	virtual void InputAxis(EGameInputAxis Axis, float Delta);
	virtual void ClearInputState();
	AGameHUD* GetHUD() const { return HUD; }
	void SetHUD(AGameHUD* InHUD);
	void SetCursorMode(ECursorMode Mode);
	ECursorMode GetCursorMode() const { return CursorMode; }
	virtual void EndPlay() override;

	FRotator ControlRotation;
	//PCM을 만들고 주인을 알려준다.
	void SpawnPlayerCameraManager();
	//Wolrd Tick으로부터 전달
	void UpdateCameraManager(float DeltaTime);
	APlayerCameraManager* GetCameraManager() const { return PlayerCameraManager; }
	// UE APlayerController::GetAudioListenerPosition. 3D 소리를 듣는 위치·방향 = 카메라 시점 (없으면 폰)
	void GetAudioListenerPosition(FVector& OutLocation, FVector& OutFrontDir, FVector& OutRightDir) const;

	void SetPlayerMouseMode(EPlayerMouseMode Mode);
	bool UsesFreeCursorInput() const
	{
		return PlayerMouseMode == EPlayerMouseMode::RightDragLook;
	}

	bool BeginRightDragLook();
	void EndRightDragLook();
	bool IsRightDragLookActive() const { return bRightDragLookActive; }

protected:
	virtual FLanPlayerInputCommand ReadLocalInputCommand(float DeltaTime);

private:
	void ApplyMovementAndLookInput(float Forward, float Right, float Up, float YawDelta, float PitchDelta);
	void ApplyHeldRemoteMoveInput(float DeltaTime);

	APlayerCameraManager* PlayerCameraManager = nullptr;
	APawn* PossessedPawn = nullptr;
	AGameHUD* HUD = nullptr;
	bool bKeyDown[256]{};
	float MouseAxisX = 0.0f;
	float MouseAxisY = 0.0f;
	float LookSensitivity = 0.1f;
	ECursorMode CursorMode = ECursorMode::Free;
	EPlayerMouseMode PlayerMouseMode = EPlayerMouseMode::Default;
	bool bRightDragLookActive = false;
	bool bIsLocalController = true;
	uint32 NetPlayerId = LanInvalidPlayerId;
	uint32 LastProcessedInputSequence = 0;
	bool bHasProcessedInputSequence = false;
	uint32 NextClientInputSequence = 0;

	// 서버: 원격 클라이언트가 마지막으로 보낸 이동 축. 패킷은 클라이언트 프레임마다 오지만 서버 프레임 수는 다르므로
	// (예: VSync 꺼진 에디터 호스트) 받은 순간 한 번만 넣으면 패킷 없는 서버 프레임에는 입력이 0이 되어 느려진다.
	// 다음 패킷이 올 때까지 매 서버 틱 같은 축을 넣는다
	float HeldRemoteForward = 0.0f;
	float HeldRemoteRight = 0.0f;
	float HeldRemoteUp = 0.0f;
	float HeldRemoteInputAge = 0.0f;
};
