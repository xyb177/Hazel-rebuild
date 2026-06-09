#include "hzpch.h"
#include "ParticleRenderer.h"

#include "Hazel/Project/Project.h"
#include "Hazel/Renderer/Renderer2D.h"
#include "Hazel/Renderer/Texture.h"

#include <random>
#include <unordered_set>

namespace Hazel
{
	namespace
	{
		struct RuntimeParticle
		{
			glm::vec3 Position = glm::vec3(0.0f);
			glm::vec3 Velocity = glm::vec3(0.0f);
			glm::vec4 StartColor = glm::vec4(1.0f);
			glm::vec4 EndColor = glm::vec4(0.0f);
			float Rotation = 0.0f;
			float RotationSpeed = 0.0f;
			float LifeRemaining = 0.0f;
			float LifeTime = 1.0f;
			float SizeBegin = 1.0f;
			float SizeEnd = 0.0f;
			bool Active = false;
		};

		struct ParticleEmitterState
		{
			std::vector<RuntimeParticle> Pool;
			uint32_t PoolIndex = 0;
			float SpawnAccumulator = 0.0f;
			double LastSimulationTime = -1.0;
			std::mt19937 Random{ 0 };
			Ref<Texture2D> Texture;
			std::string TextureAsset;
		};

		struct ParticleRendererData
		{
			std::unordered_map<UUID, ParticleEmitterState> Emitters;
			std::unordered_map<std::string, Ref<Texture2D>> TextureCache;
			Ref<Texture2D> FallbackTexture;
			ParticleRenderDebugStats DebugStats;
		};

		bool s_Initialized = false;
		ParticleRendererData* s_Data = nullptr;

		float RandomFloat(std::mt19937& generator, float minValue, float maxValue)
		{
			std::uniform_real_distribution<float> distribution(minValue, maxValue);
			return distribution(generator);
		}

		Ref<Texture2D> BuildFallbackParticleTexture()
		{
			TextureSpecification specification;
			specification.Width = 32;
			specification.Height = 32;
			specification.Format = ImageFormat::RGBA8;
			auto texture = Texture2D::Create(specification);

			std::vector<uint8_t> pixels(static_cast<size_t>(specification.Width) * static_cast<size_t>(specification.Height) * 4);
			for (uint32_t y = 0; y < specification.Height; y++)
			{
				for (uint32_t x = 0; x < specification.Width; x++)
				{
					const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(specification.Width);
					const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(specification.Height);
					const float dx = u * 2.0f - 1.0f;
					const float dy = v * 2.0f - 1.0f;
					const float distance = glm::sqrt(dx * dx + dy * dy);
					const float alpha = glm::clamp(1.0f - distance, 0.0f, 1.0f);
					const size_t pixelIndex = (static_cast<size_t>(y) * static_cast<size_t>(specification.Width) + static_cast<size_t>(x)) * 4;
					pixels[pixelIndex + 0] = 255;
					pixels[pixelIndex + 1] = 255;
					pixels[pixelIndex + 2] = 255;
					pixels[pixelIndex + 3] = static_cast<uint8_t>(glm::pow(alpha, 1.6f) * 255.0f);
				}
			}

			texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size()));
			return texture;
		}

		Ref<Texture2D> ResolveParticleTexture(const std::string& assetPath)
		{
			if (!s_Data || assetPath.empty())
				return s_Data ? s_Data->FallbackTexture : nullptr;

			std::filesystem::path resolvedPath = assetPath;
			if (Project::HasActive() && Project::IsAssetRelativePath(resolvedPath))
				resolvedPath = Project::GetAssetFileSystemPath(resolvedPath);

			const std::string cacheKey = resolvedPath.lexically_normal().string();
			if (cacheKey.empty())
				return s_Data->FallbackTexture;

			if (auto found = s_Data->TextureCache.find(cacheKey); found != s_Data->TextureCache.end())
				return found->second ? found->second : s_Data->FallbackTexture;

			auto texture = Texture2D::Create(cacheKey);
			if (!texture || !texture->IsLoaded())
			{
				s_Data->TextureCache[cacheKey] = nullptr;
				return s_Data->FallbackTexture;
			}

			s_Data->TextureCache[cacheKey] = texture;
			return texture;
		}

		void ResetDebugStats()
		{
			if (s_Data)
				s_Data->DebugStats = {};
		}

		void EmitParticle(ParticleEmitterState& state, const Scene3DParticleEmitterItem& emitter)
		{
			if (state.Pool.empty())
				return;

			RuntimeParticle& particle = state.Pool[state.PoolIndex];
			particle.Active = true;
			particle.Position = emitter.Position;
			particle.Velocity = emitter.Velocity + glm::vec3(
				RandomFloat(state.Random, -emitter.VelocityRandomness.x, emitter.VelocityRandomness.x),
				RandomFloat(state.Random, -emitter.VelocityRandomness.y, emitter.VelocityRandomness.y),
				RandomFloat(state.Random, -emitter.VelocityRandomness.z, emitter.VelocityRandomness.z));
			particle.StartColor = emitter.StartColor;
			particle.EndColor = emitter.EndColor;
			particle.Rotation = RandomFloat(state.Random, 0.0f, glm::two_pi<float>());
			particle.RotationSpeed = RandomFloat(state.Random, -2.2f, 2.2f);
			particle.LifeTime = glm::max(emitter.Lifetime, 0.05f);
			particle.LifeRemaining = particle.LifeTime;
			particle.SizeBegin = glm::max(emitter.SizeBegin, 0.001f);
			particle.SizeEnd = glm::max(emitter.SizeEnd, 0.0f);

			state.PoolIndex = state.PoolIndex == 0 ? static_cast<uint32_t>(state.Pool.size() - 1) : state.PoolIndex - 1;
		}

		void UpdateEmitterState(ParticleEmitterState& state, const Scene3DParticleEmitterItem& emitter, double timeSeconds)
		{
			if (state.Pool.size() != emitter.MaxParticles)
			{
				state.Pool.clear();
				state.Pool.resize(glm::max(emitter.MaxParticles, 1u));
				state.PoolIndex = emitter.MaxParticles > 0 ? emitter.MaxParticles - 1 : 0;
			}

			if (state.TextureAsset != emitter.TextureAsset || !state.Texture)
			{
				state.TextureAsset = emitter.TextureAsset;
				state.Texture = ResolveParticleTexture(emitter.TextureAsset);
			}

			float deltaTime = 1.0f / 60.0f;
			if (state.LastSimulationTime >= 0.0)
			{
				deltaTime = static_cast<float>(glm::clamp(timeSeconds - state.LastSimulationTime, 1.0 / 240.0, 0.1));
			}
			state.LastSimulationTime = timeSeconds;

			for (auto& particle : state.Pool)
			{
				if (!particle.Active)
					continue;

				particle.LifeRemaining -= deltaTime;
				if (particle.LifeRemaining <= 0.0f)
				{
					particle.Active = false;
					continue;
				}

				particle.Velocity.y += emitter.Gravity * deltaTime;
				particle.Position += particle.Velocity * deltaTime;
				particle.Rotation += particle.RotationSpeed * deltaTime;
				s_Data->DebugStats.ActiveParticleCount++;
			}

			if (!emitter.Looping)
				return;

			state.SpawnAccumulator += glm::max(emitter.SpawnRate, 0.0f) * deltaTime;
			const uint32_t spawnCount = static_cast<uint32_t>(glm::floor(state.SpawnAccumulator));
			state.SpawnAccumulator -= static_cast<float>(spawnCount);
			for (uint32_t index = 0; index < spawnCount; index++)
				EmitParticle(state, emitter);
		}

		void RenderParticlesInternal(const glm::mat4& inverseView, const Scene3DFrameData& frameData, double timeSeconds)
		{
			std::unordered_set<UUID> activeEmitterIDs;
			activeEmitterIDs.reserve(frameData.ParticleEmitters.size());

			const glm::mat4 billboardRotation = glm::mat4(glm::mat3(inverseView));
			for (const auto& emitter : frameData.ParticleEmitters)
			{
				activeEmitterIDs.insert(emitter.EntityID);
				ParticleEmitterState& state = s_Data->Emitters[emitter.EntityID];
				if (state.Pool.empty())
					state.Random.seed(static_cast<uint32_t>(emitter.EntityID));

				UpdateEmitterState(state, emitter, timeSeconds);
				s_Data->DebugStats.SubmittedEmitterCount++;

				const Ref<Texture2D>& particleTexture = state.Texture ? state.Texture : s_Data->FallbackTexture;
				for (const auto& particle : state.Pool)
				{
					if (!particle.Active)
						continue;

					const float life = glm::clamp(particle.LifeRemaining / particle.LifeTime, 0.0f, 1.0f);
					const glm::vec4 tint = glm::mix(particle.EndColor, particle.StartColor, life);
					const float size = glm::mix(particle.SizeEnd, particle.SizeBegin, life);
					glm::mat4 transform = glm::translate(glm::mat4(1.0f), particle.Position)
						* billboardRotation
						* glm::rotate(glm::mat4(1.0f), particle.Rotation, glm::vec3(0.0f, 0.0f, 1.0f))
						* glm::scale(glm::mat4(1.0f), glm::vec3(size));

					Renderer2D::DrawQuad(transform, particleTexture, 1.0f, tint, static_cast<int>(emitter.EntityID));
					s_Data->DebugStats.DrawnParticleCount++;
				}
			}

			for (auto it = s_Data->Emitters.begin(); it != s_Data->Emitters.end();)
			{
				if (activeEmitterIDs.find(it->first) == activeEmitterIDs.end())
					it = s_Data->Emitters.erase(it);
				else
					++it;
			}
		}
	}

	void ParticleRenderer::Init()
	{
		if (s_Initialized)
			return;

		s_Data = new ParticleRendererData();
		s_Data->FallbackTexture = BuildFallbackParticleTexture();
		s_Initialized = true;
	}

	void ParticleRenderer::Shutdown()
	{
		delete s_Data;
		s_Data = nullptr;
		s_Initialized = false;
	}

	void ParticleRenderer::Render(const EditorCamera& camera, const Scene3DFrameData& frameData, float timeSeconds)
	{
		if (!s_Initialized || frameData.ParticleEmitters.empty())
			return;

		ResetDebugStats();
		Renderer2D::BeginScene(camera);
		RenderParticlesInternal(glm::inverse(camera.GetViewMatrix()), frameData, timeSeconds);
		Renderer2D::EndScene();
	}

	void ParticleRenderer::Render(const Camera& camera, const glm::mat4& transform, const Scene3DFrameData& frameData, float timeSeconds)
	{
		if (!s_Initialized || frameData.ParticleEmitters.empty())
			return;

		ResetDebugStats();
		Renderer2D::BeginScene(camera, transform);
		RenderParticlesInternal(transform, frameData, timeSeconds);
		Renderer2D::EndScene();
	}

	void ParticleRenderer::Render(const glm::mat4& projection, const glm::mat4& view, const Scene3DFrameData& frameData, float timeSeconds)
	{
		if (!s_Initialized || frameData.ParticleEmitters.empty())
			return;

		ResetDebugStats();
		Renderer2D::BeginScene(Camera(projection), glm::inverse(view));
		RenderParticlesInternal(glm::inverse(view), frameData, timeSeconds);
		Renderer2D::EndScene();
	}

	ParticleRenderDebugStats ParticleRenderer::GetDebugStats()
	{
		if (!s_Data)
			return {};
		return s_Data->DebugStats;
	}
}
