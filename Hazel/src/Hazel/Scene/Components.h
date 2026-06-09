#pragma once

#include "SceneCamera.h"
#include "Hazel/Core/UUID.h"
#include "Hazel/Renderer/Font.h"
#include "Hazel/Renderer/Texture.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>

namespace Hazel {

	struct IDComponent
	{
		UUID ID;

		IDComponent() = default;
		IDComponent(const IDComponent&) = default;
	};

	struct TagComponent
	{
		std::string Tag;

		TagComponent() = default;
		TagComponent(const TagComponent&) = default;
		TagComponent(const std::string& tag)
			: Tag(tag) {}
	};

	struct TransformComponent
	{
		glm::vec3 Translation = { 0.0f, 0.0f, 0.0f };
		glm::vec3 Rotation = { 0.0f, 0.0f, 0.0f };
		glm::vec3 Scale = { 1.0f, 1.0f, 1.0f };

		TransformComponent() = default;
		TransformComponent(const TransformComponent&) = default;
		TransformComponent(const glm::vec3& translation)
			: Translation(translation) {}

		glm::mat4 GetTransform() const
		{
			glm::mat4 rotation = glm::toMat4(glm::quat(Rotation));

			return glm::translate(glm::mat4(1.0f), Translation)
				* rotation
				* glm::scale(glm::mat4(1.0f), Scale);
		}
	};

	struct SpriteRendererComponent
	{
		glm::vec4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
		Ref<Texture2D> Texture;
		float TilingFactor = 1.0f;

		SpriteRendererComponent() = default;
		SpriteRendererComponent(const SpriteRendererComponent&) = default;
		SpriteRendererComponent(const glm::vec4& color)
			: Color(color) {}
	};

	struct CircleRendererComponent
	{
		glm::vec4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
		float Thickness = 1.0f;
		float Fade = 0.005f;

		CircleRendererComponent() = default;
		CircleRendererComponent(const CircleRendererComponent&) = default;
	};

	struct MeshRendererComponent
	{
		std::string MeshAsset;
		std::string MaterialAsset;
		glm::vec4 TintColor{ 0.85f, 0.85f, 0.85f, 1.0f };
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

		MeshRendererComponent() = default;
		MeshRendererComponent(const MeshRendererComponent&) = default;
	};

	struct CameraComponent
	{
		SceneCamera Camera;
		bool Primary = true;
		bool FixedAspectRatio = false;
		bool PerspectiveProjection = false;

		CameraComponent() = default;
		CameraComponent(const CameraComponent&) = default;
	};

	struct DirectionalLightComponent
	{
		glm::vec3 Direction = { -0.35f, -1.0f, -0.15f };
		glm::vec4 Color = { 1.0f, 0.98f, 0.92f, 1.0f };
		float Intensity = 1.0f;
		float ShadowDistance = 40.0f;
		float ShadowBias = 0.0035f;
		float ShadowNormalBias = 0.0015f;
		float ShadowSoftness = 1.0f;
		int ShadowPCFSamples = 3;
		bool CastShadows = true;

		DirectionalLightComponent() = default;
		DirectionalLightComponent(const DirectionalLightComponent&) = default;
	};

	struct PointLightComponent
	{
		glm::vec4 Color = { 1.0f, 0.92f, 0.78f, 1.0f };
		float Intensity = 1.0f;
		float Range = 8.0f;

		PointLightComponent() = default;
		PointLightComponent(const PointLightComponent&) = default;
	};

	struct SkyboxComponent
	{
		std::string CubemapAsset;
		float Exposure = 1.0f;
		float Rotation = 0.0f;
		float DayNightBlend = 0.0f;
		glm::vec3 ZenithColor = { 0.09f, 0.18f, 0.34f };
		glm::vec3 HorizonColor = { 0.62f, 0.76f, 0.96f };
		glm::vec3 GroundColor = { 0.18f, 0.20f, 0.24f };
		glm::vec3 FogColor = { 0.62f, 0.76f, 0.96f };

		SkyboxComponent() = default;
		SkyboxComponent(const SkyboxComponent&) = default;
	};

	struct WaterComponent
	{
		glm::vec2 Size = { 24.0f, 24.0f };
		float Height = 0.0f;
		float WaveStrength = 0.03f;
		float WaveSpeed = 0.12f;
		float Reflectivity = 0.55f;
		float FresnelPower = 3.0f;
		glm::vec4 ShallowColor = { 0.10f, 0.45f, 0.62f, 0.82f };
		glm::vec4 DeepColor = { 0.03f, 0.14f, 0.24f, 0.92f };
		std::string DUDVMapAsset = "Textures/Water/waterDUDV.png";
		std::string NormalMapAsset = "Textures/Water/normal.png";

		WaterComponent() = default;
		WaterComponent(const WaterComponent&) = default;
	};

	struct TerrainComponent
	{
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

		TerrainComponent() = default;
		TerrainComponent(const TerrainComponent&) = default;
	};

	struct ParticleEmitterComponent
	{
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

		ParticleEmitterComponent() = default;
		ParticleEmitterComponent(const ParticleEmitterComponent&) = default;
	};

	struct FogComponent
	{
		glm::vec4 Color = { 0.62f, 0.76f, 0.96f, 1.0f };
		float Density = 0.018f;
		float Gradient = 1.8f;
		float HeightFalloff = 0.0f;
		bool Enabled = true;

		FogComponent() = default;
		FogComponent(const FogComponent&) = default;
	};

	struct PostProcessVolumeComponent
	{
		float Exposure = 1.0f;
		float BloomThreshold = 0.78f;
		float BloomIntensity = 0.65f;
		float Contrast = 1.04f;
		float Saturation = 1.0f;
		bool EnableHDR = true;
		bool EnableBloom = true;
		bool EnableToneMapping = true;

		PostProcessVolumeComponent() = default;
		PostProcessVolumeComponent(const PostProcessVolumeComponent&) = default;
	};

	struct EnvironmentProbeComponent
	{
		std::string CubemapAsset;
		float Intensity = 1.0f;
		float Radius = 18.0f;
		bool Infinite = true;

		EnvironmentProbeComponent() = default;
		EnvironmentProbeComponent(const EnvironmentProbeComponent&) = default;
	};

	struct ScriptComponent
	{
		std::string ClassName;

		ScriptComponent() = default;
		ScriptComponent(const ScriptComponent&) = default;
	};

	class ScriptableEntity;

	struct NativeScriptComponent
	{
		ScriptableEntity* Instance = nullptr;

		ScriptableEntity*(*InstantiateScript)();
		void (*DestroyScript)(NativeScriptComponent*);

		template<typename T>
		void Bind()
		{
			InstantiateScript = []() { return static_cast<ScriptableEntity*>(new T()); };
			DestroyScript = [](NativeScriptComponent* nsc) { delete nsc->Instance; nsc->Instance = nullptr; };
		}
	};

	struct Rigidbody2DComponent
	{
		enum class BodyType { Static = 0, Dynamic, Kinematic };
		BodyType Type = BodyType::Static;
		bool FixedRotation = false;
		void* RuntimeBody = nullptr;

		Rigidbody2DComponent() = default;
		Rigidbody2DComponent(const Rigidbody2DComponent&) = default;
	};

	struct BoxCollider2DComponent
	{
		glm::vec2 Offset = { 0.0f, 0.0f };
		glm::vec2 Size = { 0.5f, 0.5f };
		float Density = 1.0f;
		float Friction = 0.5f;
		float Restitution = 0.0f;
		float RestitutionThreshold = 0.5f;
		void* RuntimeFixture = nullptr;

		BoxCollider2DComponent() = default;
		BoxCollider2DComponent(const BoxCollider2DComponent&) = default;
	};

	struct CircleCollider2DComponent
	{
		glm::vec2 Offset = { 0.0f, 0.0f };
		float Radius = 0.5f;
		float Density = 1.0f;
		float Friction = 0.5f;
		float Restitution = 0.0f;
		float RestitutionThreshold = 0.5f;
		void* RuntimeFixture = nullptr;

		CircleCollider2DComponent() = default;
		CircleCollider2DComponent(const CircleCollider2DComponent&) = default;
	};

	struct RenderFeatureBridgeComponent
	{
		bool EnableShadows = false;
		bool EnableBloom = false;
		bool EnableSkybox = false;
		bool EnableWater = false;
		bool EnableFog = false;
		bool EnableTerrain = false;
		bool EnableParticles = false;
		bool EnableEnvironment = false;
		std::string ExternalProfile = "None";

		RenderFeatureBridgeComponent() = default;
		RenderFeatureBridgeComponent(const RenderFeatureBridgeComponent&) = default;
	};

	struct TextComponent
	{
		std::string TextString;
		Ref<Font> FontAsset = Font::GetDefault();
		glm::vec4 Color{ 1.0f };
		float Kerning = 0.0f;
		float LineSpacing = 0.0f;
	};

	template<typename... Component>
	struct ComponentGroup
	{
	};

	using AllComponents =
		ComponentGroup<TransformComponent, SpriteRendererComponent, CircleRendererComponent,
			MeshRendererComponent, CameraComponent, DirectionalLightComponent, PointLightComponent,
			SkyboxComponent, WaterComponent, TerrainComponent, ParticleEmitterComponent,
			FogComponent, PostProcessVolumeComponent, EnvironmentProbeComponent,
			ScriptComponent, NativeScriptComponent, Rigidbody2DComponent,
			BoxCollider2DComponent, CircleCollider2DComponent, RenderFeatureBridgeComponent, TextComponent>;
}
