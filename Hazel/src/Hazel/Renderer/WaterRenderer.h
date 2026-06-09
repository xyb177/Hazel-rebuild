#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Renderer/EditorCamera.h"
#include "Hazel/Renderer/Scene3DRenderDriver.h"
#include "Hazel/Scene/SceneCamera.h"

namespace Hazel
{
	struct WaterRenderTargetState
	{
		bool Active = false;
		float WaterHeight = 0.0f;
		uint32_t ReflectionTextureRendererID = 0;
		uint32_t RefractionTextureRendererID = 0;
		uint32_t RefractionDepthTextureRendererID = 0;
		glm::vec4 ReflectionClipPlane = { 0.0f, 1.0f, 0.0f, 0.0f };
		glm::vec4 RefractionClipPlane = { 0.0f, -1.0f, 0.0f, 0.0f };
	};

	class WaterRenderer
	{
	public:
		static void Init();
		static void Shutdown();

		static WaterRenderTargetState BuildRenderTargets(const Scene3DFrameData& frameData, uint32_t viewportWidth, uint32_t viewportHeight);
		static bool BeginReflectionPass(const WaterRenderTargetState& state);
		static bool BeginRefractionPass(const WaterRenderTargetState& state);
		static void EndWaterPass();
		static void Render(const EditorCamera& camera, const Scene3DFrameData& frameData, float timeSeconds);
		static void Render(const Camera& camera, const glm::mat4& transform, const Scene3DFrameData& frameData, float timeSeconds);
		static void Render(const glm::mat4& viewProjection, const glm::vec3& cameraPosition, float nearClip, float farClip, const Scene3DFrameData& frameData, float timeSeconds);
	};
}
