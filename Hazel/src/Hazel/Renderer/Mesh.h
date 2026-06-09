#pragma once

#include "Hazel/Renderer/Texture.h"
#include "Hazel/Renderer/VertexArray.h"

#include <glm/glm.hpp>
#include <filesystem>
#include <unordered_map>

namespace Hazel
{
	struct MeshMaterial
	{
		glm::vec4 AlbedoColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		float ShineDamper = 16.0f;
		float Reflectivity = 0.12f;
		float EnvironmentStrength = 0.0f;
		bool UseTexture = false;
		bool UseNormalMap = false;
		bool UseSpecularMap = false;
		bool UseEnvironmentMap = false;
		bool Transparent = false;
		bool FakeLighting = false;
		std::shared_ptr<Texture2D> AlbedoTexture;
		std::shared_ptr<Texture2D> NormalTexture;
		std::shared_ptr<Texture2D> SpecularTexture;
		std::shared_ptr<Texture2D> EnvironmentTexture;
		std::string TextureAsset;
		std::string NormalAsset;
		std::string SpecularAsset;
		std::string EnvironmentAsset;
	};

	struct MeshVertex
	{
		glm::vec3 Position = glm::vec3(0.0f);
		glm::vec3 Normal = { 0.0f, 1.0f, 0.0f };
		glm::vec2 TexCoord = glm::vec2(0.0f);
		glm::vec3 Tangent = { 1.0f, 0.0f, 0.0f };
	};

	class Mesh
	{
	public:
		Mesh() = default;
		Mesh(const std::shared_ptr<VertexArray>& vertexArray, uint32_t indexCount);

		const std::shared_ptr<VertexArray>& GetVertexArray() const { return m_VertexArray; }
		uint32_t GetIndexCount() const { return m_IndexCount; }
		bool IsValid() const { return m_VertexArray != nullptr && m_IndexCount > 0; }

	private:
		std::shared_ptr<VertexArray> m_VertexArray;
		uint32_t m_IndexCount = 0;
	};

	class MeshFactory
	{
	public:
		static std::shared_ptr<Mesh> CreateQuadPrism();
		static std::shared_ptr<Mesh> LoadOBJ(const std::filesystem::path& path);
	};

	class MeshLibrary
	{
	public:
		static std::shared_ptr<Mesh> GetOrLoad(const std::filesystem::path& path);
		static std::shared_ptr<Mesh> GetFallback();
		static void Clear();

	private:
		static std::unordered_map<std::string, std::weak_ptr<Mesh>> s_MeshCache;
	};

	class MeshMaterialLibrary
	{
	public:
		static MeshMaterial Load(const std::filesystem::path& path);
		static MeshMaterial BuildDefault(const glm::vec4& tintColor);
	};
}
