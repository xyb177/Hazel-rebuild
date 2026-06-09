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
		std::string AlbedoTextureAsset;
		std::string NormalTextureAsset;
		std::string SpecularTextureAsset;
		std::string EnvironmentMapAsset;
		float ShineDamper = 16.0f;
		float Reflectivity = 0.12f;
		float EnvironmentStrength = 0.0f;
		bool UseTexture = false;
		bool UseNormalMap = false;
		bool UseSpecularMap = false;
		bool UseEnvironmentMap = false;
		bool Transparent = false;
		bool FakeLighting = false;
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
		float ShadowDistance = 40.0f;
		float ShadowBias = 0.0035f;
		float ShadowNormalBias = 0.0015f;
		float ShadowSoftness = 1.0f;
		int ShadowPCFSamples = 3;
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
		float Rotation = 0.0f;
		float DayNightBlend = 0.0f;
		glm::vec3 ZenithColor = { 0.09f, 0.18f, 0.34f };
		glm::vec3 HorizonColor = { 0.62f, 0.76f, 0.96f };
		glm::vec3 GroundColor = { 0.18f, 0.20f, 0.24f };
		glm::vec3 FogColor = { 0.62f, 0.76f, 0.96f };
	};

	struct Scene3DWaterItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::mat4 Transform = glm::mat4(1.0f);
		glm::vec2 Size = { 24.0f, 24.0f };
		float Height = 0.0f;
		float WaveStrength = 0.03f;
		float WaveSpeed = 0.12f;
		float Reflectivity = 0.55f;
		float FresnelPower = 3.0f;
		glm::vec4 ShallowColor = { 0.10f, 0.45f, 0.62f, 0.82f };
		glm::vec4 DeepColor = { 0.03f, 0.14f, 0.24f, 0.92f };
		std::string DUDVMapAsset;
		std::string NormalMapAsset;
	};

	struct Scene3DTerrainItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::mat4 Transform = glm::mat4(1.0f);
		glm::vec2 WorldSize = { 96.0f, 96.0f };
		glm::vec2 HeightRange = { -4.0f, 8.0f };
		float Tiling = 8.0f;
		glm::vec4 TintColor = { 0.48f, 0.56f, 0.44f, 1.0f };
		std::string HeightmapAsset;
		std::string BlendMapAsset;
		std::string BackgroundTextureAsset;
		std::string RTextureAsset;
		std::string GTextureAsset;
		std::string BTextureAsset;
		bool CastShadows = true;
		bool ReceiveShadows = true;
	};

	struct Scene3DParticleEmitterItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::vec3 Position = glm::vec3(0.0f);
		glm::vec3 Velocity = { 0.0f, 2.6f, 0.0f };
		glm::vec3 VelocityRandomness = { 0.9f, 0.8f, 0.9f };
		glm::vec4 StartColor = { 1.0f, 0.72f, 0.28f, 1.0f };
		glm::vec4 EndColor = { 0.95f, 0.22f, 0.08f, 0.0f };
		float SpawnRate = 22.0f;
		float Lifetime = 1.35f;
		float SizeBegin = 0.22f;
		float SizeEnd = 0.02f;
		float Gravity = -0.35f;
		uint32_t MaxParticles = 128;
		std::string TextureAsset;
		bool Looping = true;
	};

	struct Scene3DFogItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::vec4 Color = { 0.62f, 0.76f, 0.96f, 1.0f };
		float Density = 0.018f;
		float Gradient = 1.8f;
		float HeightFalloff = 0.0f;
		bool Enabled = true;
	};

	struct Scene3DPostProcessItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		float Exposure = 1.0f;
		float BloomThreshold = 0.78f;
		float BloomIntensity = 0.65f;
		float Contrast = 1.04f;
		float Saturation = 1.0f;
		bool EnableHDR = true;
		bool EnableBloom = true;
		bool EnableToneMapping = true;
	};

	struct Scene3DEnvironmentProbeItem
	{
		UUID EntityID = 0;
		std::string EntityName;
		glm::vec3 Position = glm::vec3(0.0f);
		std::string CubemapAsset;
		float Intensity = 1.0f;
		float Radius = 18.0f;
		bool Infinite = true;
	};

	struct Scene3DFrameData
	{
		std::vector<Scene3DMeshRenderItem> Meshes;
		std::vector<Scene3DDirectionalLightItem> DirectionalLights;
		std::vector<Scene3DPointLightItem> PointLights;
		std::vector<Scene3DWaterItem> Water;
		std::vector<Scene3DTerrainItem> Terrain;
		std::vector<Scene3DParticleEmitterItem> ParticleEmitters;
		std::vector<Scene3DEnvironmentProbeItem> EnvironmentProbes;
		std::optional<Scene3DFogItem> Fog;
		std::optional<Scene3DPostProcessItem> PostProcess;
		std::optional<Scene3DSkyboxItem> Skybox;
	};

	class Scene3DRenderDriver
	{
	public:
		static Scene3DFrameData CollectFrameData(const Ref<Scene>& scene);
		static glm::vec4 ComputeMeshPreviewTint(const Scene3DMeshRenderItem& mesh, const Scene3DFrameData& frameData);
	};
}
