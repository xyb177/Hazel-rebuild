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
		float ShadowStrength = 0.0f;
		glm::mat4 LightSpaceMatrix = glm::mat4(1.0f);
		float ShadowBias = 0.0035f;
		float ShadowNormalBias = 0.0015f;
		float ShadowSoftness = 1.0f;
		int ShadowPCFSamples = 1;
		uint32_t ShadowMapRendererID = 0;
		uint32_t ShadowMapResolution = 0;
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
		static void BeginScene(const glm::mat4& viewProjection, const glm::vec3& cameraPosition);
		static void SetClipPlane(const glm::vec4& clipPlane);
		static void ClearClipPlane();
		static void SetFog(const glm::vec4& color, float density, float gradient);
		static void EndScene();

		static void SetDirectionalLight(const DirectionalLightRenderData* light);
		static void SetPointLights(const std::vector<PointLightRenderData>& lights);
		static void SubmitMesh(const std::shared_ptr<Mesh>& mesh, const MeshMaterial& material, const glm::mat4& transform);
	};
}
