#pragma once

#include "Math/Matrix.h"
#include "Math/Vector.h"

// Outline의 월드·투영 행렬과 View별 픽셀 크기·확장 두께를 담는다.
struct FOutlineData
{
	FMatrix World;
	FMatrix NormalMatrix;
	FMatrix ViewProj;
	FVector4 ViewportAndThickness;
	FVector4 Color = FVector4(1.0f, 1.0f, 0.0f, 1.0f);
};
