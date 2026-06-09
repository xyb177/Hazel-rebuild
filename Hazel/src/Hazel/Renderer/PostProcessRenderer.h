#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Renderer/Scene3DRenderDriver.h"

namespace Hazel
{
	struct PostProcessResult
	{
		glm::vec4 ClearColor = { 0.1f, 0.1f, 0.1f, 1.0f };
		glm::vec4 OverlayColor = { 0.0f, 0.0f, 0.0f, 0.0f };
		glm::vec4 BrightColor = { 0.0f, 0.0f, 0.0f, 0.0f };
		glm::vec4 BlurColor = { 0.0f, 0.0f, 0.0f, 0.0f };
		float Exposure = 1.0f;
		float BloomIntensity = 0.0f;
		float BloomThreshold = 1.0f;
		float BlurStrength = 0.0f;
		float CombineStrength = 0.0f;
		float Contrast = 1.0f;
		float Saturation = 1.0f;
	};

	class PostProcessRenderer
	{
	public:
		static void Init();
		static void Shutdown();
		static PostProcessResult BuildResult(const Scene3DFrameData& frameData);
	};
}
