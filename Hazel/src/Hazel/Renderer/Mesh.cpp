#include "hzpch.h"
#include "Mesh.h"

#include "Hazel/Project/Project.h"
#include "Hazel/Renderer/Buffer.h"

#include <fstream>
#include <glm/gtx/norm.hpp>
#include <sstream>

namespace Hazel
{
	namespace
	{
		struct OBJVertexKey
		{
			int PositionIndex = -1;
			int TexCoordIndex = -1;
			int NormalIndex = -1;

			bool operator==(const OBJVertexKey& other) const
			{
				return PositionIndex == other.PositionIndex
					&& TexCoordIndex == other.TexCoordIndex
					&& NormalIndex == other.NormalIndex;
			}
		};

		struct OBJVertexKeyHasher
		{
			size_t operator()(const OBJVertexKey& key) const
			{
				size_t hash = std::hash<int>{}(key.PositionIndex);
				hash ^= std::hash<int>{}(key.TexCoordIndex) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
				hash ^= std::hash<int>{}(key.NormalIndex) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
				return hash;
			}
		};

		std::shared_ptr<Mesh> BuildMesh(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices)
		{
			if (vertices.empty() || indices.empty())
				return {};

			std::vector<float> packedVertices;
			packedVertices.reserve(vertices.size() * 11);
			for (const auto& vertex : vertices)
			{
				packedVertices.push_back(vertex.Position.x);
				packedVertices.push_back(vertex.Position.y);
				packedVertices.push_back(vertex.Position.z);
				packedVertices.push_back(vertex.Normal.x);
				packedVertices.push_back(vertex.Normal.y);
				packedVertices.push_back(vertex.Normal.z);
				packedVertices.push_back(vertex.TexCoord.x);
				packedVertices.push_back(vertex.TexCoord.y);
				packedVertices.push_back(vertex.Tangent.x);
				packedVertices.push_back(vertex.Tangent.y);
				packedVertices.push_back(vertex.Tangent.z);
			}

			auto vertexArray = VertexArray::Create();
			auto vertexBuffer = VertexBuffer::Create(packedVertices.data(), static_cast<uint32_t>(packedVertices.size() * sizeof(float)));
			vertexBuffer->SetLayout({
				{ ShaderDataType::Float3, "a_Position" },
				{ ShaderDataType::Float3, "a_Normal" },
				{ ShaderDataType::Float2, "a_TexCoord" },
				{ ShaderDataType::Float3, "a_Tangent" }
			});
			vertexArray->AddVertexBuffer(vertexBuffer);
			auto indexBuffer = IndexBuffer::Create(const_cast<uint32_t*>(indices.data()), static_cast<uint32_t>(indices.size()));
			vertexArray->SetIndexBuffer(indexBuffer);
			return std::make_shared<Mesh>(vertexArray, static_cast<uint32_t>(indices.size()));
		}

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

		void FinalizeTangents(std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices)
		{
			if (vertices.empty() || indices.size() < 3)
				return;

			std::vector<glm::vec3> tangentSums(vertices.size(), glm::vec3(0.0f));
			for (size_t index = 0; index + 2 < indices.size(); index += 3)
			{
				const uint32_t i0 = indices[index];
				const uint32_t i1 = indices[index + 1];
				const uint32_t i2 = indices[index + 2];
				if (i0 >= vertices.size() || i1 >= vertices.size() || i2 >= vertices.size())
					continue;

				const auto& v0 = vertices[i0];
				const auto& v1 = vertices[i1];
				const auto& v2 = vertices[i2];
				const glm::vec3 edge1 = v1.Position - v0.Position;
				const glm::vec3 edge2 = v2.Position - v0.Position;
				const glm::vec2 deltaUV1 = v1.TexCoord - v0.TexCoord;
				const glm::vec2 deltaUV2 = v2.TexCoord - v0.TexCoord;
				const float determinant = deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y;

				glm::vec3 tangent = glm::vec3(1.0f, 0.0f, 0.0f);
				if (std::abs(determinant) > 0.000001f)
				{
					const float inverseDeterminant = 1.0f / determinant;
					tangent = inverseDeterminant * (edge1 * deltaUV2.y - edge2 * deltaUV1.y);
				}

				tangentSums[i0] += tangent;
				tangentSums[i1] += tangent;
				tangentSums[i2] += tangent;
			}

			for (size_t index = 0; index < vertices.size(); index++)
			{
				glm::vec3 tangent = tangentSums[index];
				const glm::vec3 normal = glm::normalize(vertices[index].Normal);
				tangent -= normal * glm::dot(normal, tangent);
				if (glm::length2(tangent) <= 0.000001f)
				{
					const glm::vec3 helperAxis = std::abs(normal.y) < 0.999f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
					tangent = glm::normalize(glm::cross(helperAxis, normal));
				}
				else
				{
					tangent = glm::normalize(tangent);
				}

				vertices[index].Tangent = tangent;
			}
		}
	}

	std::unordered_map<std::string, std::weak_ptr<Mesh>> MeshLibrary::s_MeshCache;

	Mesh::Mesh(const std::shared_ptr<VertexArray>& vertexArray, uint32_t indexCount)
		: m_VertexArray(vertexArray), m_IndexCount(indexCount)
	{
	}

	std::shared_ptr<Mesh> MeshFactory::CreateQuadPrism()
	{
		static const std::vector<MeshVertex> vertices = {
			{{-0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.0f, 0.0f}, { 1.0f, 0.0f, 0.0f}},
			{{ 0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {1.0f, 0.0f}, { 1.0f, 0.0f, 0.0f}},
			{{ 0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {1.0f, 1.0f}, { 1.0f, 0.0f, 0.0f}},
			{{-0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.0f, 1.0f}, { 1.0f, 0.0f, 0.0f}},
			{{-0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {1.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}},
			{{ 0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}},
			{{ 0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}},
			{{-0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}},
			{{-0.5f, -0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.0f, 0.0f}, { 0.0f, 0.0f, 1.0f}},
			{{-0.5f, -0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {1.0f, 0.0f}, { 0.0f, 0.0f, 1.0f}},
			{{-0.5f,  0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {1.0f, 1.0f}, { 0.0f, 0.0f, 1.0f}},
			{{-0.5f,  0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.0f, 1.0f}, { 0.0f, 0.0f, 1.0f}},
			{{ 0.5f, -0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {1.0f, 0.0f}, { 0.0f, 0.0f,-1.0f}},
			{{ 0.5f, -0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.0f, 0.0f}, { 0.0f, 0.0f,-1.0f}},
			{{ 0.5f,  0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.0f, 1.0f}, { 0.0f, 0.0f,-1.0f}},
			{{ 0.5f,  0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {1.0f, 1.0f}, { 0.0f, 0.0f,-1.0f}},
			{{-0.5f,  0.5f,  0.5f}, { 0.0f,  1.0f,  0.0f}, {0.0f, 0.0f}, { 1.0f, 0.0f, 0.0f}},
			{{ 0.5f,  0.5f,  0.5f}, { 0.0f,  1.0f,  0.0f}, {1.0f, 0.0f}, { 1.0f, 0.0f, 0.0f}},
			{{ 0.5f,  0.5f, -0.5f}, { 0.0f,  1.0f,  0.0f}, {1.0f, 1.0f}, { 1.0f, 0.0f, 0.0f}},
			{{-0.5f,  0.5f, -0.5f}, { 0.0f,  1.0f,  0.0f}, {0.0f, 1.0f}, { 1.0f, 0.0f, 0.0f}},
			{{-0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {1.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}},
			{{ 0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}},
			{{ 0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}},
			{{-0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {1.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}}
		};

		static const std::vector<uint32_t> indices = {
			0, 1, 2, 2, 3, 0,
			4, 5, 6, 6, 7, 4,
			8, 9, 10, 10, 11, 8,
			12, 13, 14, 14, 15, 12,
			16, 17, 18, 18, 19, 16,
			20, 21, 22, 22, 23, 20
		};

		return BuildMesh(vertices, indices);
	}

	std::shared_ptr<Mesh> MeshFactory::LoadOBJ(const std::filesystem::path& path)
	{
		const auto absolutePath = ResolveProjectAssetPath(path);
		if (absolutePath.empty() || !std::filesystem::exists(absolutePath))
			return {};

		std::ifstream input(absolutePath);
		if (!input.is_open())
			return {};

		std::vector<glm::vec3> positions;
		std::vector<glm::vec3> normals;
		std::vector<glm::vec2> texCoords;
		std::vector<MeshVertex> vertices;
		std::vector<uint32_t> indices;
		std::unordered_map<OBJVertexKey, uint32_t, OBJVertexKeyHasher> vertexMap;

		std::string line;
		while (std::getline(input, line))
		{
			if (line.empty() || line[0] == '#')
				continue;

			std::istringstream stream(line);
			std::string prefix;
			stream >> prefix;

			if (prefix == "v")
			{
				glm::vec3 position;
				stream >> position.x >> position.y >> position.z;
				positions.push_back(position);
			}
			else if (prefix == "vt")
			{
				glm::vec2 texCoord;
				stream >> texCoord.x >> texCoord.y;
				texCoord.y = 1.0f - texCoord.y;
				texCoords.push_back(texCoord);
			}
			else if (prefix == "vn")
			{
				glm::vec3 normal;
				stream >> normal.x >> normal.y >> normal.z;
				normals.push_back(normal);
			}
			else if (prefix == "f")
			{
				std::vector<uint32_t> faceIndices;
				std::string token;
				while (stream >> token)
				{
					OBJVertexKey key;
					size_t firstSlash = token.find('/');
					size_t secondSlash = token.find('/', firstSlash == std::string::npos ? firstSlash : firstSlash + 1);
					key.PositionIndex = std::stoi(token.substr(0, firstSlash)) - 1;

					if (firstSlash != std::string::npos && secondSlash > firstSlash + 1)
						key.TexCoordIndex = std::stoi(token.substr(firstSlash + 1, secondSlash - firstSlash - 1)) - 1;
					if (secondSlash != std::string::npos && secondSlash + 1 < token.size())
						key.NormalIndex = std::stoi(token.substr(secondSlash + 1)) - 1;

					auto [it, inserted] = vertexMap.emplace(key, static_cast<uint32_t>(vertices.size()));
					if (inserted)
					{
						MeshVertex vertex;
						if (key.PositionIndex >= 0 && key.PositionIndex < static_cast<int>(positions.size()))
							vertex.Position = positions[key.PositionIndex];
						if (key.TexCoordIndex >= 0 && key.TexCoordIndex < static_cast<int>(texCoords.size()))
							vertex.TexCoord = texCoords[key.TexCoordIndex];
						if (key.NormalIndex >= 0 && key.NormalIndex < static_cast<int>(normals.size()))
							vertex.Normal = normals[key.NormalIndex];
						vertices.push_back(vertex);
					}

					faceIndices.push_back(it->second);
				}

				for (size_t i = 1; i + 1 < faceIndices.size(); i++)
				{
					indices.push_back(faceIndices[0]);
					indices.push_back(faceIndices[i]);
					indices.push_back(faceIndices[i + 1]);
				}
			}
		}

		FinalizeTangents(vertices, indices);
		return BuildMesh(vertices, indices);
	}

	std::shared_ptr<Mesh> MeshLibrary::GetOrLoad(const std::filesystem::path& path)
	{
		if (path.empty())
			return GetFallback();

		const auto absolutePath = ResolveProjectAssetPath(path).lexically_normal();
		const auto key = absolutePath.string();
		if (auto found = s_MeshCache.find(key); found != s_MeshCache.end())
		{
			if (auto mesh = found->second.lock())
				return mesh;
		}

		auto mesh = MeshFactory::LoadOBJ(absolutePath);
		if (!mesh || !mesh->IsValid())
			mesh = GetFallback();
		s_MeshCache[key] = mesh;
		return mesh;
	}

	std::shared_ptr<Mesh> MeshLibrary::GetFallback()
	{
		static std::shared_ptr<Mesh> fallback = MeshFactory::CreateQuadPrism();
		return fallback;
	}

	void MeshLibrary::Clear()
	{
		s_MeshCache.clear();
	}

	MeshMaterial MeshMaterialLibrary::Load(const std::filesystem::path& path)
	{
		MeshMaterial material;
		if (path.empty())
			return material;

		const auto absolutePath = ResolveProjectAssetPath(path);
		if (absolutePath.empty() || !std::filesystem::exists(absolutePath))
			return material;

		std::ifstream input(absolutePath);
		if (!input.is_open())
			return material;

		std::string line;
		while (std::getline(input, line))
		{
			const auto separator = line.find('=');
			if (separator == std::string::npos)
				continue;

			const std::string key = line.substr(0, separator);
			const std::string value = line.substr(separator + 1);
			if (key == "albedoTexture")
			{
				material.TextureAsset = value;
				const auto texturePath = ResolveProjectAssetPath(value);
				if (std::filesystem::exists(texturePath))
				{
					material.AlbedoTexture = Texture2D::Create(texturePath.string());
					material.UseTexture = material.AlbedoTexture != nullptr;
				}
			}
			else if (key == "shineDamper")
			{
				material.ShineDamper = std::stof(value);
			}
			else if (key == "reflectivity")
			{
				material.Reflectivity = std::stof(value);
			}
			else if (key == "normalTexture")
			{
				material.NormalAsset = value;
				const auto texturePath = ResolveProjectAssetPath(value);
				if (std::filesystem::exists(texturePath))
				{
					material.NormalTexture = Texture2D::Create(texturePath.string());
					material.UseNormalMap = material.NormalTexture != nullptr;
				}
			}
			else if (key == "specularTexture")
			{
				material.SpecularAsset = value;
				const auto texturePath = ResolveProjectAssetPath(value);
				if (std::filesystem::exists(texturePath))
				{
					material.SpecularTexture = Texture2D::Create(texturePath.string());
					material.UseSpecularMap = material.SpecularTexture != nullptr;
				}
			}
			else if (key == "environmentTexture")
			{
				material.EnvironmentAsset = value;
				const auto texturePath = ResolveProjectAssetPath(value);
				if (std::filesystem::exists(texturePath))
				{
					material.EnvironmentTexture = Texture2D::Create(texturePath.string());
					material.UseEnvironmentMap = material.EnvironmentTexture != nullptr;
				}
			}
			else if (key == "environmentStrength")
			{
				material.EnvironmentStrength = std::stof(value);
			}
			else if (key == "transparent")
			{
				material.Transparent = value == "1" || value == "true" || value == "True";
			}
			else if (key == "fakeLighting")
			{
				material.FakeLighting = value == "1" || value == "true" || value == "True";
			}
		}

		return material;
	}

	MeshMaterial MeshMaterialLibrary::BuildDefault(const glm::vec4& tintColor)
	{
		MeshMaterial material;
		material.AlbedoColor = tintColor;
		return material;
	}
}
