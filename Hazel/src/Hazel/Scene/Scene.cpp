#include "hzpch.h"
#include "Scene.h"

#include "Entity.h"
#include "Components.h"
#include "ScriptableEntity.h"
#include "Hazel/Physics/Physics2D.h"
#include "Hazel/Renderer/Mesh.h"
#include "Hazel/Renderer/ParticleRenderer.h"
#include "Hazel/Renderer/PostProcessRenderer.h"
#include "Hazel/Renderer/Renderer2D.h"
#include "Hazel/Renderer/Renderer3D.h"
#include "Hazel/Renderer/Scene3DRenderDriver.h"
#include "Hazel/Renderer/ShadowRenderer.h"
#include "Hazel/Renderer/SkyboxRenderer.h"
#include "Hazel/Renderer/TerrainRenderer.h"
#include "Hazel/Renderer/WaterRenderer.h"
#include "Hazel/Project/Project.h"
#include "Hazel/Scripting/ScriptEngine.h"

#include <glm/glm.hpp>
#include <limits>
#include <stb_image.h>

#include "box2d/b2_body.h"
#include "box2d/b2_circle_shape.h"
#include "box2d/b2_fixture.h"
#include "box2d/b2_polygon_shape.h"
#include "box2d/b2_world.h"

namespace Hazel {
	namespace
	{
		struct TerrainHeightmapCacheEntry
		{
			int Width = 0;
			int Height = 0;
			int Channels = 0;
			std::vector<uint8_t> Pixels;
		};

		std::unordered_map<std::string, std::shared_ptr<TerrainHeightmapCacheEntry>> s_TerrainHeightmapCache;

		std::filesystem::path ResolveProjectAssetPath(const std::filesystem::path& path)
		{
			if (path.empty())
				return {};
			if (path.is_absolute())
				return path;
			if (Project::HasActive())
				return Project::GetAssetFileSystemPath(path);
			return path;
		}

		std::shared_ptr<TerrainHeightmapCacheEntry> LoadTerrainHeightmap(const std::string& assetPath)
		{
			if (assetPath.empty())
				return {};

			const auto absolutePath = ResolveProjectAssetPath(assetPath).lexically_normal();
			const std::string cacheKey = absolutePath.string();
			if (cacheKey.empty())
				return {};

			if (auto found = s_TerrainHeightmapCache.find(cacheKey); found != s_TerrainHeightmapCache.end())
				return found->second;

			if (!std::filesystem::exists(absolutePath))
			{
				s_TerrainHeightmapCache[cacheKey] = nullptr;
				return {};
			}

			int width = 0;
			int height = 0;
			int channels = 0;
			unsigned char* imageData = stbi_load(absolutePath.string().c_str(), &width, &height, &channels, 0);
			if (!imageData || width <= 0 || height <= 0 || channels <= 0)
			{
				if (imageData)
					stbi_image_free(imageData);
				s_TerrainHeightmapCache[cacheKey] = nullptr;
				return {};
			}

			auto entry = std::make_shared<TerrainHeightmapCacheEntry>();
			entry->Width = width;
			entry->Height = height;
			entry->Channels = channels;
			entry->Pixels.assign(imageData, imageData + static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(channels));
			stbi_image_free(imageData);

			s_TerrainHeightmapCache[cacheKey] = entry;
			return entry;
		}

		float SampleHeightmapChannel(const TerrainHeightmapCacheEntry& heightmap, int x, int y)
		{
			x = glm::clamp(x, 0, heightmap.Width - 1);
			y = glm::clamp(y, 0, heightmap.Height - 1);
			const size_t pixelIndex = (static_cast<size_t>(y) * static_cast<size_t>(heightmap.Width) + static_cast<size_t>(x)) * static_cast<size_t>(heightmap.Channels);
			if (heightmap.Channels >= 3)
			{
				return (static_cast<float>(heightmap.Pixels[pixelIndex + 0])
					+ static_cast<float>(heightmap.Pixels[pixelIndex + 1])
					+ static_cast<float>(heightmap.Pixels[pixelIndex + 2])) / (3.0f * 255.0f);
			}

			return static_cast<float>(heightmap.Pixels[pixelIndex]) / 255.0f;
		}

		float SampleHeightmapBilinear(const TerrainHeightmapCacheEntry& heightmap, float u, float v)
		{
			u = glm::clamp(u, 0.0f, 1.0f);
			v = glm::clamp(v, 0.0f, 1.0f);

			const float x = u * static_cast<float>(heightmap.Width - 1);
			const float y = v * static_cast<float>(heightmap.Height - 1);
			const int x0 = static_cast<int>(glm::floor(x));
			const int y0 = static_cast<int>(glm::floor(y));
			const int x1 = glm::min(x0 + 1, heightmap.Width - 1);
			const int y1 = glm::min(y0 + 1, heightmap.Height - 1);
			const float tx = x - static_cast<float>(x0);
			const float ty = y - static_cast<float>(y0);

			const float h00 = SampleHeightmapChannel(heightmap, x0, y0);
			const float h10 = SampleHeightmapChannel(heightmap, x1, y0);
			const float h01 = SampleHeightmapChannel(heightmap, x0, y1);
			const float h11 = SampleHeightmapChannel(heightmap, x1, y1);
			const float hx0 = glm::mix(h00, h10, tx);
			const float hx1 = glm::mix(h01, h11, tx);
			return glm::mix(hx0, hx1, ty);
		}

		bool SampleTerrainComponentSurface(const TransformComponent& transform, const TerrainComponent& terrain, float worldX, float worldZ, float& outHeight, glm::vec3& outNormal)
		{
			const glm::mat4 terrainTransform = transform.GetTransform()
				* glm::scale(glm::mat4(1.0f), glm::vec3(terrain.WorldSize.x, 1.0f, terrain.WorldSize.y));
			const glm::mat4 inverseTransform = glm::inverse(terrainTransform);
			const glm::vec4 localPoint = inverseTransform * glm::vec4(worldX, transform.Translation.y, worldZ, 1.0f);
			const float u = localPoint.x + 0.5f;
			const float v = localPoint.z + 0.5f;
			if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f)
				return false;

			const auto sampleLocalHeight = [&](float sampleU, float sampleV)
			{
				float localHeight = 0.0f;
				if (!terrain.HeightmapAsset.empty())
				{
					if (auto heightmap = LoadTerrainHeightmap(terrain.HeightmapAsset))
					{
						const float sampledHeight = SampleHeightmapBilinear(*heightmap, sampleU, sampleV);
						localHeight = glm::mix(terrain.HeightRange.x, terrain.HeightRange.y, sampledHeight);
					}
				}

				return localHeight;
			};

			float localHeight = sampleLocalHeight(u, v);
			outHeight = glm::vec3(terrainTransform * glm::vec4(localPoint.x, localHeight, localPoint.z, 1.0f)).y;

			glm::vec3 upVector = glm::normalize(glm::vec3(terrainTransform * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)));
			if (glm::length(upVector) <= 0.000001f)
				upVector = glm::vec3(0.0f, 1.0f, 0.0f);

			if (terrain.HeightmapAsset.empty())
			{
				outNormal = upVector;
				return true;
			}

			auto heightmap = LoadTerrainHeightmap(terrain.HeightmapAsset);
			if (!heightmap)
			{
				outNormal = upVector;
				return true;
			}

			const float uStep = 1.0f / glm::max(static_cast<float>(heightmap->Width - 1), 1.0f);
			const float vStep = 1.0f / glm::max(static_cast<float>(heightmap->Height - 1), 1.0f);
			const float leftU = glm::clamp(u - uStep, 0.0f, 1.0f);
			const float rightU = glm::clamp(u + uStep, 0.0f, 1.0f);
			const float downV = glm::clamp(v - vStep, 0.0f, 1.0f);
			const float upV = glm::clamp(v + vStep, 0.0f, 1.0f);

			const glm::vec3 localLeft(leftU - 0.5f, sampleLocalHeight(leftU, v), localPoint.z);
			const glm::vec3 localRight(rightU - 0.5f, sampleLocalHeight(rightU, v), localPoint.z);
			const glm::vec3 localDown(localPoint.x, sampleLocalHeight(u, downV), downV - 0.5f);
			const glm::vec3 localUp(localPoint.x, sampleLocalHeight(u, upV), upV - 0.5f);

			const glm::vec3 worldLeft = glm::vec3(terrainTransform * glm::vec4(localLeft, 1.0f));
			const glm::vec3 worldRight = glm::vec3(terrainTransform * glm::vec4(localRight, 1.0f));
			const glm::vec3 worldDown = glm::vec3(terrainTransform * glm::vec4(localDown, 1.0f));
			const glm::vec3 worldUp = glm::vec3(terrainTransform * glm::vec4(localUp, 1.0f));

			const glm::vec3 tangentU = worldRight - worldLeft;
			const glm::vec3 tangentV = worldUp - worldDown;
			glm::vec3 sampledNormal = glm::cross(tangentV, tangentU);
			if (glm::length(sampledNormal) <= 0.000001f)
				sampledNormal = upVector;
			else
				sampledNormal = glm::normalize(sampledNormal);

			outNormal = sampledNormal;
			return true;
		}

		bool SampleTerrainComponentHeight(const TransformComponent& transform, const TerrainComponent& terrain, float worldX, float worldZ, float& outHeight)
		{
			glm::vec3 unusedNormal(0.0f, 1.0f, 0.0f);
			return SampleTerrainComponentSurface(transform, terrain, worldX, worldZ, outHeight, unusedNormal);
		}

		template<typename... Component>
		static void CopyComponent(entt::registry& dst, entt::registry& src, const std::unordered_map<UUID, entt::entity>& enttMap)
		{
			([&]()
			{
				auto view = src.view<Component>();
				for (auto srcEntity : view)
				{
					entt::entity dstEntity = enttMap.at(src.get<IDComponent>(srcEntity).ID);
					auto& srcComponent = src.get<Component>(srcEntity);
					dst.emplace_or_replace<Component>(dstEntity, srcComponent);
				}
			}(), ...);
		}

		template<typename... Component>
		static void CopyComponent(ComponentGroup<Component...>, entt::registry& dst, entt::registry& src, const std::unordered_map<UUID, entt::entity>& enttMap)
		{
			CopyComponent<Component...>(dst, src, enttMap);
		}

		template<typename... Component>
		static void CopyComponentIfExists(Entity dst, Entity src)
		{
			([&]()
			{
				if (src.HasComponent<Component>())
					dst.AddOrReplaceComponent<Component>(src.GetComponent<Component>());
			}(), ...);
		}

		template<typename... Component>
		static void CopyComponentIfExists(ComponentGroup<Component...>, Entity dst, Entity src)
		{
			CopyComponentIfExists<Component...>(dst, src);
		}

		void RenderSceneSprites(entt::registry& registry)
		{
			auto group = registry.group<TransformComponent>(entt::get<SpriteRendererComponent>);
			for (auto entity : group)
			{
				auto [transform, sprite] = group.get<TransformComponent, SpriteRendererComponent>(entity);
				Renderer2D::DrawSprite(transform.GetTransform(), sprite, (int)entity);
			}

			auto circleView = registry.view<TransformComponent, CircleRendererComponent>();
			for (auto entity : circleView)
			{
				auto [transform, circle] = circleView.get<TransformComponent, CircleRendererComponent>(entity);
				Renderer2D::DrawCircle(transform.GetTransform(), circle.Color, circle.Thickness, circle.Fade, (int)entity);
			}

			auto textView = registry.view<TransformComponent, TextComponent>();
			for (auto entity : textView)
			{
				auto [transform, text] = textView.get<TransformComponent, TextComponent>(entity);
				Renderer2D::DrawString(text.TextString, transform.GetTransform(), text, (int)entity);
			}
		}

		struct SceneRenderCameraState
		{
			glm::mat4 Projection = glm::mat4(1.0f);
			glm::mat4 View = glm::mat4(1.0f);
			glm::mat4 ViewProjection = glm::mat4(1.0f);
			glm::vec3 Position = glm::vec3(0.0f);
			float NearClip = 0.1f;
			float FarClip = 1000.0f;
		};

		struct SceneRenderPassOptions
		{
			bool IncludeWater = false;
			bool IncludeOverlays = false;
		};

		SceneRenderCameraState BuildEditorCameraState(const EditorCamera& camera)
		{
			SceneRenderCameraState state;
			state.Projection = camera.GetProjection();
			state.View = camera.GetViewMatrix();
			state.ViewProjection = camera.GetViewProjection();
			state.Position = camera.GetPosition();
			state.NearClip = camera.GetNearClip();
			state.FarClip = camera.GetFarClip();
			return state;
		}

		SceneRenderCameraState BuildRuntimeCameraState(const Camera& camera, const glm::mat4& transform)
		{
			SceneRenderCameraState state;
			state.Projection = camera.GetProjection();
			state.View = glm::inverse(transform);
			state.ViewProjection = state.Projection * state.View;
			state.Position = glm::vec3(transform[3]);
			if (const auto* sceneCamera = dynamic_cast<const SceneCamera*>(&camera))
			{
				if (sceneCamera->GetProjectionType() == SceneCamera::ProjectionType::Perspective)
				{
					state.NearClip = sceneCamera->GetPerspectiveNearClip();
					state.FarClip = sceneCamera->GetPerspectiveFarClip();
				}
				else
				{
					state.NearClip = glm::max(0.01f, sceneCamera->GetOrthographicNearClip());
					state.FarClip = glm::max(state.NearClip + 0.01f, sceneCamera->GetOrthographicFarClip());
				}
			}
			return state;
		}

		SceneRenderCameraState ReflectCameraState(const SceneRenderCameraState& source, float waterHeight)
		{
			const glm::mat4 reflectionMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.0f * waterHeight, 0.0f))
				* glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, 1.0f));

			SceneRenderCameraState reflected = source;
			reflected.View = source.View * reflectionMatrix;
			reflected.ViewProjection = reflected.Projection * reflected.View;
			reflected.Position = glm::vec3(reflectionMatrix * glm::vec4(source.Position, 1.0f));
			return reflected;
		}

		void ConfigureRendererLighting(const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult)
		{
			if (!frameData.DirectionalLights.empty())
			{
				const auto& light = frameData.DirectionalLights.front();
				DirectionalLightRenderData renderLight;
				renderLight.Direction = light.Direction;
				renderLight.Color = light.Color;
				renderLight.Intensity = light.Intensity;
				renderLight.ShadowStrength = shadowResult.ShadowStrength;
				renderLight.LightSpaceMatrix = shadowResult.LightSpaceMatrix;
				renderLight.ShadowBias = shadowResult.ShadowBias;
				renderLight.ShadowNormalBias = shadowResult.ShadowNormalBias;
				renderLight.ShadowSoftness = shadowResult.ShadowSoftness;
				renderLight.ShadowPCFSamples = shadowResult.ShadowPCFSamples;
				renderLight.ShadowMapRendererID = shadowResult.DepthTextureRendererID;
				renderLight.ShadowMapResolution = shadowResult.DepthMapResolution;
				Renderer3D::SetDirectionalLight(&renderLight);
			}
			else
			{
				Renderer3D::SetDirectionalLight(nullptr);
			}

			std::vector<PointLightRenderData> pointLights;
			pointLights.reserve(frameData.PointLights.size());
			for (const auto& light : frameData.PointLights)
			{
				PointLightRenderData renderLight;
				renderLight.Position = light.Position;
				renderLight.Color = light.Color;
				renderLight.Intensity = light.Intensity;
				renderLight.Range = light.Range;
				pointLights.push_back(renderLight);
			}
			Renderer3D::SetPointLights(pointLights);
		}

		void RenderScenePass(entt::registry& registry, const Scene3DFrameData& frameData, const SceneRenderCameraState& cameraState, const ShadowRenderResult& shadowResult, float renderTime, const SceneRenderPassOptions& options)
		{
			if (frameData.Skybox.has_value())
			{
				SkyboxRenderer::BeginScene(cameraState.Projection, cameraState.View);
				SkyboxRenderData skyboxData;
				skyboxData.Exposure = frameData.Skybox->Exposure;
				skyboxData.Rotation = frameData.Skybox->Rotation;
				skyboxData.DayNightBlend = frameData.Skybox->DayNightBlend;
				skyboxData.ZenithColor = frameData.Skybox->ZenithColor;
				skyboxData.HorizonColor = frameData.Skybox->HorizonColor;
				skyboxData.GroundColor = frameData.Skybox->GroundColor;
				skyboxData.FogColor = frameData.Skybox->FogColor;
				SkyboxRenderer::Submit(skyboxData);
				SkyboxRenderer::EndScene();
			}

			Renderer3D::BeginScene(cameraState.ViewProjection, cameraState.Position);
			if (frameData.Fog.has_value() && frameData.Fog->Enabled)
				Renderer3D::SetFog(frameData.Fog->Color, frameData.Fog->Density, frameData.Fog->Gradient);
			else
				Renderer3D::SetFog(glm::vec4(0.0f), 0.0f, 1.0f);

			ConfigureRendererLighting(frameData, shadowResult);

			for (const auto& mesh : frameData.Meshes)
			{
				auto resolvedMesh = MeshLibrary::GetOrLoad(mesh.MeshAsset);
				auto material = MeshMaterialLibrary::Load(mesh.MaterialAsset);
				if (!mesh.AlbedoTextureAsset.empty())
				{
					material.TextureAsset = mesh.AlbedoTextureAsset;
					material.AlbedoTexture = Texture2D::Create(Project::GetAssetFileSystemPath(mesh.AlbedoTextureAsset).string());
					material.UseTexture = material.AlbedoTexture != nullptr;
				}
				if (!mesh.NormalTextureAsset.empty())
				{
					material.NormalAsset = mesh.NormalTextureAsset;
					material.NormalTexture = Texture2D::Create(Project::GetAssetFileSystemPath(mesh.NormalTextureAsset).string());
					material.UseNormalMap = material.NormalTexture != nullptr;
				}
				if (!mesh.SpecularTextureAsset.empty())
				{
					material.SpecularAsset = mesh.SpecularTextureAsset;
					material.SpecularTexture = Texture2D::Create(Project::GetAssetFileSystemPath(mesh.SpecularTextureAsset).string());
					material.UseSpecularMap = material.SpecularTexture != nullptr;
				}
				if (!mesh.EnvironmentMapAsset.empty())
				{
					material.EnvironmentAsset = mesh.EnvironmentMapAsset;
				}
				material.ShineDamper = mesh.ShineDamper;
				material.Reflectivity = mesh.Reflectivity;
				material.EnvironmentStrength = mesh.EnvironmentStrength;
				material.UseNormalMap = material.UseNormalMap || mesh.UseNormalMap;
				material.UseSpecularMap = material.UseSpecularMap || mesh.UseSpecularMap;
				material.UseEnvironmentMap = material.UseEnvironmentMap || mesh.UseEnvironmentMap;
				material.Transparent = mesh.Transparent;
				material.FakeLighting = mesh.FakeLighting;
				if (!material.UseTexture)
					material.AlbedoColor = Scene3DRenderDriver::ComputeMeshPreviewTint(mesh, frameData);

				if (resolvedMesh && resolvedMesh->IsValid())
					Renderer3D::SubmitMesh(resolvedMesh, material, mesh.Transform);
				else
					Renderer2D::DrawQuad(mesh.Transform * glm::scale(glm::mat4(1.0f), glm::vec3(1.25f)), Scene3DRenderDriver::ComputeMeshPreviewTint(mesh, frameData), static_cast<int>(mesh.EntityID));
			}

			Renderer3D::EndScene();

			TerrainRenderer::Render(cameraState.ViewProjection, cameraState.Position, frameData, shadowResult);

			if (options.IncludeWater)
				WaterRenderer::Render(cameraState.ViewProjection, cameraState.Position, cameraState.NearClip, cameraState.FarClip, frameData, renderTime);

			if (!options.IncludeOverlays)
				return;

			const auto postProcess = PostProcessRenderer::BuildResult(frameData);
			ParticleRenderer::Render(cameraState.Projection, cameraState.View, frameData, renderTime);

			Renderer2D::BeginScene(Camera(cameraState.Projection), glm::inverse(cameraState.View));
			for (const auto& environmentProbe : frameData.EnvironmentProbes)
			{
				const float size = environmentProbe.Infinite ? 1.8f : glm::clamp(environmentProbe.Radius * 0.08f, 0.4f, 2.4f);
				glm::mat4 transform = glm::translate(glm::mat4(1.0f), environmentProbe.Position)
					* glm::scale(glm::mat4(1.0f), glm::vec3(size));
				Renderer2D::DrawQuad(transform, glm::vec4(0.58f, 0.82f, 0.96f, 0.24f), static_cast<int>(environmentProbe.EntityID));
			}
			if (postProcess.BloomIntensity > 0.0f)
			{
				Renderer2D::DrawQuad(
					glm::scale(glm::mat4(1.0f), glm::vec3(420.0f)),
					postProcess.BrightColor,
					-1002);
				Renderer2D::DrawQuad(
					glm::scale(glm::mat4(1.0f), glm::vec3(460.0f)),
					postProcess.BlurColor,
					-1001);
				Renderer2D::DrawQuad(
					glm::scale(glm::mat4(1.0f), glm::vec3(500.0f)),
					postProcess.OverlayColor,
					-1000);
			}
			RenderSceneSprites(registry);
			Renderer2D::EndScene();
		}
	}

	Scene::Scene()
	{
	}

	Scene::~Scene()
	{
		delete m_PhysicsWorld;
	}

	Ref<Scene> Scene::Copy(Ref<Scene> other)
	{
		Ref<Scene> newScene = CreateRef<Scene>();
		newScene->m_ViewportWidth = other->m_ViewportWidth;
		newScene->m_ViewportHeight = other->m_ViewportHeight;

		auto& srcSceneRegistry = other->m_Registry;
		auto& dstSceneRegistry = newScene->m_Registry;
		std::unordered_map<UUID, entt::entity> enttMap;

		auto idView = srcSceneRegistry.view<IDComponent>();
		for (auto e : idView)
		{
			UUID uuid = srcSceneRegistry.get<IDComponent>(e).ID;
			const auto& name = srcSceneRegistry.get<TagComponent>(e).Tag;
			Entity newEntity = newScene->CreateEntityWithUUID(uuid, name);
			enttMap[uuid] = (entt::entity)newEntity;
		}

		CopyComponent(AllComponents{}, dstSceneRegistry, srcSceneRegistry, enttMap);
		return newScene;
	}

	Entity Scene::CreateEntity(const std::string& name)
	{
		return CreateEntityWithUUID(UUID(), name);
	}

	Entity Scene::CreateEntityWithUUID(UUID uuid, const std::string& name)
	{
		Entity entity = { m_Registry.create(), this };
		entity.AddComponent<IDComponent>(uuid);
		entity.AddComponent<TransformComponent>();
		auto& tag = entity.AddComponent<TagComponent>();
		tag.Tag = name.empty() ? "Entity" : name;
		m_EntityMap[uuid] = entity;
		return entity;
	}

	void Scene::DestroyEntity(Entity entity)
	{
		m_EntityMap.erase(entity.GetUUID());
		m_Registry.destroy(entity);
	}

	Entity Scene::DuplicateEntity(Entity entity)
	{
		std::string name = entity.GetName();
		Entity newEntity = CreateEntity(name);
		CopyComponentIfExists(AllComponents{}, newEntity, entity);
		return newEntity;
	}

	void Scene::OnRuntimeStart()
	{
		m_IsRunning = true;
		OnPhysics2DStart();
		const bool scriptingAvailable = ScriptEngine::IsInitialized();
		if (scriptingAvailable)
			ScriptEngine::OnRuntimeStart(this);

		if (scriptingAvailable)
		{
			auto view = m_Registry.view<ScriptComponent>();
			for (auto e : view)
				ScriptEngine::OnCreateEntity(Entity{ e, this });
		}
	}

	void Scene::OnRuntimeStop()
	{
		m_IsRunning = false;
		OnPhysics2DStop();
		if (ScriptEngine::IsInitialized())
			ScriptEngine::OnRuntimeStop();
	}

	void Scene::OnSimulationStart()
	{
		OnPhysics2DStart();
	}

	void Scene::OnSimulationStop()
	{
		OnPhysics2DStop();
	}

	void Scene::OnUpdateRuntime(Timestep ts)
	{
		AdvanceRenderClock(ts);

		if (!m_IsPaused || m_StepFrames-- > 0)
		{
			if (ScriptEngine::IsInitialized())
			{
				auto scriptView = m_Registry.view<ScriptComponent>();
				for (auto e : scriptView)
					ScriptEngine::OnUpdateEntity(Entity{ e, this }, ts);
			}

			m_Registry.view<NativeScriptComponent>().each([=](auto entity, auto& nsc)
			{
				if (!nsc.Instance)
				{
					nsc.Instance = nsc.InstantiateScript();
					nsc.Instance->m_Entity = Entity{ entity, this };
					nsc.Instance->OnCreate();
				}

				nsc.Instance->OnUpdate(ts);
			});

			if (m_PhysicsWorld)
			{
				const int32_t velocityIterations = 6;
				const int32_t positionIterations = 2;
				m_PhysicsWorld->Step(ts, velocityIterations, positionIterations);

				auto view = m_Registry.view<Rigidbody2DComponent>();
				for (auto e : view)
				{
					Entity entity = { e, this };
					auto& transform = entity.GetComponent<TransformComponent>();
					auto& rb2d = entity.GetComponent<Rigidbody2DComponent>();

					b2Body* body = (b2Body*)rb2d.RuntimeBody;
					if (!body)
						continue;

					const auto& position = body->GetPosition();
					transform.Translation.x = position.x;
					transform.Translation.y = position.y;
					transform.Rotation.z = body->GetAngle();
				}
			}
		}

		Camera* mainCamera = nullptr;
		glm::mat4 cameraTransform = glm::mat4(1.0f);

		if (TryGetPrimaryCamera(mainCamera, cameraTransform))
			RenderSceneRuntime(*mainCamera, cameraTransform);
	}

	void Scene::OnUpdateSimulation(Timestep ts, EditorCamera& camera)
	{
		if ((!m_IsPaused || m_StepFrames-- > 0) && m_PhysicsWorld)
		{
			const int32_t velocityIterations = 6;
			const int32_t positionIterations = 2;
			m_PhysicsWorld->Step(ts, velocityIterations, positionIterations);

			auto view = m_Registry.view<Rigidbody2DComponent>();
			for (auto e : view)
			{
				Entity entity = { e, this };
				auto& transform = entity.GetComponent<TransformComponent>();
				auto& rb2d = entity.GetComponent<Rigidbody2DComponent>();

				b2Body* body = (b2Body*)rb2d.RuntimeBody;
				if (!body)
					continue;

				const auto& position = body->GetPosition();
				transform.Translation.x = position.x;
				transform.Translation.y = position.y;
				transform.Rotation.z = body->GetAngle();
			}
		}

		RenderScene(camera);
	}

	void Scene::OnUpdateEditor(Timestep ts, EditorCamera& camera)
	{
		AdvanceRenderClock(ts);
		RenderScene(camera);
	}

	void Scene::OnRenderRuntimePreview()
	{
		Camera* mainCamera = nullptr;
		glm::mat4 cameraTransform = glm::mat4(1.0f);

		if (TryGetPrimaryCamera(mainCamera, cameraTransform))
		{
			AdvanceRenderClock(1.0f / 60.0f);
			RenderSceneRuntime(*mainCamera, cameraTransform);
		}
	}

	void Scene::OnViewportResize(uint32_t width, uint32_t height)
	{
		if (m_ViewportWidth == width && m_ViewportHeight == height)
			return;

		m_ViewportWidth = width;
		m_ViewportHeight = height;

		auto view = m_Registry.view<CameraComponent>();
		for (auto entity : view)
		{
			auto& cameraComponent = view.get<CameraComponent>(entity);
			if (!cameraComponent.FixedAspectRatio)
				cameraComponent.Camera.SetViewportSize(width, height);
		}
	}

	Entity Scene::FindEntityByName(std::string_view name)
	{
		auto view = m_Registry.view<TagComponent>();
		for (auto entity : view)
		{
			const TagComponent& tc = view.get<TagComponent>(entity);
			if (tc.Tag == name)
				return Entity{ entity, this };
		}

		return {};
	}

	Entity Scene::GetEntityByUUID(UUID uuid)
	{
		auto it = m_EntityMap.find(uuid);
		if (it == m_EntityMap.end())
			return {};

		return Entity(it->second, this);
	}

	Entity Scene::GetPrimaryCameraEntity()
	{
		auto view = m_Registry.view<CameraComponent>();
		for (auto entity : view)
		{
			const auto& camera = view.get<CameraComponent>(entity);
			if (camera.Primary)
				return Entity{ entity, this };
		}
		return {};
	}

	bool Scene::TryGetPrimaryCamera(Camera*& camera, glm::mat4& cameraTransform)
	{
		camera = nullptr;
		cameraTransform = glm::mat4(1.0f);

		auto primaryView = m_Registry.view<TransformComponent, CameraComponent>();
		for (auto entity : primaryView)
		{
			auto [transform, cameraComponent] = primaryView.get<TransformComponent, CameraComponent>(entity);
			if (!cameraComponent.Primary)
				continue;

			camera = &cameraComponent.Camera;
			cameraTransform = transform.GetTransform();
			return true;
		}

		for (auto entity : primaryView)
		{
			auto [transform, cameraComponent] = primaryView.get<TransformComponent, CameraComponent>(entity);
			camera = &cameraComponent.Camera;
			cameraTransform = transform.GetTransform();
			return true;
		}

		return false;
	}

	bool Scene::SampleTerrainHeight(float worldX, float worldZ, float& outHeight) const
	{
		glm::vec3 unusedNormal(0.0f, 1.0f, 0.0f);
		return SampleTerrainSurface(worldX, worldZ, outHeight, unusedNormal);
	}

	bool Scene::SampleTerrainSurface(float worldX, float worldZ, float& outHeight, glm::vec3& outNormal) const
	{
		bool found = false;
		float bestHeight = -std::numeric_limits<float>::infinity();
		glm::vec3 bestNormal(0.0f, 1.0f, 0.0f);
		auto terrainView = m_Registry.view<const TransformComponent, const TerrainComponent>();
		for (auto entityHandle : terrainView)
		{
			const auto& transform = terrainView.get<const TransformComponent>(entityHandle);
			const auto& terrain = terrainView.get<const TerrainComponent>(entityHandle);
			float terrainHeight = 0.0f;
			glm::vec3 terrainNormal(0.0f, 1.0f, 0.0f);
			if (!SampleTerrainComponentSurface(transform, terrain, worldX, worldZ, terrainHeight, terrainNormal))
				continue;

			if (!found || terrainHeight > bestHeight)
			{
				bestHeight = terrainHeight;
				bestNormal = terrainNormal;
				found = true;
			}
		}

		if (!found)
			return false;

		outHeight = bestHeight;
		outNormal = bestNormal;
		return true;
	}

	bool Scene::RaycastTerrain(const glm::vec3& origin, const glm::vec3& direction, glm::vec3& outPoint, float maxDistance, int maxSteps) const
	{
		const glm::vec3 normalizedDirection = glm::length(direction) > 0.000001f ? glm::normalize(direction) : glm::vec3(0.0f, -1.0f, 0.0f);
		const int stepCount = glm::max(maxSteps, 8);
		const float rayLength = glm::max(maxDistance, 1.0f);
		const float stepSize = rayLength / static_cast<float>(stepCount);

		auto samplePoint = [&](float distance)
		{
			return origin + normalizedDirection * distance;
		};
		auto signedDistanceToTerrain = [&](const glm::vec3& point, float& signedDistance)
		{
			float terrainHeight = 0.0f;
			if (!SampleTerrainHeight(point.x, point.z, terrainHeight))
				return false;
			signedDistance = point.y - terrainHeight;
			return true;
		};

		float previousDistance = 0.0f;
		glm::vec3 previousPoint = origin;
		float previousSignedDistance = 0.0f;
		bool previousValid = signedDistanceToTerrain(previousPoint, previousSignedDistance);
		if (previousValid && previousSignedDistance <= 0.0f)
		{
			outPoint = previousPoint;
			outPoint.y -= previousSignedDistance;
			return true;
		}

		for (int stepIndex = 1; stepIndex <= stepCount; stepIndex++)
		{
			const float currentDistance = stepSize * static_cast<float>(stepIndex);
			const glm::vec3 currentPoint = samplePoint(currentDistance);
			float currentSignedDistance = 0.0f;
			const bool currentValid = signedDistanceToTerrain(currentPoint, currentSignedDistance);
			if (!currentValid)
				continue;

			if (currentSignedDistance <= 0.0f)
			{
				float low = previousValid ? previousDistance : currentDistance - stepSize;
				float high = currentDistance;
				for (int iteration = 0; iteration < 16; iteration++)
				{
					const float mid = (low + high) * 0.5f;
					const glm::vec3 midPoint = samplePoint(mid);
					float midSignedDistance = 0.0f;
					if (!signedDistanceToTerrain(midPoint, midSignedDistance))
					{
						low = mid;
						continue;
					}

					if (midSignedDistance > 0.0f)
						low = mid;
					else
						high = mid;
				}

				outPoint = samplePoint(high);
				float snappedHeight = 0.0f;
				if (SampleTerrainHeight(outPoint.x, outPoint.z, snappedHeight))
					outPoint.y = snappedHeight;
				return true;
			}

			previousDistance = currentDistance;
			previousPoint = currentPoint;
			previousSignedDistance = currentSignedDistance;
			previousValid = true;
		}

		return false;
	}

	void Scene::Step(int frames)
	{
		m_StepFrames = frames;
	}

	void Scene::OnPhysics2DStart()
	{
		m_PhysicsWorld = new b2World({ 0.0f, -9.8f });

		auto view = m_Registry.view<Rigidbody2DComponent>();
		for (auto e : view)
		{
			Entity entity = { e, this };
			auto& transform = entity.GetComponent<TransformComponent>();
			auto& rb2d = entity.GetComponent<Rigidbody2DComponent>();

			b2BodyDef bodyDef;
			bodyDef.type = Utils::Rigidbody2DTypeToBox2DBody(rb2d.Type);
			bodyDef.position.Set(transform.Translation.x, transform.Translation.y);
			bodyDef.angle = transform.Rotation.z;
			bodyDef.fixedRotation = rb2d.FixedRotation;

			b2Body* body = m_PhysicsWorld->CreateBody(&bodyDef);
			rb2d.RuntimeBody = body;

			if (entity.HasComponent<BoxCollider2DComponent>())
			{
				auto& bc2d = entity.GetComponent<BoxCollider2DComponent>();

				b2PolygonShape boxShape;
				boxShape.SetAsBox(bc2d.Size.x * transform.Scale.x, bc2d.Size.y * transform.Scale.y,
					b2Vec2(bc2d.Offset.x, bc2d.Offset.y), 0.0f);

				b2FixtureDef fixtureDef;
				fixtureDef.shape = &boxShape;
				fixtureDef.density = bc2d.Density;
				fixtureDef.friction = bc2d.Friction;
				fixtureDef.restitution = bc2d.Restitution;
				fixtureDef.restitutionThreshold = bc2d.RestitutionThreshold;
				bc2d.RuntimeFixture = body->CreateFixture(&fixtureDef);
			}

			if (entity.HasComponent<CircleCollider2DComponent>())
			{
				auto& cc2d = entity.GetComponent<CircleCollider2DComponent>();

				b2CircleShape circleShape;
				circleShape.m_p.Set(cc2d.Offset.x, cc2d.Offset.y);
				circleShape.m_radius = cc2d.Radius * transform.Scale.x;

				b2FixtureDef fixtureDef;
				fixtureDef.shape = &circleShape;
				fixtureDef.density = cc2d.Density;
				fixtureDef.friction = cc2d.Friction;
				fixtureDef.restitution = cc2d.Restitution;
				fixtureDef.restitutionThreshold = cc2d.RestitutionThreshold;
				cc2d.RuntimeFixture = body->CreateFixture(&fixtureDef);
			}
		}
	}

	void Scene::OnPhysics2DStop()
	{
		delete m_PhysicsWorld;
		m_PhysicsWorld = nullptr;
	}

	float Scene::AdvanceRenderClock(float deltaTime)
	{
		m_RenderClock += glm::max(deltaTime, 0.0f);
		return m_RenderClock;
	}

	void Scene::RenderScene(EditorCamera& camera)
	{
		const auto frameData = Scene3DRenderDriver::CollectFrameData(shared_from_this());
		const SceneRenderCameraState cameraState = BuildEditorCameraState(camera);
		const float renderTime = m_RenderClock;
		const auto waterTargets = WaterRenderer::BuildRenderTargets(frameData, m_ViewportWidth, m_ViewportHeight);

		if (waterTargets.Active)
		{
			const SceneRenderCameraState reflectionCamera = ReflectCameraState(cameraState, waterTargets.WaterHeight);
			if (WaterRenderer::BeginReflectionPass(waterTargets))
			{
				const auto reflectionShadow = ShadowRenderer::Render(frameData, reflectionCamera.Projection, reflectionCamera.View);
				Renderer3D::SetClipPlane(waterTargets.ReflectionClipPlane);
				TerrainRenderer::SetClipPlane(waterTargets.ReflectionClipPlane);
				RenderScenePass(m_Registry, frameData, reflectionCamera, reflectionShadow, renderTime, { false, false });
				Renderer3D::ClearClipPlane();
				TerrainRenderer::ClearClipPlane();
				WaterRenderer::EndWaterPass();
			}

			if (WaterRenderer::BeginRefractionPass(waterTargets))
			{
				const auto refractionShadow = ShadowRenderer::Render(frameData, cameraState.Projection, cameraState.View);
				Renderer3D::SetClipPlane(waterTargets.RefractionClipPlane);
				TerrainRenderer::SetClipPlane(waterTargets.RefractionClipPlane);
				RenderScenePass(m_Registry, frameData, cameraState, refractionShadow, renderTime, { false, false });
				Renderer3D::ClearClipPlane();
				TerrainRenderer::ClearClipPlane();
				WaterRenderer::EndWaterPass();
			}
		}

		const auto shadowResult = ShadowRenderer::Render(frameData, cameraState.Projection, cameraState.View);
		RenderScenePass(m_Registry, frameData, cameraState, shadowResult, renderTime, { true, true });
	}

	void Scene::RenderSceneRuntime(Camera& camera, const glm::mat4& cameraTransform)
	{
		const auto frameData = Scene3DRenderDriver::CollectFrameData(shared_from_this());
		const SceneRenderCameraState cameraState = BuildRuntimeCameraState(camera, cameraTransform);
		const float renderTime = m_RenderClock;
		const auto waterTargets = WaterRenderer::BuildRenderTargets(frameData, m_ViewportWidth, m_ViewportHeight);

		if (waterTargets.Active)
		{
			const SceneRenderCameraState reflectionCamera = ReflectCameraState(cameraState, waterTargets.WaterHeight);
			if (WaterRenderer::BeginReflectionPass(waterTargets))
			{
				const auto reflectionShadow = ShadowRenderer::Render(frameData, reflectionCamera.Projection, reflectionCamera.View);
				Renderer3D::SetClipPlane(waterTargets.ReflectionClipPlane);
				TerrainRenderer::SetClipPlane(waterTargets.ReflectionClipPlane);
				RenderScenePass(m_Registry, frameData, reflectionCamera, reflectionShadow, renderTime, { false, false });
				Renderer3D::ClearClipPlane();
				TerrainRenderer::ClearClipPlane();
				WaterRenderer::EndWaterPass();
			}

			if (WaterRenderer::BeginRefractionPass(waterTargets))
			{
				const auto refractionShadow = ShadowRenderer::Render(frameData, cameraState.Projection, cameraState.View);
				Renderer3D::SetClipPlane(waterTargets.RefractionClipPlane);
				TerrainRenderer::SetClipPlane(waterTargets.RefractionClipPlane);
				RenderScenePass(m_Registry, frameData, cameraState, refractionShadow, renderTime, { false, false });
				Renderer3D::ClearClipPlane();
				TerrainRenderer::ClearClipPlane();
				WaterRenderer::EndWaterPass();
			}
		}

		const auto shadowResult = ShadowRenderer::Render(frameData, cameraState.Projection, cameraState.View);
		RenderScenePass(m_Registry, frameData, cameraState, shadowResult, renderTime, { true, true });
	}

	template<typename T>
	void Scene::OnComponentAdded(Entity entity, T& component)
	{
		static_assert(sizeof(T) == 0);
	}

	template<>
	void Scene::OnComponentAdded<IDComponent>(Entity entity, IDComponent& component) {}
	template<>
	void Scene::OnComponentAdded<TransformComponent>(Entity entity, TransformComponent& component) {}
	template<>
	void Scene::OnComponentAdded<TagComponent>(Entity entity, TagComponent& component) {}
	template<>
	void Scene::OnComponentAdded<NativeScriptComponent>(Entity entity, NativeScriptComponent& component) {}
	template<>
	void Scene::OnComponentAdded<ScriptComponent>(Entity entity, ScriptComponent& component) {}
	template<>
	void Scene::OnComponentAdded<SpriteRendererComponent>(Entity entity, SpriteRendererComponent& component) {}
	template<>
	void Scene::OnComponentAdded<CircleRendererComponent>(Entity entity, CircleRendererComponent& component) {}
	template<>
	void Scene::OnComponentAdded<MeshRendererComponent>(Entity entity, MeshRendererComponent& component) {}
	template<>
	void Scene::OnComponentAdded<DirectionalLightComponent>(Entity entity, DirectionalLightComponent& component) {}
	template<>
	void Scene::OnComponentAdded<PointLightComponent>(Entity entity, PointLightComponent& component) {}
	template<>
	void Scene::OnComponentAdded<SkyboxComponent>(Entity entity, SkyboxComponent& component) {}
	template<>
	void Scene::OnComponentAdded<WaterComponent>(Entity entity, WaterComponent& component) {}
	template<>
	void Scene::OnComponentAdded<TerrainComponent>(Entity entity, TerrainComponent& component) {}
	template<>
	void Scene::OnComponentAdded<ParticleEmitterComponent>(Entity entity, ParticleEmitterComponent& component) {}
	template<>
	void Scene::OnComponentAdded<FogComponent>(Entity entity, FogComponent& component) {}
	template<>
	void Scene::OnComponentAdded<PostProcessVolumeComponent>(Entity entity, PostProcessVolumeComponent& component) {}
	template<>
	void Scene::OnComponentAdded<EnvironmentProbeComponent>(Entity entity, EnvironmentProbeComponent& component) {}
	template<>
	void Scene::OnComponentAdded<Rigidbody2DComponent>(Entity entity, Rigidbody2DComponent& component) {}
	template<>
	void Scene::OnComponentAdded<BoxCollider2DComponent>(Entity entity, BoxCollider2DComponent& component) {}
	template<>
	void Scene::OnComponentAdded<CircleCollider2DComponent>(Entity entity, CircleCollider2DComponent& component) {}
	template<>
	void Scene::OnComponentAdded<RenderFeatureBridgeComponent>(Entity entity, RenderFeatureBridgeComponent& component) {}
	template<>
	void Scene::OnComponentAdded<TextComponent>(Entity entity, TextComponent& component) {}

	template<>
	void Scene::OnComponentAdded<CameraComponent>(Entity entity, CameraComponent& component)
	{
		if (component.PerspectiveProjection)
			component.Camera.SetProjectionType(SceneCamera::ProjectionType::Perspective);

		if (m_ViewportWidth > 0 && m_ViewportHeight > 0)
			component.Camera.SetViewportSize(m_ViewportWidth, m_ViewportHeight);
	}
}
