#pragma once

#include "Hazel/Renderer/EditorCamera.h"
#include "Hazel/Scene/SceneCamera.h"

namespace Hazel
{
	struct SkyboxRenderData
	{
		float Exposure = 1.0f;
		float Rotation = 0.0f;
		float DayNightBlend = 0.0f;
		glm::vec3 ZenithColor = { 0.09f, 0.18f, 0.34f };
		glm::vec3 HorizonColor = { 0.62f, 0.76f, 0.96f };
		glm::vec3 GroundColor = { 0.18f, 0.20f, 0.24f };
		glm::vec3 FogColor = { 0.62f, 0.76f, 0.96f };
	};

	class SkyboxRenderer
	{
	public:
		static void Init();
		static void Shutdown();

		static void BeginScene(const EditorCamera& camera);
		static void BeginScene(const Camera& camera, const glm::mat4& transform);
		static void BeginScene(const glm::mat4& projection, const glm::mat4& view);
		static void EndScene();

		static void Submit(const SkyboxRenderData& data);
	};
}
