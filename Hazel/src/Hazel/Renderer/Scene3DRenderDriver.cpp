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
			item.AlbedoTextureAsset = mesh.AlbedoTextureAsset;
			item.NormalTextureAsset = mesh.NormalTextureAsset;
			item.SpecularTextureAsset = mesh.SpecularTextureAsset;
			item.EnvironmentMapAsset = mesh.EnvironmentMapAsset;
			item.ShineDamper = mesh.ShineDamper;
			item.Reflectivity = mesh.Reflectivity;
			item.EnvironmentStrength = mesh.EnvironmentStrength;
			item.UseTexture = mesh.UseTexture;
			item.UseNormalMap = mesh.UseNormalMap;
			item.UseSpecularMap = mesh.UseSpecularMap;
			item.UseEnvironmentMap = mesh.UseEnvironmentMap;
			item.Transparent = mesh.Transparent;
			item.FakeLighting = mesh.FakeLighting;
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
			item.ShadowDistance = light.ShadowDistance;
			item.ShadowBias = light.ShadowBias;
			item.ShadowNormalBias = light.ShadowNormalBias;
			item.ShadowSoftness = light.ShadowSoftness;
			item.ShadowPCFSamples = light.ShadowPCFSamples;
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
			item.Rotation = skybox.Rotation;
			item.DayNightBlend = skybox.DayNightBlend;
			item.ZenithColor = skybox.ZenithColor;
			item.HorizonColor = skybox.HorizonColor;
			item.GroundColor = skybox.GroundColor;
			item.FogColor = skybox.FogColor;
			frameData.Skybox = std::move(item);
		}

		auto waterView = scene->m_Registry.view<IDComponent, TagComponent, TransformComponent, WaterComponent>();
		for (auto entityHandle : waterView)
		{
			const auto& id = waterView.get<IDComponent>(entityHandle);
			const auto& tag = waterView.get<TagComponent>(entityHandle);
			const auto& transform = waterView.get<TransformComponent>(entityHandle);
			const auto& water = waterView.get<WaterComponent>(entityHandle);

			Scene3DWaterItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Transform = transform.GetTransform();
			item.Size = water.Size;
			item.Height = water.Height;
			item.WaveStrength = water.WaveStrength;
			item.WaveSpeed = water.WaveSpeed;
			item.Reflectivity = water.Reflectivity;
			item.FresnelPower = water.FresnelPower;
			item.ShallowColor = water.ShallowColor;
			item.DeepColor = water.DeepColor;
			item.DUDVMapAsset = water.DUDVMapAsset;
			item.NormalMapAsset = water.NormalMapAsset;
			frameData.Water.push_back(std::move(item));
		}

		auto terrainView = scene->m_Registry.view<IDComponent, TagComponent, TransformComponent, TerrainComponent>();
		for (auto entityHandle : terrainView)
		{
			const auto& id = terrainView.get<IDComponent>(entityHandle);
			const auto& tag = terrainView.get<TagComponent>(entityHandle);
			const auto& transform = terrainView.get<TransformComponent>(entityHandle);
			const auto& terrain = terrainView.get<TerrainComponent>(entityHandle);

			Scene3DTerrainItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Transform = transform.GetTransform();
			item.WorldSize = terrain.WorldSize;
			item.HeightRange = terrain.HeightRange;
			item.Tiling = terrain.Tiling;
			item.TintColor = terrain.TintColor;
			item.HeightmapAsset = terrain.HeightmapAsset;
			item.BlendMapAsset = terrain.BlendMapAsset;
			item.BackgroundTextureAsset = terrain.BackgroundTextureAsset;
			item.RTextureAsset = terrain.RTextureAsset;
			item.GTextureAsset = terrain.GTextureAsset;
			item.BTextureAsset = terrain.BTextureAsset;
			item.CastShadows = terrain.CastShadows;
			item.ReceiveShadows = terrain.ReceiveShadows;
			frameData.Terrain.push_back(std::move(item));
		}

		auto particleView = scene->m_Registry.view<IDComponent, TagComponent, TransformComponent, ParticleEmitterComponent>();
		for (auto entityHandle : particleView)
		{
			const auto& id = particleView.get<IDComponent>(entityHandle);
			const auto& tag = particleView.get<TagComponent>(entityHandle);
			const auto& transform = particleView.get<TransformComponent>(entityHandle);
			const auto& emitter = particleView.get<ParticleEmitterComponent>(entityHandle);

			Scene3DParticleEmitterItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Position = transform.Translation;
			item.Velocity = emitter.Velocity;
			item.VelocityRandomness = emitter.VelocityRandomness;
			item.StartColor = emitter.StartColor;
			item.EndColor = emitter.EndColor;
			item.SpawnRate = emitter.SpawnRate;
			item.Lifetime = emitter.Lifetime;
			item.SizeBegin = emitter.SizeBegin;
			item.SizeEnd = emitter.SizeEnd;
			item.Gravity = emitter.Gravity;
			item.MaxParticles = emitter.MaxParticles;
			item.TextureAsset = emitter.TextureAsset;
			item.Looping = emitter.Looping;
			frameData.ParticleEmitters.push_back(std::move(item));
		}

		auto fogView = scene->m_Registry.view<IDComponent, TagComponent, FogComponent>();
		if (!fogView.empty())
		{
			const auto entityHandle = *fogView.begin();
			const auto& id = fogView.get<IDComponent>(entityHandle);
			const auto& tag = fogView.get<TagComponent>(entityHandle);
			const auto& fog = fogView.get<FogComponent>(entityHandle);

			Scene3DFogItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Color = fog.Color;
			item.Density = fog.Density;
			item.Gradient = fog.Gradient;
			item.HeightFalloff = fog.HeightFalloff;
			item.Enabled = fog.Enabled;
			frameData.Fog = std::move(item);
		}

		auto postProcessView = scene->m_Registry.view<IDComponent, TagComponent, PostProcessVolumeComponent>();
		if (!postProcessView.empty())
		{
			const auto entityHandle = *postProcessView.begin();
			const auto& id = postProcessView.get<IDComponent>(entityHandle);
			const auto& tag = postProcessView.get<TagComponent>(entityHandle);
			const auto& postProcess = postProcessView.get<PostProcessVolumeComponent>(entityHandle);

			Scene3DPostProcessItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Exposure = postProcess.Exposure;
			item.BloomThreshold = postProcess.BloomThreshold;
			item.BloomIntensity = postProcess.BloomIntensity;
			item.Contrast = postProcess.Contrast;
			item.Saturation = postProcess.Saturation;
			item.EnableHDR = postProcess.EnableHDR;
			item.EnableBloom = postProcess.EnableBloom;
			item.EnableToneMapping = postProcess.EnableToneMapping;
			frameData.PostProcess = std::move(item);
		}

		auto environmentProbeView = scene->m_Registry.view<IDComponent, TagComponent, TransformComponent, EnvironmentProbeComponent>();
		for (auto entityHandle : environmentProbeView)
		{
			const auto& id = environmentProbeView.get<IDComponent>(entityHandle);
			const auto& tag = environmentProbeView.get<TagComponent>(entityHandle);
			const auto& transform = environmentProbeView.get<TransformComponent>(entityHandle);
			const auto& probe = environmentProbeView.get<EnvironmentProbeComponent>(entityHandle);

			Scene3DEnvironmentProbeItem item;
			item.EntityID = id.ID;
			item.EntityName = tag.Tag;
			item.Position = transform.Translation;
			item.CubemapAsset = probe.CubemapAsset;
			item.Intensity = probe.Intensity;
			item.Radius = probe.Radius;
			item.Infinite = probe.Infinite;
			frameData.EnvironmentProbes.push_back(std::move(item));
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
