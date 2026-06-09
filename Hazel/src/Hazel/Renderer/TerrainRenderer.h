#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Renderer/EditorCamera.h"
#include "Hazel/Renderer/Scene3DRenderDriver.h"
#include "Hazel/Renderer/ShadowRenderer.h"
#include "Hazel/Scene/SceneCamera.h"

namespace Hazel
{
	struct TerrainRenderDebugStats
	{
		uint32_t SubmittedTerrainCount = 0;
		uint32_t ShadowedTerrainCount = 0;
	};

	class TerrainRenderer
	{
	public:
		static void Init();
		static void Shutdown();

		static void SetClipPlane(const glm::vec4& clipPlane);
		static void ClearClipPlane();
		static void Render(const EditorCamera& camera, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult);
		static void Render(const Camera& camera, const glm::mat4& transform, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult);
		static void Render(const glm::mat4& viewProjection, const glm::vec3& cameraPosition, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult);
		static TerrainRenderDebugStats GetDebugStats();
	};
}
