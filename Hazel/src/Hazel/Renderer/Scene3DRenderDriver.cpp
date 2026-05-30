#include "hzpch.h"
#include "Scene3DRenderDriver.h"

#include "Hazel/Scene/Components.h"

#include <algorithm>

namespace Hazel
{
	Scene3DFrameData Scene3DRenderDriver::CollectFrameData(const Ref<Scene>& scene)
	{
		Scene3DFrameData frameData;
		if (!scene)
			return frameData;

		auto meshView = scene->m_Registry.view<IDComponent, TagComponent, TransformComponent, MeshRendererComponent>();
		for (auto entityHandle : meshView)
		{
			const auto& id = meshView.get<IDComponent>(entityHandle);
			const auto& tag = meshView.get<TagComponent>(entityHandle);
			const auto& transform = meshView.get<TransformComponent>(entityHandle);
			const auto& mesh = meshView.get<MeshRendererComponent>(entityHandle);

			Scene3DMeshRenderItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Transform = transform.GetTransform();
			item.MeshAsset = mesh.MeshAsset;
			item.MaterialAsset = mesh.MaterialAsset;
			item.TintColor = mesh.TintColor;
			item.CastShadows = mesh.CastShadows;
			item.ReceiveShadows = mesh.ReceiveShadows;
			frameData.Meshes.push_back(std::move(item));
		}

		auto directionalLightView = scene->m_Registry.view<IDComponent, TagComponent, DirectionalLightComponent>();
		for (auto entityHandle : directionalLightView)
		{
			const auto& id = directionalLightView.get<IDComponent>(entityHandle);
			const auto& tag = directionalLightView.get<TagComponent>(entityHandle);
			const auto& light = directionalLightView.get<DirectionalLightComponent>(entityHandle);

			Scene3DDirectionalLightItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Direction = light.Direction;
			item.Color = light.Color;
			item.Intensity = light.Intensity;
			item.CastShadows = light.CastShadows;
			frameData.DirectionalLights.push_back(std::move(item));
		}

		auto pointLightView = scene->m_Registry.view<IDComponent, TagComponent, TransformComponent, PointLightComponent>();
		for (auto entityHandle : pointLightView)
		{
			const auto& id = pointLightView.get<IDComponent>(entityHandle);
			const auto& tag = pointLightView.get<TagComponent>(entityHandle);
			const auto& transform = pointLightView.get<TransformComponent>(entityHandle);
			const auto& light = pointLightView.get<PointLightComponent>(entityHandle);

			Scene3DPointLightItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Position = transform.Translation;
			item.Color = light.Color;
			item.Intensity = light.Intensity;
			item.Range = light.Range;
			frameData.PointLights.push_back(std::move(item));
		}

		auto skyboxView = scene->m_Registry.view<IDComponent, TagComponent, SkyboxComponent>();
		if (!skyboxView.empty())
		{
			const auto entityHandle = *skyboxView.begin();
			const auto& id = skyboxView.get<IDComponent>(entityHandle);
			const auto& tag = skyboxView.get<TagComponent>(entityHandle);
			const auto& skybox = skyboxView.get<SkyboxComponent>(entityHandle);

			Scene3DSkyboxItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.CubemapAsset = skybox.CubemapAsset;
			item.Exposure = skybox.Exposure;
			frameData.Skybox = std::move(item);
		}

		return frameData;
	}

	glm::vec4 Scene3DRenderDriver::ComputeMeshPreviewTint(const Scene3DMeshRenderItem& mesh, const Scene3DFrameData& frameData)
	{
		glm::vec3 tint = glm::vec3(mesh.TintColor);
		const float directionalBoost = std::clamp(0.14f * static_cast<float>(frameData.DirectionalLights.size()), 0.0f, 0.28f);
		const float pointBoost = std::clamp(0.06f * static_cast<float>(frameData.PointLights.size()), 0.0f, 0.18f);
		const float skyboxBoost = frameData.Skybox.has_value() ? std::clamp(0.04f * frameData.Skybox->Exposure, 0.0f, 0.14f) : 0.0f;
		const float shadowPenalty = mesh.CastShadows ? 0.0f : 0.05f;
		const float receivePenalty = mesh.ReceiveShadows ? 0.0f : 0.03f;
		const float brightness = std::clamp(0.72f + directionalBoost + pointBoost + skyboxBoost - shadowPenalty - receivePenalty, 0.35f, 1.25f);
		tint *= brightness;
		tint = glm::clamp(tint, glm::vec3(0.0f), glm::vec3(1.0f));
		return { tint.r, tint.g, tint.b, mesh.TintColor.a };
	}
}
