#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Scene/Scene.h"

#include <optional>
#include <string>
#include <vector>

namespace Hazel
{
	struct Scene3DMeshRenderItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::mat4 Transform = glm::mat4(1.0f);
		std::string MeshAsset;
		std::string MaterialAsset;
		glm::vec4 TintColor = glm::vec4(1.0f);
		bool CastShadows = true;
		bool ReceiveShadows = true;
	};

	struct Scene3DDirectionalLightItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::vec3 Direction = { 0.0f, -1.0f, 0.0f };
		glm::vec4 Color = glm::vec4(1.0f);
		float Intensity = 1.0f;
		bool CastShadows = true;
	};

	struct Scene3DPointLightItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::vec3 Position = glm::vec3(0.0f);
		glm::vec4 Color = glm::vec4(1.0f);
		float Intensity = 1.0f;
		float Range = 8.0f;
	};

	struct Scene3DSkyboxItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		std::string CubemapAsset;
		float Exposure = 1.0f;
	};

	struct Scene3DFrameData
	{
		std::vector<Scene3DMeshRenderItem> Meshes;
		std::vector<Scene3DDirectionalLightItem> DirectionalLights;
		std::vector<Scene3DPointLightItem> PointLights;
		std::optional<Scene3DSkyboxItem> Skybox;
	};

	class Scene3DRenderDriver
	{
	public:
		static Scene3DFrameData CollectFrameData(const Ref<Scene>& scene);
		static glm::vec4 ComputeMeshPreviewTint(const Scene3DMeshRenderItem& mesh, const Scene3DFrameData& frameData);
	};
}
