#pragma once

#include "Editor/EditorUI/EditorPanel.h"
#include "Math/Rotator.h"
#include "Math/Vector.h"
#include "MovieScene/MovieSceneFrameTime.h"
#include "MovieSceneTracks/MovieSceneEventTrack.h"
#include <functional>

class UWorld;
class UObject;
class UCameraComponent;
class ULevelSequence;
class ULevelSequencePlayer;
class UMovieScene;
class UMovieSceneTrack;
class UMovieSceneSection;
struct FMovieSceneFloatChannel;

// UE Sequencer 에디터(FSequencer + SSequencer)의 축소판.
// 편집 중인 ULevelSequence 하나와 미리보기용 ULevelSequencePlayer 하나를 가진다.
class FSequencerPanel : public IEditorPanel
{
public:
	FSequencerPanel();
	~FSequencerPanel() override;

	bool Init() override;
	void Tick(float DeltaTime) override;
	void OnRender() override;
	const char* GetPanelName() const override { return "Sequencer"; }

	void SetWorld(UWorld* InWorld, bool bIsEditorWorld);
	void OpenAsset(const FString& InAssetPath);
	// 월드와 UObject 일괄 삭제 전에 시퀀스와 플레이어를 지운다 (UEditorEngine::PreExit)
	void Shutdown();
	// 에디터 월드에서 Camera Cut 카메라를 뷰포트에 태우는 방법 (EditorEngine이 넣어 준다)
	void SetPilotCameraHandler(std::function<void(UCameraComponent*)> Handler) { PilotCamera = std::move(Handler); }

	struct FViewportCameraPose
	{
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator(0.0f, 0.0f, 0.0f);
		float FOV = 60.0f;
	};

	// 에디터 뷰포트 카메라 포즈 읽기 쓰기 브리지 등록
	void SetViewportCameraBridge(
		std::function<bool(FViewportCameraPose&)> InReadPose,
		std::function<void(const FViewportCameraPose&)> InWritePose)
	{
		ReadViewportPose = std::move(InReadPose);
		WriteViewportPose = std::move(InWritePose);
	}

private:
	enum class ERowType : uint8 { Binding, Track, Channel };
	struct FRow
	{
		ERowType Type = ERowType::Track;
		FGuid Binding;                       // Binding 줄, 또는 바인딩 아래 트랙/채널
		UMovieSceneTrack* Track = nullptr;
		int32 Channel = -1;
	};
	struct FSelectedKeyRef
	{
		UMovieSceneTrack* Track = nullptr;
		int32 Channel = -1;
		FFrameNumber Frame;
	};
	struct FGroupDragEntry
	{
		UMovieSceneTrack* Track = nullptr;
		int32 Channel = -1;
		FFrameNumber StartFrame;
		FFrameNumber CurrentFrame;
	};

	void DrawToolbar();
	void DrawPilotBar();
	void DrawAddActorPopup();
	void DrawAddTrackPopup();
	void DrawTimeline();
	void DrawDetails();
	void DrawChannelDetails(UMovieSceneSection& Section, FMovieSceneFloatChannel& Channel);
	void DrawCurvePreview(const FMovieSceneFloatChannel& Channel);
	void DrawCameraCutDetails();
	void DrawAnimationDetails();
	void DrawEventDetails(UMovieSceneSection& Section);
	void DrawSectionDetails(UMovieSceneSection& Section);

	void BuildRows(TArray<FRow>& OutRows) const;
	void NewSequence();
	void ResetPlayer();
	void KeySelectedTrack();
	void KeyPilotedCamera(bool bRefreshPlayer);
	void CreateAndPilotCamera();
	void StartPilotingBinding(const FGuid& BindingGuid);
	void StartPilotingCameraCut();
	void StopPiloting(bool bRestoreViewport);
	bool IsPiloting() const { return PilotedBinding.IsValid() || bPilotCameraCut; }
	FGuid GetActivePilotedBinding() const;
	UCameraComponent* GetActivePilotedCamera() const;
	UCameraComponent* FindCameraForBinding(const FGuid& BindingGuid) const;
	FGuid FindActiveCameraCutBinding() const;
	void UpdateCameraPiloting();
	void ApplyViewportPoseToPilotedObject(UObject* BoundObject, UCameraComponent* Camera, const FViewportCameraPose& Pose) const;
	void WriteCameraPoseToViewport(const FViewportCameraPose& Pose, UCameraComponent* FallbackCamera) const;
	void ClearSelection();
	bool IsKeyInSelection(UMovieSceneTrack* Track, int32 Channel, FFrameNumber Frame) const;
	bool IsTrackSummaryFrameSelected(UMovieSceneTrack* Track, UMovieSceneSection* Section, FFrameNumber Frame) const;
	void AddKeyToSelection(UMovieSceneTrack* Track, int32 Channel, FFrameNumber Frame);
	void ToggleKeyInSelection(UMovieSceneTrack* Track, int32 Channel, FFrameNumber Frame);
	void ToggleTrackSummaryInSelection(UMovieSceneTrack* Track, UMovieSceneSection* Section, FFrameNumber Frame);
	void SelectKeysInMarquee(const TArray<FRow>& Rows, float RowsTop, float TimelineX, float MinX, float MaxX, float MinY, float MaxY, bool bAdditive);
	void BeginGroupDrag(float StartMouseX, float TimelineX, float LengthSeconds);
	void UpdateGroupDrag(float CurrentMouseX, float TimelineX);
	void ShiftSelectedKeysByDelta(int32 DesiredDeltaFrames, float LengthSeconds);
	bool DeleteSelectedKeysGroup();
	UObject* ResolveBinding(const FGuid& Guid) const;
	UMovieSceneSection* GetKeySection(UMovieSceneTrack* Track) const;
	UMovieScene* GetMovieScene() const;

	float TimeToX(float Seconds, float OriginX) const { return OriginX + (Seconds - ViewStart) * PixelsPerSecond; }
	float XToTime(float X, float OriginX) const { return ViewStart + (X - OriginX) / PixelsPerSecond; }
	float SnapSeconds(float Seconds) const;
	float FrameToSeconds(FFrameNumber Frame) const;
	FFrameNumber SecondsToFrame(float Seconds) const;
	float GetLengthSeconds() const;
	float GetPlayheadSeconds() const;

	ULevelSequence* Sequence = nullptr;
	ULevelSequencePlayer* Player = nullptr;
	UWorld* World = nullptr;
	bool bWorldIsEditor = true;
	std::function<void(UCameraComponent*)> PilotCamera;
	std::function<bool(FViewportCameraPose&)> ReadViewportPose;
	std::function<void(const FViewportCameraPose&)> WriteViewportPose;

	FGuid PilotedBinding;
	bool bPilotCameraCut = false;
	bool bAutoKey = false;
	bool bHasSavedViewportPose = false;
	bool bSyncViewportFromCamera = false;
	FViewportCameraPose SavedViewportPose;
	FViewportCameraPose LastViewportPose;
	FViewportCameraPose LastCameraPose;
	UCameraComponent* LastSyncedCamera = nullptr;
	int32 LastRenderedFrame = -1;

	float PixelsPerSecond = 120.0f;
	float ViewStart = 0.0f;
	bool bSnap = true;

	UMovieSceneTrack* SelectedTrack = nullptr;
	FGuid SelectedBinding;
	int32 SelectedChannel = -1;
	int32 SelectedKey = -1;
	bool bHasSelectedTrackKey = false;
	FFrameNumber SelectedTrackKeyFrame;

	TArray<FSelectedKeyRef> SelectedKeys;
	bool bMarqueeSelecting = false;
	bool bMarqueeAdditive = false;
	ImVec2 MarqueeStart{};
	ImVec2 MarqueeEnd{};
	TArray<FSelectedKeyRef> MarqueeBaseSelection;

	bool bGroupDragging = false;
	float GroupDragStartSeconds = 0.0f;
	int32 GroupDragMinDelta = 0;
	int32 GroupDragMaxDelta = 0;
	int32 GroupDragAppliedDelta = 0;
	TArray<FGroupDragEntry> GroupDragEntries;
	float GroupShiftSeconds = 0.0f;

	FString AddActorName;
	char PropertyNameBuffer[64] = "FieldOfView";
	FGuid NewCutCamera;
	FString NewAnimationPath;
	FMovieSceneEvent NewEvent;
	char AssetPath[260] = "Sequences/Demo.levelsequence";
};
