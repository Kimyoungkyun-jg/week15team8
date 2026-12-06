#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "Engine/EngineTypes.h"
#include "GameInstance.generated.h"

class UWorld;
class UEngine;
class FLanNetDriver;
struct FWorldContext;

UCLASS()
class UGameInstance : public UObject
{
	GENERATED_BODY()
public:
	UGameInstance();
	virtual ~UGameInstance() override;
	static UGameInstance* CreateConfigured(const FString& ClassName);

	virtual void Init() {}
	virtual void Shutdown();
	UWorld* GetWorld() const;
	FWorldContext* GetWorldContext() const { return WorldContext; }
	
	void SetWorldContext(FWorldContext* Context);
	virtual bool InitializeForPlayInEditor(int32 PIEInstance);
	virtual bool StartPlayInEditorGameInstance();

	// 패키징된 게임: 에디터 월드를 복제하지 않고 씬 파일에서 Game 월드를 만든다.
	virtual bool InitializeStandalone(const FString& MapPath);
	virtual bool LoadWorldScene(UWorld* World, const FString& MapPath);
	// 게임 뷰포트를 만들고 월드 BeginPlay를 호출한다. PIE와 패키징 게임이 같이 쓴다.
	virtual bool StartGameInstance();
	virtual void TickSession(float DeltaTime) {}
	virtual void OnWorldLoaded(const FString& MapPath) {}
	// 클라이언트가 맵 로드와 초기 상태 수신을 마쳤을 때 서버에서 호출된다
	virtual void OnClientWorldReady(uint32 PlayerId, const FString& MapId) {}
	// 복제 시퀀스 액터가 재생 명령을 실행했을 때 호출된다
	virtual void OnSequencePlayed(class ALevelSequenceActor* Actor) {}
	// 복제 시퀀스 액터가 정지 명령을 실행했을 때 호출된다
	virtual void OnSequenceStopped(class ALevelSequenceActor* Actor) {}
	// 맵 로드 이후에도 인원 동기화 등 조건이 끝날 때까지 로딩 화면을 유지할지 반환한다
	virtual bool ShouldKeepLoadingScreen() const { return false; }
	virtual void PrepareWorldTravel();
	void AttachTraveledWorld(UWorld* NewWorld, const FString& MapPath);

	void SetPendingNetMode(EWorldNetMode InNetMode) { PendingNetMode = InNetMode; }
	EWorldNetMode GetPendingNetMode() const { return PendingNetMode; }

	bool StartListenServer(uint16 Port);
	bool ConnectToListenServer(const FString& HostAddress, uint16 Port);
	void ShutdownNetDriver();
	void TickNetDispatch();
	void CaptureReplicationState(float DeltaTime);
	void TickNetFlush();
	FLanNetDriver* GetNetDriver() const { return NetDriver.get(); }

	void SetMapIdentifier(const FString& InMapId);
	const FString& GetMapIdentifier() const { return MapIdentifier; }

	void SetValue(const FString& Key, double Value) { Values.FindOrAdd(Key) = Value; }
	double GetValue(const FString& Key, double Default = 0.0) const
	{
		const double* Found = Values.Find(Key);
		return Found ? *Found : Default;
	}
	
	UEngine* GetEngine() const;
private:
	FWorldContext* WorldContext = nullptr;
	TMap<FString, double> Values;
	TUniquePtr<FLanNetDriver> NetDriver;
	FString MapIdentifier;
	EWorldNetMode PendingNetMode = EWorldNetMode::Standalone;
};
