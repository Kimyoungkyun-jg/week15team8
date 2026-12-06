#include "EnginePCH.h"
#include "Game/Lobby/LobbyWidgets.h"

#include "Asset/AssetManager.h"

#include <cmath>
#include <span>

namespace
{
	constexpr float ArtWidth = 2172.0f;
	constexpr float ArtHeight = 724.0f;
	constexpr float ExitDoorCenterX = 1070.5f; // Center of the doorway in the source texture.

	// The boundaries run through the dark space between individual letters in the source art.
	struct FLetterRow
	{
		float Y;
		float Boundaries[8];
	};

	constexpr FLetterRow LetterRows[] = {
		{ 296, { 607, 774, 957, 1104, 1260, 1506, 1683, 1834 } },
		{ 370, { 594, 765, 959, 1106, 1259, 1507, 1669, 1834 } },
		{ 400, { 572, 763, 960, 1089, 1263, 1493, 1676, 1821 } },
		{ 439, { 551, 752, 962, 1052, 1255, 1483, 1671, 1794 } },
		{ 485, { 537, 731, 964, 1050, 1247, 1473, 1662, 1772 } },
		{ 536, { 520, 716, 963, 1041, 1227, 1469, 1654, 1763 } },
		{ 614, { 508, 705, 966, 1040, 1233, 1466, 1648, 1752 } },
	};

	struct FLetterMotion
	{
		float Top, Bottom, Height, Period, Phase;
	};

	constexpr FLetterMotion Letters[] = {
		{ 310, 604, 9.0f, 7.4f, 0.42f }, { 362, 572, 8.1f, 8.2f, 2.84f },
		{ 305, 570, 9.7f, 7.9f, 4.57f }, { 350, 540, 7.4f, 8.6f, 1.49f },
		{ 356, 540, 8.6f, 7.1f, 5.72f }, { 306, 565, 9.3f, 9.2f, 3.75f },
		{ 356, 574, 7.9f, 8.0f, 0.84f }, { 357, 585, 8.8f, 7.3f, 4.96f },
		{ 361, 601, 9.6f, 8.8f, 2.16f },
	};

	struct FLookPose
	{
		float Time;
		FVector2 Direction;
	};

	// Repeated poses give each character a pause to look before moving on.
	const FLookPose RiflePoses[] = {
		{ 0.0f, { 0.0f, 0.0f } }, { 1.2f, { 0.0f, 0.0f } },
		{ 3.8f, { -1.0f, -0.77f } }, { 5.0f, { -1.0f, -0.77f } },
		{ 7.4f, { 0.72f, -0.32f } }, { 8.8f, { 0.72f, -0.32f } },
		{ 11.6f, { 1.0f, 0.85f } }, { 13.1f, { 1.0f, 0.85f } },
		{ 15.9f, { -0.64f, 0.45f } }, { 17.2f, { -0.64f, 0.45f } },
		{ 19.4f, { 0.0f, 0.0f } },
	};

	const FLookPose BatPoses[] = {
		{ 0.0f, { 0.0f, 0.0f } }, { 1.2f, { 0.0f, 0.0f } },
		{ 4.2f, { 0.82f, 0.0f } }, { 5.3f, { 0.82f, 0.0f } },
		{ 9.0f, { -1.0f, 0.0f } }, { 10.2f, { -1.0f, 0.0f } },
		{ 13.4f, { 0.0f, 0.0f } },
	};

	const FLookPose MedicPoses[] = {
		{ 0.0f, { 0.0f, 0.0f } }, { 2.0f, { 0.0f, 0.0f } },
		{ 4.5f, { -1.0f, 0.34f } }, { 5.9f, { -1.0f, 0.34f } },
		{ 8.6f, { -0.46f, -0.9f } }, { 10.0f, { -0.46f, -0.9f } },
		{ 13.0f, { 1.0f, -0.35f } }, { 14.4f, { 1.0f, -0.35f } },
		{ 17.1f, { 0.73f, 0.88f } }, { 18.8f, { 0.73f, 0.88f } },
		{ 21.3f, { 0.0f, 0.0f } },
	};

	const FLookPose TorchPoses[] = {
		{ 0.0f, { 0.0f, 0.0f } }, { 1.6f, { 0.0f, 0.0f } },
		{ 4.8f, { 0.87f, -1.0f } }, { 6.0f, { 0.87f, -1.0f } },
		{ 9.0f, { -0.86f, -0.28f } }, { 10.5f, { -0.86f, -0.28f } },
		{ 13.8f, { -1.0f, 0.86f } }, { 15.4f, { -1.0f, 0.86f } },
		{ 18.2f, { 0.92f, 0.54f } }, { 19.6f, { 0.92f, 0.54f } },
		{ 22.7f, { 0.0f, 0.0f } },
	};

	// Both visible segments of the original red line, in source-pixel coordinates.
	const FVector2 HeartbeatLeft[] = {
		{ 638, 613 }, { 861, 609 }, { 874, 599 }, { 888, 625 }, { 901, 576 },
		{ 914, 629 }, { 925, 601 }, { 935, 609 }, { 1010, 608 },
	};

	const FVector2 HeartbeatRight[] = {
		{ 1130, 608 }, { 1199, 608 }, { 1206, 600 }, { 1217, 626 }, { 1232, 575 },
		{ 1244, 629 }, { 1259, 602 }, { 1269, 609 }, { 1548, 612 },
	};

	float Ease(float Low, float High, float Value)
	{
		const float T = FMath::Clamp((Value - Low) / (High - Low), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	float Band(float Value, float Start, float FullFrom, float FullUntil, float End)
	{
		return Ease(Start, FullFrom, Value) * (1.0f - Ease(FullUntil, End, Value));
	}

	FVector2 SamplePose(std::span<const FLookPose> Poses, double ElapsedTime)
	{
		const float Time = static_cast<float>(std::fmod(ElapsedTime, Poses.back().Time));
		for (size_t Index = 1; Index < Poses.size(); ++Index)
		{
			const FLookPose& Next = Poses[Index];
			if (Time >= Next.Time) continue;
			const FLookPose& Previous = Poses[Index - 1];
			return Previous.Direction + (Next.Direction - Previous.Direction) * Ease(Previous.Time, Next.Time, Time);
		}
		return Poses.back().Direction;
	}

	struct FAimTransform
	{
		FAimTransform(float Pitch, float Foreshortening)
			: Cos(std::cos(Pitch)), Sin(std::sin(Pitch)), HorizontalScale(1.0f + Foreshortening) {}

		FVector2 Offset(const FVector2& Point, const FVector2& Pivot) const
		{
			const FVector2 Local = Point - Pivot;
			const float X = Local.X * HorizontalScale;
			return FVector2(X * Cos - Local.Y * Sin, X * Sin + Local.Y * Cos) - Local;
		}

		float Cos, Sin, HorizontalScale;
	};

	void AddQuadIndices(TArray<uint32>& OutIndices, uint32 TopLeft, uint32 TopRight, uint32 BottomRight, uint32 BottomLeft)
	{
		OutIndices.Add(TopLeft); OutIndices.Add(TopRight); OutIndices.Add(BottomRight);
		OutIndices.Add(TopLeft); OutIndices.Add(BottomRight); OutIndices.Add(BottomLeft);
	}

	void DrawHeartbeat(FUIDrawList& DrawList, std::span<const FVector2> Line, const FVector2& Origin,
		float Scale, float Phase, float Opacity)
	{
		const float PulseX = 543.0f + Phase * 516.0f;
		auto GlowAt = [PulseX](float X)
		{
			const float First = Band(X, PulseX - 82.0f, PulseX - 16.0f, PulseX - 5.0f, PulseX + 19.0f);
			const float Second = Band(X, PulseX - 207.0f, PulseX - 148.0f, PulseX - 139.0f, PulseX - 117.0f);
			return FMath::Max(First, Second * 0.67f) * Band(X, 638.0f, 693.0f, 1496.0f, 1548.0f);
		};
		TArray<FUIVertex> Vertices;
		TArray<uint32> Indices;
		for (size_t Index = 1; Index < Line.size(); ++Index)
		{
			const FVector2 Start = Line[Index - 1];
			const FVector2 Delta = Line[Index] - Start;
			const float Length = std::sqrt(Delta.X * Delta.X + Delta.Y * Delta.Y);
			const FVector2 Normal(-Delta.Y / Length, Delta.X / Length);
			const int32 Sections = static_cast<int32>(std::ceil(Length / 7.0f));
			for (int32 Section = 0; Section <= Sections; ++Section)
			{
				const FVector2 Point = Start + Delta * (static_cast<float>(Section) / Sections);
				const float Glow = GlowAt(Point.X) * Opacity;
				const uint32 Base = static_cast<uint32>(Vertices.Num());
				Vertices.Add({ Origin + (Point - Normal * 7.0f) * Scale, {}, FLinearColor(1.0f, 0.12f, 0.06f, 0.0f), 0.0f });
				Vertices.Add({ Origin + Point * Scale, {}, FLinearColor(1.0f, 0.69f, 0.45f, Glow), 0.0f });
				Vertices.Add({ Origin + (Point + Normal * 7.0f) * Scale, {}, FLinearColor(1.0f, 0.12f, 0.06f, 0.0f), 0.0f });
				if (Section == 0) continue;
				AddQuadIndices(Indices, Base - 3, Base, Base + 1, Base - 2);
				AddQuadIndices(Indices, Base - 2, Base + 1, Base + 2, Base - 1);
			}
		}
		DrawList.AddMesh(Vertices, Indices);
	}
}

void UAnimatedMenuTitle::OnLoaded()
{
	Texture = UAssetManager::Get().LoadTexture("UI/Menu/WeAreHere.png");
	TitlePoints.Reset();
	TitleIndices.Reset();

	constexpr float Rows[] = {
		0, 20, 40, 60, 80, 100, 120, 140, 160, 180, 200, 220, 240, 260, 280,
		296, 306, 322, 337, 356, 370, 400, 439, 485, 516, 530, 538, 549, 562,
		575, 585, 599, 614, 631, 657, ArtHeight,
	};
	constexpr uint32 SamplesPerBand = 6;
	constexpr uint32 Columns = (std::size(Letters) + 2) * SamplesPerBand + 1;
	TitlePoints.Reserve(std::size(Rows) * Columns);
	TitleIndices.Reserve((std::size(Rows) - 1) * (Columns - 1) * 6);
	size_t CutRow = 1;
	for (float Y : Rows)
	{
		while (CutRow + 1 < std::size(LetterRows) && Y > LetterRows[CutRow].Y)
			++CutRow;
		const FLetterRow& Above = LetterRows[CutRow - 1];
		const FLetterRow& Below = LetterRows[CutRow];
		const float Blend = FMath::Clamp((Y - Above.Y) / (Below.Y - Above.Y), 0.0f, 1.0f);
		float Boundaries[] = { 0, 174, 0, 0, 0, 0, 0, 0, 0, 0, 2028, ArtWidth };
		for (size_t Index = 0; Index < std::size(Above.Boundaries); ++Index)
			Boundaries[Index + 2] = Above.Boundaries[Index] + (Below.Boundaries[Index] - Above.Boundaries[Index]) * Blend;

		for (int32 BandIndex = 0; BandIndex < static_cast<int32>(std::size(Boundaries)) - 1; ++BandIndex)
		{
			const float Left = Boundaries[BandIndex];
			const float Width = Boundaries[BandIndex + 1] - Left;
			const float Samples[] = { 0.0f, 5.0f, Width * 0.25f, Width * 0.5f, Width * 0.75f, Width - 5.0f };
			const int32 LetterIndex = FMath::Clamp(BandIndex - 1, 0, static_cast<int32>(std::size(Letters)) - 1);
			const FLetterMotion& Letter = Letters[LetterIndex];
			const float Motion = Band(Y, Letter.Top - 20.0f, Letter.Top, Letter.Bottom, Letter.Bottom + 23.0f);
			for (float X : Samples)
			{
				const float ExitIcon = Ease(529.0f, 543.0f, Y) * Band(Left + X, 986.0f, 1007.0f, 1126.0f, 1144.0f);
				const bool bLetter = BandIndex > 0 && BandIndex < static_cast<int32>(std::size(Boundaries)) - 2;
				const float Weight = bLetter && X > 0.0f ? Motion * (1.0f - ExitIcon) : 0.0f;
				TitlePoints.Add({ FVector2(Left + X, Y), LetterIndex, Weight });
			}
		}
		TitlePoints.Add({ FVector2(ArtWidth, Y), 0, 0.0f });
	}

	for (uint32 Row = 1; Row < std::size(Rows); ++Row)
	{
		for (uint32 Column = 1; Column < Columns; ++Column)
		{
			const uint32 BottomRight = Row * Columns + Column;
			AddQuadIndices(TitleIndices, BottomRight - Columns - 1, BottomRight - Columns, BottomRight, BottomRight - 1);
		}
	}
}

void UAnimatedMenuTitle::Tick(float DeltaTime)
{
	ElapsedTime += DeltaTime;
}

void UAnimatedMenuTitle::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	if (!IsVisible() || !Texture) return;
	const float Scale = FMath::Min(CachedRect.W / ArtWidth, CachedRect.H / ArtHeight);
	if (Scale <= 0.0f) return;
	const float Opacity = ParentOpacity * RenderOpacity;
	const FVector2 Origin(CachedRect.X + CachedRect.W * 0.5f - ExitDoorCenterX * Scale, CachedRect.Y);
	const FLinearColor Tint(1.0f, 1.0f, 1.0f, Opacity);

	float LetterOffset[std::size(Letters)];
	for (size_t Index = 0; Index < std::size(Letters); ++Index)
	{
		const FLetterMotion& Letter = Letters[Index];
		LetterOffset[Index] = Letter.Height * static_cast<float>(std::sin(ElapsedTime * (2.0 * PI / Letter.Period) + Letter.Phase));
	}

	const FVector2 Rifle = SamplePose(RiflePoses, ElapsedTime);
	const FVector2 Bat = SamplePose(BatPoses, ElapsedTime + 2.7);
	const FVector2 Medic = SamplePose(MedicPoses, ElapsedTime + 4.0);
	const FVector2 Torch = SamplePose(TorchPoses, ElapsedTime + 1.4);
	const FAimTransform RifleAim(-0.15f * Rifle.Y, 0.12f * Rifle.X);
	const FAimTransform BatSwing(0.16f * Bat.X, 0.0f);
	const FAimTransform MedicTurn(0.10f * Medic.X, -0.12f * std::abs(Medic.X));
	const FAimTransform TorchAim(0.12f * Torch.Y, 0.14f * Torch.X);
	const FVector2 MedicShift(Medic.X * 19.0f, Medic.Y * 13.0f);

	TArray<FUIVertex> Vertices;
	Vertices.Reserve(TitlePoints.Num());
	for (const FTitlePoint& Vertex : TitlePoints)
	{
		const FVector2& Point = Vertex.Source;
		FVector2 Offset(0.0f, LetterOffset[Vertex.LetterIndex] * Vertex.LetterWeight);
		if (Point.Y < 344.0f)
		{
			// Limit each movement to the character part that should move and feather it at the joint.
			const float RifleWeight = Band(Point.X, 363, 417, 714, 812) * (1.0f - Ease(216, 295, Point.Y));
			const float HeadWeight = Band(Point.X, 553, 602, 717, 750) * (1.0f - Ease(142, 207, Point.Y));
			Offset = Offset + RifleAim.Offset(Point, { 657, 224 }) * RifleWeight + Rifle * (13.0f * HeadWeight);

			const float BatCenter = 1032.0f + (237.0f - Point.Y) * 0.45f;
			const float BatWeight = (1.0f - Ease(25, 70, std::abs(Point.X - BatCenter))) * (1.0f - Ease(214, 276, Point.Y));
			Offset = Offset + BatSwing.Offset(Point, { 1032, 239 }) * BatWeight;

			const float MedicWeight = Band(Point.X, 1118, 1158, 1287, 1337) * (1.0f - Ease(87, 143, Point.Y));
			Offset = Offset + (MedicTurn.Offset(Point, { 1230, 112 }) + MedicShift) * MedicWeight;

			const float TorchWeight = Ease(1518, 1583, Point.X) * (1.0f - Ease(313, 344, Point.Y));
			Offset = Offset + TorchAim.Offset(Point, { 1549, 265 }) * TorchWeight;
		}
		Vertices.Add({ Origin + (Point + Offset) * Scale, { Point.X / ArtWidth, Point.Y / ArtHeight }, Tint, 0.0f });
	}
	DrawList.AddMesh(Vertices, TitleIndices, Texture);

	const float HeartbeatPhase = static_cast<float>(std::fmod(ElapsedTime + 0.36, 4.8));
	if (HeartbeatPhase < 2.35f)
	{
		DrawHeartbeat(DrawList, HeartbeatLeft, Origin, Scale, HeartbeatPhase, Opacity);
		DrawHeartbeat(DrawList, HeartbeatRight, Origin, Scale, HeartbeatPhase, Opacity);
	}
}
