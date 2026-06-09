#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Renderer/Scene3DRenderDriver.h"

namespace Hazel
{
	struct ShadowRenderResult
	{
		bool Enabled = false;
		glm::mat4 LightSpaceMatrix = glm::mat4(1.0f);
		float ShadowStrength = 0.0f;
		float ShadowBias = 0.0f;
		float ShadowNormalBias = 0.0f;
		float ShadowSoftness = 0.0f;
		int ShadowPCFSamples = 1;
		uint32_t DepthTextureRendererID = 0;
		uint32_t DepthMapResolution = 0;
		uint32_t RenderedCasterCount = 0;
		glm::vec3 FrustumCenter = glm::vec3(0.0f);
		glm::vec3 SceneCenter = glm::vec3(0.0f);
		glm::vec3 FocusCenter = glm::vec3(0.0f);
		glm::vec3 LightMinExtents = glm::vec3(0.0f);
		glm::vec3 LightMaxExtents = glm::vec3(0.0f);
	};

	class ShadowRenderer
	{
	public:
		static void Init();
		static void Shutdown();
		static ShadowRenderResult Render(const Scene3DFrameData& frameData, const glm::mat4& cameraProjection, const glm::mat4& cameraView);
	};
}
