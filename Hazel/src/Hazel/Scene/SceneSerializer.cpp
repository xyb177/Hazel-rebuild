#include "hzpch.h"
#include "SceneSerializer.h"

#include "Components.h"
#include "Entity.h"
#include "Hazel/Core/UUID.h"
#include "Hazel/Project/Project.h"
#include "Hazel/Scripting/ScriptEngine.h"

#include <fstream>
#include <sstream>

#include <yaml-cpp/yaml.h>

namespace YAML {
	template<>
	struct convert<glm::vec2>
	{
		static Node encode(const glm::vec2& rhs)
		{
			Node node;
			node.push_back(rhs.x);
			node.push_back(rhs.y);
			node.SetStyle(EmitterStyle::Flow);
			return node;
		}

		static bool decode(const Node& node, glm::vec2& rhs)
		{
			if (!node.IsSequence() || node.size() != 2)
				return false;
			rhs.x = node[0].as<float>();
			rhs.y = node[1].as<float>();
			return true;
		}
	};

	template<>
	struct convert<glm::vec3>
	{
		static Node encode(const glm::vec3& rhs)
		{
			Node node;
			node.push_back(rhs.x);
			node.push_back(rhs.y);
			node.push_back(rhs.z);
			node.SetStyle(EmitterStyle::Flow);
			return node;
		}

		static bool decode(const Node& node, glm::vec3& rhs)
		{
			if (!node.IsSequence() || node.size() != 3)
				return false;
			rhs.x = node[0].as<float>();
			rhs.y = node[1].as<float>();
			rhs.z = node[2].as<float>();
			return true;
		}
	};

	template<>
	struct convert<glm::vec4>
	{
		static Node encode(const glm::vec4& rhs)
		{
			Node node;
			node.push_back(rhs.x);
			node.push_back(rhs.y);
			node.push_back(rhs.z);
			node.push_back(rhs.w);
			node.SetStyle(EmitterStyle::Flow);
			return node;
		}

		static bool decode(const Node& node, glm::vec4& rhs)
		{
			if (!node.IsSequence() || node.size() != 4)
				return false;
			rhs.x = node[0].as<float>();
			rhs.y = node[1].as<float>();
			rhs.z = node[2].as<float>();
			rhs.w = node[3].as<float>();
			return true;
		}
	};

	template<>
	struct convert<Hazel::UUID>
	{
		static Node encode(const Hazel::UUID& uuid)
		{
			Node node;
			node.push_back((uint64_t)uuid);
			return node;
		}

		static bool decode(const Node& node, Hazel::UUID& uuid)
		{
			uuid = node.as<uint64_t>();
			return true;
		}
	};
}

namespace Hazel {

#define WRITE_SCRIPT_FIELD(FieldType, Type) \
	case ScriptFieldType::FieldType: out << scriptField.GetValue<Type>(); break

#define READ_SCRIPT_FIELD(FieldType, Type) \
	case ScriptFieldType::FieldType: { Type data = scriptField["Data"].as<Type>(); fieldInstance.SetValue(data); break; }

	YAML::Emitter& operator<<(YAML::Emitter& out, const glm::vec2& v)
	{
		out << YAML::Flow;
		out << YAML::BeginSeq << v.x << v.y << YAML::EndSeq;
		return out;
	}

	YAML::Emitter& operator<<(YAML::Emitter& out, const glm::vec3& v)
	{
		out << YAML::Flow;
		out << YAML::BeginSeq << v.x << v.y << v.z << YAML::EndSeq;
		return out;
	}

	YAML::Emitter& operator<<(YAML::Emitter& out, const glm::vec4& v)
	{
		out << YAML::Flow;
		out << YAML::BeginSeq << v.x << v.y << v.z << v.w << YAML::EndSeq;
		return out;
	}

	namespace
	{
		static std::string RigidBody2DBodyTypeToString(Rigidbody2DComponent::BodyType bodyType)
		{
			switch (bodyType)
			{
				case Rigidbody2DComponent::BodyType::Static: return "Static";
				case Rigidbody2DComponent::BodyType::Dynamic: return "Dynamic";
				case Rigidbody2DComponent::BodyType::Kinematic: return "Kinematic";
			}

			HZ_CORE_ASSERT(false, "Unknown body type");
			return {};
		}

		static Rigidbody2DComponent::BodyType RigidBody2DBodyTypeFromString(const std::string& bodyTypeString)
		{
			if (bodyTypeString == "Static") return Rigidbody2DComponent::BodyType::Static;
			if (bodyTypeString == "Dynamic") return Rigidbody2DComponent::BodyType::Dynamic;
			if (bodyTypeString == "Kinematic") return Rigidbody2DComponent::BodyType::Kinematic;

			HZ_CORE_ASSERT(false, "Unknown body type");
			return Rigidbody2DComponent::BodyType::Static;
		}

		static std::string ToAssetStoredPath(const std::filesystem::path& path)
		{
			if (path.empty())
				return {};

			const auto normalized = path.lexically_normal();
			if (Project::HasActive())
			{
				if (Project::IsAssetRelativePath(normalized))
					return Project::NormalizeAssetRelativePath(normalized).generic_string();

				std::error_code ec;
				auto relativePath = std::filesystem::relative(normalized, Project::GetAssetDirectory(), ec);
				if (!ec && Project::IsAssetRelativePath(relativePath))
					return Project::NormalizeAssetRelativePath(relativePath).generic_string();
			}

			return normalized.generic_string();
		}

		static Ref<Texture2D> LoadTextureAsset(const std::string& storedPath)
		{
			if (storedPath.empty())
				return nullptr;

			std::filesystem::path texturePath = storedPath;
			if (Project::HasActive() && Project::IsAssetRelativePath(texturePath))
				texturePath = Project::GetAssetFileSystemPath(texturePath);

			return Texture2D::Create(texturePath.string());
		}

		static void SerializeEntity(YAML::Emitter& out, Entity entity)
		{
			HZ_CORE_ASSERT(entity.HasComponent<IDComponent>());

			out << YAML::BeginMap;
			out << YAML::Key << "Entity" << YAML::Value << entity.GetUUID();

			if (entity.HasComponent<TagComponent>())
			{
				out << YAML::Key << "TagComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Tag" << YAML::Value << entity.GetComponent<TagComponent>().Tag;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<TransformComponent>())
			{
				auto& tc = entity.GetComponent<TransformComponent>();
				out << YAML::Key << "TransformComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Translation" << YAML::Value << tc.Translation;
				out << YAML::Key << "Rotation" << YAML::Value << tc.Rotation;
				out << YAML::Key << "Scale" << YAML::Value << tc.Scale;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<CameraComponent>())
			{
				auto& cameraComponent = entity.GetComponent<CameraComponent>();
				auto& camera = cameraComponent.Camera;
				out << YAML::Key << "CameraComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Camera" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "ProjectionType" << YAML::Value << (int)camera.GetProjectionType();
				out << YAML::Key << "PerspectiveFOV" << YAML::Value << camera.GetPerspectiveVerticalFOV();
				out << YAML::Key << "PerspectiveNear" << YAML::Value << camera.GetPerspectiveNearClip();
				out << YAML::Key << "PerspectiveFar" << YAML::Value << camera.GetPerspectiveFarClip();
				out << YAML::Key << "OrthographicSize" << YAML::Value << camera.GetOrthographicSize();
				out << YAML::Key << "OrthographicNear" << YAML::Value << camera.GetOrthographicNearClip();
				out << YAML::Key << "OrthographicFar" << YAML::Value << camera.GetOrthographicFarClip();
				out << YAML::EndMap;
				out << YAML::Key << "Primary" << YAML::Value << cameraComponent.Primary;
				out << YAML::Key << "FixedAspectRatio" << YAML::Value << cameraComponent.FixedAspectRatio;
				out << YAML::Key << "PerspectiveProjection" << YAML::Value << cameraComponent.PerspectiveProjection;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<ScriptComponent>())
			{
				auto& scriptComponent = entity.GetComponent<ScriptComponent>();
				out << YAML::Key << "ScriptComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "ClassName" << YAML::Value << scriptComponent.ClassName;

				Ref<ScriptClass> entityClass = ScriptEngine::GetEntityClass(scriptComponent.ClassName);
				if (entityClass)
				{
					const auto& fields = entityClass->GetFields();
					if (!fields.empty())
					{
						out << YAML::Key << "ScriptFields" << YAML::Value << YAML::BeginSeq;
						auto& entityFields = ScriptEngine::GetScriptFieldMap(entity);
						for (const auto& [name, field] : fields)
						{
							if (entityFields.find(name) == entityFields.end())
								continue;

							out << YAML::BeginMap;
							out << YAML::Key << "Name" << YAML::Value << name;
							out << YAML::Key << "Type" << YAML::Value << Utils::ScriptFieldTypeToString(field.Type);
							out << YAML::Key << "Data" << YAML::Value;
							ScriptFieldInstance& scriptField = entityFields.at(name);

							switch (field.Type)
							{
								WRITE_SCRIPT_FIELD(Float, float);
								WRITE_SCRIPT_FIELD(Double, double);
								WRITE_SCRIPT_FIELD(Bool, bool);
								WRITE_SCRIPT_FIELD(Char, char);
								WRITE_SCRIPT_FIELD(Byte, int8_t);
								WRITE_SCRIPT_FIELD(Short, int16_t);
								WRITE_SCRIPT_FIELD(Int, int32_t);
								WRITE_SCRIPT_FIELD(Long, int64_t);
								WRITE_SCRIPT_FIELD(UByte, uint8_t);
								WRITE_SCRIPT_FIELD(UShort, uint16_t);
								WRITE_SCRIPT_FIELD(UInt, uint32_t);
								WRITE_SCRIPT_FIELD(ULong, uint64_t);
								WRITE_SCRIPT_FIELD(Vector2, glm::vec2);
								WRITE_SCRIPT_FIELD(Vector3, glm::vec3);
								WRITE_SCRIPT_FIELD(Vector4, glm::vec4);
								WRITE_SCRIPT_FIELD(Entity, UUID);
							}
							out << YAML::EndMap;
						}
						out << YAML::EndSeq;
					}
				}

				out << YAML::EndMap;
			}

			if (entity.HasComponent<SpriteRendererComponent>())
			{
				auto& src = entity.GetComponent<SpriteRendererComponent>();
				out << YAML::Key << "SpriteRendererComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Color" << YAML::Value << src.Color;
				if (src.Texture)
					out << YAML::Key << "TexturePath" << YAML::Value << ToAssetStoredPath(src.Texture->GetPath());
				out << YAML::Key << "TilingFactor" << YAML::Value << src.TilingFactor;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<CircleRendererComponent>())
			{
				auto& crc = entity.GetComponent<CircleRendererComponent>();
				out << YAML::Key << "CircleRendererComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Color" << YAML::Value << crc.Color;
				out << YAML::Key << "Thickness" << YAML::Value << crc.Thickness;
				out << YAML::Key << "Fade" << YAML::Value << crc.Fade;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<MeshRendererComponent>())
			{
				auto& mrc = entity.GetComponent<MeshRendererComponent>();
				out << YAML::Key << "MeshRendererComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "MeshAsset" << YAML::Value << ToAssetStoredPath(mrc.MeshAsset);
				out << YAML::Key << "MaterialAsset" << YAML::Value << ToAssetStoredPath(mrc.MaterialAsset);
				out << YAML::Key << "TintColor" << YAML::Value << mrc.TintColor;
				out << YAML::Key << "CastShadows" << YAML::Value << mrc.CastShadows;
				out << YAML::Key << "ReceiveShadows" << YAML::Value << mrc.ReceiveShadows;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<DirectionalLightComponent>())
			{
				auto& light = entity.GetComponent<DirectionalLightComponent>();
				out << YAML::Key << "DirectionalLightComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Direction" << YAML::Value << light.Direction;
				out << YAML::Key << "Color" << YAML::Value << light.Color;
				out << YAML::Key << "Intensity" << YAML::Value << light.Intensity;
				out << YAML::Key << "CastShadows" << YAML::Value << light.CastShadows;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<PointLightComponent>())
			{
				auto& light = entity.GetComponent<PointLightComponent>();
				out << YAML::Key << "PointLightComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Color" << YAML::Value << light.Color;
				out << YAML::Key << "Intensity" << YAML::Value << light.Intensity;
				out << YAML::Key << "Range" << YAML::Value << light.Range;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<SkyboxComponent>())
			{
				auto& skybox = entity.GetComponent<SkyboxComponent>();
				out << YAML::Key << "SkyboxComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "CubemapAsset" << YAML::Value << ToAssetStoredPath(skybox.CubemapAsset);
				out << YAML::Key << "Exposure" << YAML::Value << skybox.Exposure;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<Rigidbody2DComponent>())
			{
				auto& rb2d = entity.GetComponent<Rigidbody2DComponent>();
				out << YAML::Key << "Rigidbody2DComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "BodyType" << YAML::Value << RigidBody2DBodyTypeToString(rb2d.Type);
				out << YAML::Key << "FixedRotation" << YAML::Value << rb2d.FixedRotation;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<BoxCollider2DComponent>())
			{
				auto& bc2d = entity.GetComponent<BoxCollider2DComponent>();
				out << YAML::Key << "BoxCollider2DComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Offset" << YAML::Value << bc2d.Offset;
				out << YAML::Key << "Size" << YAML::Value << bc2d.Size;
				out << YAML::Key << "Density" << YAML::Value << bc2d.Density;
				out << YAML::Key << "Friction" << YAML::Value << bc2d.Friction;
				out << YAML::Key << "Restitution" << YAML::Value << bc2d.Restitution;
				out << YAML::Key << "RestitutionThreshold" << YAML::Value << bc2d.RestitutionThreshold;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<CircleCollider2DComponent>())
			{
				auto& cc2d = entity.GetComponent<CircleCollider2DComponent>();
				out << YAML::Key << "CircleCollider2DComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "Offset" << YAML::Value << cc2d.Offset;
				out << YAML::Key << "Radius" << YAML::Value << cc2d.Radius;
				out << YAML::Key << "Density" << YAML::Value << cc2d.Density;
				out << YAML::Key << "Friction" << YAML::Value << cc2d.Friction;
				out << YAML::Key << "Restitution" << YAML::Value << cc2d.Restitution;
				out << YAML::Key << "RestitutionThreshold" << YAML::Value << cc2d.RestitutionThreshold;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<RenderFeatureBridgeComponent>())
			{
				auto& bridge = entity.GetComponent<RenderFeatureBridgeComponent>();
				out << YAML::Key << "RenderFeatureBridgeComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "EnableShadows" << YAML::Value << bridge.EnableShadows;
				out << YAML::Key << "EnableBloom" << YAML::Value << bridge.EnableBloom;
				out << YAML::Key << "EnableSkybox" << YAML::Value << bridge.EnableSkybox;
				out << YAML::Key << "EnableWater" << YAML::Value << bridge.EnableWater;
				out << YAML::Key << "ExternalProfile" << YAML::Value << bridge.ExternalProfile;
				out << YAML::EndMap;
			}

			if (entity.HasComponent<TextComponent>())
			{
				auto& text = entity.GetComponent<TextComponent>();
				out << YAML::Key << "TextComponent" << YAML::Value << YAML::BeginMap;
				out << YAML::Key << "TextString" << YAML::Value << text.TextString;
				out << YAML::Key << "Color" << YAML::Value << text.Color;
				out << YAML::Key << "Kerning" << YAML::Value << text.Kerning;
				out << YAML::Key << "LineSpacing" << YAML::Value << text.LineSpacing;
				out << YAML::EndMap;
			}

			out << YAML::EndMap;
		}
	}

	SceneSerializer::SceneSerializer(const Ref<Scene>& scene)
		: m_Scene(scene)
	{
	}

	void SceneSerializer::Serialize(const std::string& filepath)
	{
		std::ofstream fout(filepath);
		fout << SerializeToString();
	}

	void SceneSerializer::SerializeRuntime(const std::string& filepath)
	{
		HZ_CORE_ASSERT(false, "Not implemented");
	}

	bool SceneSerializer::Deserialize(const std::string& filepath)
	{
		YAML::Node data;
		try
		{
			data = YAML::LoadFile(filepath);
		}
		catch (YAML::ParserException e)
		{
			HZ_CORE_ERROR("Failed to load .hazel file '{0}'\n     {1}", filepath, e.what());
			return false;
		}

		return DeserializeFromString(YAML::Dump(data));
	}

	bool SceneSerializer::DeserializeRuntime(const std::string& filepath)
	{
		HZ_CORE_ASSERT(false, "Not implemented");
		return false;
	}

	std::string SceneSerializer::SerializeToString() const
	{
		YAML::Emitter out;
		out << YAML::BeginMap;
		out << YAML::Key << "Scene" << YAML::Value << "Untitled";
		out << YAML::Key << "Entities" << YAML::Value << YAML::BeginSeq;
		m_Scene->m_Registry.each([&](auto entityID)
		{
			Entity entity = { entityID, m_Scene.get() };
			if (entity)
				SerializeEntity(out, entity);
		});
		out << YAML::EndSeq;
		out << YAML::EndMap;
		return out.c_str();
	}

	bool SceneSerializer::DeserializeFromString(const std::string& data)
	{
		YAML::Node root;
		try
		{
			root = YAML::Load(data);
		}
		catch (YAML::ParserException e)
		{
			HZ_CORE_ERROR("Failed to parse scene data\n     {0}", e.what());
			return false;
		}

		if (!root["Scene"])
			return false;

		m_Scene->m_Registry.clear();
		m_Scene->m_EntityMap.clear();

		auto entities = root["Entities"];
		if (!entities)
			return true;

		for (auto entityNode : entities)
		{
			uint64_t uuid = entityNode["Entity"].as<uint64_t>();

			std::string name;
			auto tagComponent = entityNode["TagComponent"];
			if (tagComponent)
				name = tagComponent["Tag"].as<std::string>();

			Entity deserializedEntity = m_Scene->CreateEntityWithUUID(uuid, name);

			auto transformComponent = entityNode["TransformComponent"];
			if (transformComponent)
			{
				auto& tc = deserializedEntity.GetComponent<TransformComponent>();
				tc.Translation = transformComponent["Translation"].as<glm::vec3>();
				tc.Rotation = transformComponent["Rotation"].as<glm::vec3>();
				tc.Scale = transformComponent["Scale"].as<glm::vec3>();
			}

			auto cameraComponent = entityNode["CameraComponent"];
			if (cameraComponent)
			{
				auto& cc = deserializedEntity.AddComponent<CameraComponent>();
				auto cameraProps = cameraComponent["Camera"];

				cc.Camera.SetProjectionType((SceneCamera::ProjectionType)cameraProps["ProjectionType"].as<int>());
				cc.Camera.SetPerspectiveVerticalFOV(cameraProps["PerspectiveFOV"].as<float>());
				cc.Camera.SetPerspectiveNearClip(cameraProps["PerspectiveNear"].as<float>());
				cc.Camera.SetPerspectiveFarClip(cameraProps["PerspectiveFar"].as<float>());
				cc.Camera.SetOrthographicSize(cameraProps["OrthographicSize"].as<float>());
				cc.Camera.SetOrthographicNearClip(cameraProps["OrthographicNear"].as<float>());
				cc.Camera.SetOrthographicFarClip(cameraProps["OrthographicFar"].as<float>());

				cc.Primary = cameraComponent["Primary"].as<bool>();
				cc.FixedAspectRatio = cameraComponent["FixedAspectRatio"].as<bool>();
				if (cameraComponent["PerspectiveProjection"])
					cc.PerspectiveProjection = cameraComponent["PerspectiveProjection"].as<bool>();
				else
					cc.PerspectiveProjection = cc.Camera.GetProjectionType() == SceneCamera::ProjectionType::Perspective;
			}

			auto scriptComponent = entityNode["ScriptComponent"];
			if (scriptComponent)
			{
				auto& sc = deserializedEntity.AddComponent<ScriptComponent>();
				sc.ClassName = scriptComponent["ClassName"].as<std::string>();

				if (auto scriptFields = scriptComponent["ScriptFields"])
				{
					Ref<ScriptClass> entityClass = ScriptEngine::GetEntityClass(sc.ClassName);
					if (entityClass)
					{
						const auto& fields = entityClass->GetFields();
						auto& entityFields = ScriptEngine::GetScriptFieldMap(deserializedEntity);

						for (auto scriptField : scriptFields)
						{
							std::string name = scriptField["Name"].as<std::string>();
							std::string typeString = scriptField["Type"].as<std::string>();
							auto it = fields.find(name);
							if (it == fields.end())
								continue;

							ScriptFieldInstance& fieldInstance = entityFields[name];
							fieldInstance.Field = it->second;
							ScriptFieldType fieldType = Utils::ScriptFieldTypeFromString(typeString);
							switch (fieldType)
							{
								READ_SCRIPT_FIELD(Float, float);
								READ_SCRIPT_FIELD(Double, double);
								READ_SCRIPT_FIELD(Bool, bool);
								READ_SCRIPT_FIELD(Char, char);
								READ_SCRIPT_FIELD(Byte, int8_t);
								READ_SCRIPT_FIELD(Short, int16_t);
								READ_SCRIPT_FIELD(Int, int32_t);
								READ_SCRIPT_FIELD(Long, int64_t);
								READ_SCRIPT_FIELD(UByte, uint8_t);
								READ_SCRIPT_FIELD(UShort, uint16_t);
								READ_SCRIPT_FIELD(UInt, uint32_t);
								READ_SCRIPT_FIELD(ULong, uint64_t);
								READ_SCRIPT_FIELD(Vector2, glm::vec2);
								READ_SCRIPT_FIELD(Vector3, glm::vec3);
								READ_SCRIPT_FIELD(Vector4, glm::vec4);
								READ_SCRIPT_FIELD(Entity, UUID);
							}
						}
					}
				}
			}

			auto spriteRendererComponent = entityNode["SpriteRendererComponent"];
			if (spriteRendererComponent)
			{
				auto& src = deserializedEntity.AddComponent<SpriteRendererComponent>();
				src.Color = spriteRendererComponent["Color"].as<glm::vec4>();
				src.TilingFactor = spriteRendererComponent["TilingFactor"].as<float>();
				if (auto texturePath = spriteRendererComponent["TexturePath"])
					src.Texture = LoadTextureAsset(texturePath.as<std::string>());
			}

			auto circleRendererComponent = entityNode["CircleRendererComponent"];
			if (circleRendererComponent)
			{
				auto& crc = deserializedEntity.AddComponent<CircleRendererComponent>();
				crc.Color = circleRendererComponent["Color"].as<glm::vec4>();
				crc.Thickness = circleRendererComponent["Thickness"].as<float>();
				crc.Fade = circleRendererComponent["Fade"].as<float>();
			}

			auto meshRendererComponent = entityNode["MeshRendererComponent"];
			if (meshRendererComponent)
			{
				auto& mrc = deserializedEntity.AddComponent<MeshRendererComponent>();
				if (auto meshAsset = meshRendererComponent["MeshAsset"])
					mrc.MeshAsset = ToAssetStoredPath(meshAsset.as<std::string>());
				if (auto materialAsset = meshRendererComponent["MaterialAsset"])
					mrc.MaterialAsset = ToAssetStoredPath(materialAsset.as<std::string>());
				mrc.TintColor = meshRendererComponent["TintColor"].as<glm::vec4>();
				mrc.CastShadows = meshRendererComponent["CastShadows"].as<bool>();
				mrc.ReceiveShadows = meshRendererComponent["ReceiveShadows"].as<bool>();
			}

			auto directionalLightComponent = entityNode["DirectionalLightComponent"];
			if (directionalLightComponent)
			{
				auto& light = deserializedEntity.AddComponent<DirectionalLightComponent>();
				light.Direction = directionalLightComponent["Direction"].as<glm::vec3>();
				light.Color = directionalLightComponent["Color"].as<glm::vec4>();
				light.Intensity = directionalLightComponent["Intensity"].as<float>();
				light.CastShadows = directionalLightComponent["CastShadows"].as<bool>();
			}

			auto pointLightComponent = entityNode["PointLightComponent"];
			if (pointLightComponent)
			{
				auto& light = deserializedEntity.AddComponent<PointLightComponent>();
				light.Color = pointLightComponent["Color"].as<glm::vec4>();
				light.Intensity = pointLightComponent["Intensity"].as<float>();
				light.Range = pointLightComponent["Range"].as<float>();
			}

			auto skyboxComponent = entityNode["SkyboxComponent"];
			if (skyboxComponent)
			{
				auto& skybox = deserializedEntity.AddComponent<SkyboxComponent>();
				if (auto cubemapAsset = skyboxComponent["CubemapAsset"])
					skybox.CubemapAsset = ToAssetStoredPath(cubemapAsset.as<std::string>());
				skybox.Exposure = skyboxComponent["Exposure"].as<float>();
			}

			auto rigidbody2DComponent = entityNode["Rigidbody2DComponent"];
			if (rigidbody2DComponent)
			{
				auto& rb2d = deserializedEntity.AddComponent<Rigidbody2DComponent>();
				rb2d.Type = RigidBody2DBodyTypeFromString(rigidbody2DComponent["BodyType"].as<std::string>());
				rb2d.FixedRotation = rigidbody2DComponent["FixedRotation"].as<bool>();
			}

			auto boxCollider2DComponent = entityNode["BoxCollider2DComponent"];
			if (boxCollider2DComponent)
			{
				auto& bc2d = deserializedEntity.AddComponent<BoxCollider2DComponent>();
				bc2d.Offset = boxCollider2DComponent["Offset"].as<glm::vec2>();
				bc2d.Size = boxCollider2DComponent["Size"].as<glm::vec2>();
				bc2d.Density = boxCollider2DComponent["Density"].as<float>();
				bc2d.Friction = boxCollider2DComponent["Friction"].as<float>();
				bc2d.Restitution = boxCollider2DComponent["Restitution"].as<float>();
				bc2d.RestitutionThreshold = boxCollider2DComponent["RestitutionThreshold"].as<float>();
			}

			auto circleCollider2DComponent = entityNode["CircleCollider2DComponent"];
			if (circleCollider2DComponent)
			{
				auto& cc2d = deserializedEntity.AddComponent<CircleCollider2DComponent>();
				cc2d.Offset = circleCollider2DComponent["Offset"].as<glm::vec2>();
				cc2d.Radius = circleCollider2DComponent["Radius"].as<float>();
				cc2d.Density = circleCollider2DComponent["Density"].as<float>();
				cc2d.Friction = circleCollider2DComponent["Friction"].as<float>();
				cc2d.Restitution = circleCollider2DComponent["Restitution"].as<float>();
				cc2d.RestitutionThreshold = circleCollider2DComponent["RestitutionThreshold"].as<float>();
			}

			auto renderFeatureBridgeComponent = entityNode["RenderFeatureBridgeComponent"];
			if (renderFeatureBridgeComponent)
			{
				auto& bridge = deserializedEntity.AddComponent<RenderFeatureBridgeComponent>();
				bridge.EnableShadows = renderFeatureBridgeComponent["EnableShadows"].as<bool>();
				bridge.EnableBloom = renderFeatureBridgeComponent["EnableBloom"].as<bool>();
				bridge.EnableSkybox = renderFeatureBridgeComponent["EnableSkybox"].as<bool>();
				bridge.EnableWater = renderFeatureBridgeComponent["EnableWater"].as<bool>();
				bridge.ExternalProfile = renderFeatureBridgeComponent["ExternalProfile"].as<std::string>();
			}

			auto textComponent = entityNode["TextComponent"];
			if (textComponent)
			{
				auto& tc = deserializedEntity.AddComponent<TextComponent>();
				tc.TextString = textComponent["TextString"].as<std::string>();
				tc.Color = textComponent["Color"].as<glm::vec4>();
				tc.Kerning = textComponent["Kerning"].as<float>();
				tc.LineSpacing = textComponent["LineSpacing"].as<float>();
			}
		}

		return true;
	}
}
