#pragma once

#include "Render/PipelineState.h"
#include "Render/Buffer.h"

class UWorld;
struct FSceneView;

class FGameplayOutlineRenderer
{
public:
	FGameplayOutlineRenderer();
	void Render(UWorld& World, const FSceneView& View, uint32 Width, uint32 Height);

private:
	FShaderProgram* Shader = nullptr;
	FPipelineState MaskPipeline;
	FPipelineState OutlinePipeline;
	TUniquePtr<FConstantBuffer> ConstantBuffer;
};
