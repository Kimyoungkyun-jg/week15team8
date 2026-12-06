#pragma once

#include "GameFramework/Actor.h"
#include "SaferoomVolume.generated.h"

// 세이프룸 영역 (축 정렬 박스). 액터 위치가 박스 중심이다.
// 끝 세이프룸(bEndSaferoom)이면 살아 있는 생존자가 모두 안에 있고 영역 안의 문이 닫혔을 때
// AEscapeGameMode가 지역을 끝낸다 → 모든 화면에 통계 → NextMapPath로 이동.
// UE로 치면 ATriggerBox + GameMode의 EndMatch/ServerTravel 흐름이다 (L4D의 info_changelevel).
UCLASS()
class ASaferoomVolume : public AActor
{
	GENERATED_BODY()

public:
	ASaferoomVolume();

	bool IsInside(const FVector& Location) const;
	// 문 경첩은 벽 위에 있으므로 조금 넓혀서 본다
	bool IsNear(const FVector& Location, float Margin) const;

	bool IsRoundEnded() const { return bRoundEnded; }
	void SetRoundEnded() { bRoundEnded = true; }
	bool IsCheckpointActivated() const { return bCheckpointActivated; }
	void MarkCheckpointActivated() { bCheckpointActivated = true; }
	// 슬롯별 겹치지 않는 바닥 부활 위치 계산
	FVector GetCheckpointRespawnLocation(int32 SlotIndex, float CapsuleHalfHeight) const;

	// 서버가 부르면 서버와 모든 클라이언트가 같은 맵을 연다 (ALobbyPawn::MulticastTravel과 같은 방식)
	UFUNCTION(NetMulticast, Reliable)
	void MulticastTravel(FString MapPath);

	// 박스 반 크기 (m)
	UPROPERTY(EditAnywhere)
	FVector BoxExtent = FVector(5.0f, 5.0f, 2.0f);

	// 지역 끝 세이프룸인가 (시작·중간 쉘터는 false)
	UPROPERTY(EditAnywhere)
	bool bEndSaferoom = true;

	// 생존자 전원 입장 시 부활 지점으로 갱신할 체크포인트 쉘터 여부
	UPROPERTY(EditAnywhere)
	bool bCheckpointSaferoom = false;

	// 체크포인트 갱신 시 주변 문 닫힘까지 요구할지 여부
	UPROPERTY(EditAnywhere)
	bool bRequireDoorsClosedForCheckpoint = false;

	// 다음 맵 ("L4DCity2"처럼 Scenes 폴더 안의 이름 또는 경로)
	UPROPERTY(EditAnywhere)
	FString NextMapPath;

	// 다음 맵이 캠페인 끝(로비 복귀)인가. 통계 화면 문구만 바뀐다
	UPROPERTY(EditAnywhere)
	bool bCampaignFinale = false;

private:
	// 클라이언트 HUD가 이 값으로 통계 화면을 띄운다
	UPROPERTY(Replicated)
	bool bRoundEnded = false;
	bool bCheckpointActivated = false;
};
