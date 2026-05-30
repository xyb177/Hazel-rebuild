#pragma once

#include "Hazel/Renderer/EditorCamera.h"
#include "Hazel/Renderer/Mesh.h"
#include "Hazel/Scene/SceneCamera.h"

namespace Hazel
{
	struct DirectionalLightRenderData
	{
		glm::vec3 Direction = { -0.35f, -1.0f, -0.15f };
		glm::vec4 Color = { 1.0f, 1.0f, 1.0f, 1.0f };
		float Intensity = 1.0f;
	};

	struct PointLightRenderData
	{
		glm::vec3 Position = glm::vec3(0.0f);
		glm::vec4 Color = { 1.0f, 1.0f, 1.0f, 1.0f };
		float Intensity = 1.0f;
		float Range = 8.0f;
	};

	class Renderer3D
	{
	public:
		static void Init();
		static void Shutdown();

		static void BeginScene(const EditorCamera& camera);
		static void BeginScene(const Camera& camera, const glm::mat4& transform);
		static void EndScene();

		static void SetDirectionalLight(const DirectionalLightRenderData* light);
		static void SetPointLights(const std::vector<PointLightRenderData>& lights);
		static void SubmitMesh(const std::shared_ptr<Mesh>& mesh, const MeshMaterial& material, const glm::mat4& transform);
	};
}
