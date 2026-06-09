#pragma once 
#include "SceneHierarchyPanel.h"
#include "Hazel/Scene/Components.h"
#include "Hazel/Project/Project.h"
#include "Hazel/Scripting/ScriptEngine.h"

// #include "Hazel/UI/UI.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <imgui/misc/cpp/imgui_stdlib.h>

#include <glm/gtc/type_ptr.hpp>

#include <cstring>
#include <algorithm>
#include <filesystem>
#include <vector>

namespace
{
	thread_local int g_SceneHierarchyBeginDisabledDepth = 0;
}

namespace ImGui
{
	inline void BeginDisabled(bool disabled = true)
	{
		if (!disabled)
			return;

		g_SceneHierarchyBeginDisabledDepth++;
		PushStyleVar(ImGuiStyleVar_Alpha, GetStyle().Alpha * 0.5f);
	}

	inline void EndDisabled()
	{
		if (g_SceneHierarchyBeginDisabledDepth <= 0)
			return;

		g_SceneHierarchyBeginDisabledDepth--;
		PopStyleVar();
	}

	inline void SeparatorText(const char* label)
	{
		Separator();
		TextUnformatted(label);
	}
}

namespace Hazel {

	namespace
	{
		bool IsPropertyEditingActive()
		{
			return ImGui::IsAnyItemActive() && !ImGui::GetIO().WantTextInput ? true : ImGui::IsAnyItemActive();
		}

		bool IsTextureFilePath(const std::filesystem::path& path)
		{
			const auto extension = path.extension().string();
			return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".tga";
		}

		bool DrawScriptFieldEditor(const std::string& name, ScriptFieldType type, ScriptFieldInstance& fieldInstance)
		{
			switch (type)
			{
				case ScriptFieldType::Float:
				{
					float value = fieldInstance.GetValue<float>();
					if (ImGui::DragFloat(name.c_str(), &value, 0.1f))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Double:
				{
					double value = fieldInstance.GetValue<double>();
					if (ImGui::InputDouble(name.c_str(), &value))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Bool:
				{
					bool value = fieldInstance.GetValue<bool>();
					if (ImGui::Checkbox(name.c_str(), &value))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Char:
				{
					int value = (int)fieldInstance.GetValue<char>();
					if (ImGui::InputInt(name.c_str(), &value))
					{
						fieldInstance.SetValue((char)value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Byte:
				{
					int value = (int)fieldInstance.GetValue<int8_t>();
					if (ImGui::InputInt(name.c_str(), &value))
					{
						fieldInstance.SetValue((int8_t)value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Short:
				{
					int value = (int)fieldInstance.GetValue<int16_t>();
					if (ImGui::InputInt(name.c_str(), &value))
					{
						fieldInstance.SetValue((int16_t)value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Int:
				{
					int value = fieldInstance.GetValue<int32_t>();
					if (ImGui::InputInt(name.c_str(), &value))
					{
						fieldInstance.SetValue((int32_t)value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Long:
				{
					int64_t value = fieldInstance.GetValue<int64_t>();
					if (ImGui::InputScalar(name.c_str(), ImGuiDataType_S64, &value))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::UByte:
				{
					int value = (int)fieldInstance.GetValue<uint8_t>();
					if (ImGui::InputInt(name.c_str(), &value))
					{
						fieldInstance.SetValue((uint8_t)glm::max(value, 0));
						return true;
					}
					return false;
				}
				case ScriptFieldType::UShort:
				{
					int value = (int)fieldInstance.GetValue<uint16_t>();
					if (ImGui::InputInt(name.c_str(), &value))
					{
						fieldInstance.SetValue((uint16_t)glm::max(value, 0));
						return true;
					}
					return false;
				}
				case ScriptFieldType::UInt:
				{
					uint32_t value = fieldInstance.GetValue<uint32_t>();
					if (ImGui::InputScalar(name.c_str(), ImGuiDataType_U32, &value))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::ULong:
				{
					uint64_t value = fieldInstance.GetValue<uint64_t>();
					if (ImGui::InputScalar(name.c_str(), ImGuiDataType_U64, &value))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Vector2:
				{
					glm::vec2 value = fieldInstance.GetValue<glm::vec2>();
					if (ImGui::DragFloat2(name.c_str(), glm::value_ptr(value), 0.1f))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Vector3:
				{
					glm::vec3 value = fieldInstance.GetValue<glm::vec3>();
					if (ImGui::DragFloat3(name.c_str(), glm::value_ptr(value), 0.1f))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Vector4:
				{
					glm::vec4 value = fieldInstance.GetValue<glm::vec4>();
					if (ImGui::DragFloat4(name.c_str(), glm::value_ptr(value), 0.1f))
					{
						fieldInstance.SetValue(value);
						return true;
					}
					return false;
				}
				case ScriptFieldType::Entity:
				{
					uint64_t value = fieldInstance.GetValue<UUID>();
					ImGui::BeginDisabled();
					ImGui::InputScalar(name.c_str(), ImGuiDataType_U64, &value);
					ImGui::EndDisabled();
					return false;
				}
				case ScriptFieldType::None:
				default:
					ImGui::TextDisabled("%s (unsupported)", name.c_str());
					return false;
			}
		}
	}

	SceneHierarchyPanel::SceneHierarchyPanel(const Ref<Scene>& context)
	{
		SetContext(context);
	}

	void SceneHierarchyPanel::SetContext(const Ref<Scene>& context)
	{
		m_Context = context;
		m_SelectionContext = {};
	}

	SceneHierarchyPanel::Action SceneHierarchyPanel::ConsumePendingAction()
	{
		Action action = m_PendingAction;
		m_PendingAction = {};
		return action;
	}

	SceneHierarchyPanel::EditResult SceneHierarchyPanel::OnImGuiRender()
	{
		EditResult result;
		ImGui::Begin("Scene Hierarchy");

		if (m_Context)
		 {
			ImGui::TextUnformatted("Entities");
			ImGui::SameLine();
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::Button("+ Empty", ImVec2(90.0f, 0.0f)))
			{
				m_PendingAction = { ActionType::CreateEmptyEntity, 0 };
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button("Clear", ImVec2(70.0f, 0.0f)))
				m_SearchBuffer.clear();

			char searchBuffer[256];
			memset(searchBuffer, 0, sizeof(searchBuffer));
			strncpy_s(searchBuffer, sizeof(searchBuffer), m_SearchBuffer.c_str(), sizeof(searchBuffer) - 1);
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::InputTextWithHint("##SceneSearch", "Search entities...", searchBuffer, sizeof(searchBuffer)))
				m_SearchBuffer = searchBuffer;

			ImGui::Separator();

			uint32_t entityCount = 0;
			std::vector<Entity> entities;
		 	m_Context->m_Registry.each([&](auto entityID)
		 		{
					if (!m_Context->m_Registry.valid(entityID))
            		{
                		HZ_CORE_ERROR("Invalid entity found during scene creation!");
                		return;
            		}

					Entity entity{ entityID , m_Context.get() };
					if (!entity.HasComponent<TagComponent>())
						return;

					++entityCount;
					const auto& tag = entity.GetComponent<TagComponent>().Tag;
					if (!m_SearchBuffer.empty() && tag.find(m_SearchBuffer) == std::string::npos)
						return;

					entities.push_back(entity);
				});

			if (entityCount == 0)
			{
				ImGui::Spacing();
				ImGui::TextDisabled("No entities in this scene yet.");
				ImGui::TextDisabled("Use the toolbar or the + Empty button to start.");
			}
			else if (entities.empty())
			{
				ImGui::Spacing();
				ImGui::TextDisabled("No entities match the current search.");
			}
			else
			{
				for (Entity entity : entities)
				{
					const auto nodeResult = DrawEntityNode(entity);
					result.SceneChanged = result.SceneChanged || nodeResult.SceneChanged;
					result.SelectionChanged = result.SelectionChanged || nodeResult.SelectionChanged;
				}
			}

			// Right-click on blank space
			if (ImGui::BeginPopupContextWindow())
			{
				if (ImGui::MenuItem("Create Empty Entity", nullptr, false, !m_ReadOnly))
				{
					m_PendingAction = { ActionType::CreateEmptyEntity, 0 };
				}

				ImGui::EndPopup();
			}

		}
		ImGui::End();

		ImGui::Begin("Properties");
		if (m_SelectionContext)
		{
			const auto propertiesResult = DrawComponents(m_SelectionContext);
			result.SceneChanged = result.SceneChanged || propertiesResult.SceneChanged;
			result.SelectionChanged = result.SelectionChanged || propertiesResult.SelectionChanged;
		}
		else
		{
			ImGui::TextDisabled("No entity selected.");
			ImGui::Spacing();
			ImGui::TextWrapped("Select an entity in Scene Hierarchy or click one in the viewport to inspect and edit its components.");
		}

		ImGui::End();
		return result;
	}

	void SceneHierarchyPanel::SetSelectedEntity(Entity entity)
	{
		m_SelectionContext = entity;
	}

	bool SceneHierarchyPanel::DeleteSelectedEntity()
	{
		if (!m_Context || !m_SelectionContext)
			return false;

		m_Context->DestroyEntity(m_SelectionContext);
		m_SelectionContext = {};
		return true;
	}

	Entity SceneHierarchyPanel::DuplicateSelectedEntity()
	{
		if (!m_Context || !m_SelectionContext)
			return {};

		Entity duplicatedEntity = m_Context->DuplicateEntity(m_SelectionContext);
		m_SelectionContext = duplicatedEntity;
		return duplicatedEntity;
	}

	Entity SceneHierarchyPanel::CreateEmptyEntity()
	{
		if (!m_Context)
			return {};

		m_SelectionContext = m_Context->CreateEntity("Empty Entity");
		return m_SelectionContext;
	}

	SceneHierarchyPanel::EditResult SceneHierarchyPanel::DrawEntityNode(Entity entity)
	{
		EditResult result;
		if(!entity.HasComponent<TagComponent>())
			return result;
		auto& tag = entity.GetComponent<TagComponent>().Tag;
		ImGuiTreeNodeFlags flags = ((m_SelectionContext == entity) ? ImGuiTreeNodeFlags_Selected : 0) | ImGuiTreeNodeFlags_OpenOnArrow;
		flags |= ImGuiTreeNodeFlags_SpanAvailWidth;
		flags |= ImGuiTreeNodeFlags_Leaf;
		flags |= ImGuiTreeNodeFlags_NoTreePushOnOpen;
		bool opened = ImGui::TreeNodeEx((void*)(uint64_t)(uint32_t)entity, flags, tag.c_str());
		if (ImGui::IsItemClicked())
		{
			m_SelectionContext = entity;
			result.SelectionChanged = true;
		}

		bool entityDeleted = false;
		if (ImGui::BeginPopupContextItem())
		{
			if (ImGui::MenuItem("Duplicate"))
			{
				m_PendingAction = { ActionType::DuplicateEntity, entity.GetUUID() };
			}
			if (ImGui::MenuItem("Rename"))
			{
				m_SelectionContext = entity;
				result.SelectionChanged = true;
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Delete Entity"))
				m_PendingAction = { ActionType::DeleteEntity, entity.GetUUID() };

			ImGui::EndPopup();
		}

		(void)opened;

		return result;
	}

	static void DrawVec3Control(const std::string& label, glm::vec3& values, float resetValue = 0.0f, float columnWidth = 100.0f)
	{
		ImGuiIO& io = ImGui::GetIO();
		ImFont* boldFont = ImGui::GetFont();
		if (io.Fonts && !io.Fonts->Fonts.empty() && io.Fonts->Fonts[0])
			boldFont = io.Fonts->Fonts[0];

		ImGui::PushID(label.c_str());

		ImGui::Columns(2);
		ImGui::SetColumnWidth(0, columnWidth);
		ImGui::Text(label.c_str());
		ImGui::NextColumn();

		ImGui::PushMultiItemsWidths(3, ImGui::CalcItemWidth());
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ 0, 0 });

		float lineHeight = GImGui->FontSize + GImGui->Style.FramePadding.y * 2.0f;
		ImVec2 buttonSize = { lineHeight + 3.0f, lineHeight };

		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.8f, 0.1f, 0.15f, 1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.9f, 0.2f, 0.2f, 1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.8f, 0.1f, 0.15f, 1.0f });
		ImGui::PushFont(boldFont);
		if (ImGui::Button("X", buttonSize))
			values.x = resetValue;
		ImGui::PopFont();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		ImGui::DragFloat("##X", &values.x, 0.1f, 0.0f, 0.0f, "%.2f");
		ImGui::PopItemWidth();
		ImGui::SameLine();

		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.2f, 0.7f, 0.2f, 1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.3f, 0.8f, 0.3f, 1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.2f, 0.7f, 0.2f, 1.0f });
		ImGui::PushFont(boldFont);
		if (ImGui::Button("Y", buttonSize))
			values.y = resetValue;
		ImGui::PopFont();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		ImGui::DragFloat("##Y", &values.y, 0.1f, 0.0f, 0.0f, "%.2f");
		ImGui::PopItemWidth();
		ImGui::SameLine();

		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.1f, 0.25f, 0.8f, 1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.2f, 0.35f, 0.9f, 1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.1f, 0.25f, 0.8f, 1.0f });
		ImGui::PushFont(boldFont);
		if (ImGui::Button("Z", buttonSize))
			values.z = resetValue;
		ImGui::PopFont();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		ImGui::DragFloat("##Z", &values.z, 0.1f, 0.0f, 0.0f, "%.2f");
		ImGui::PopItemWidth();

		ImGui::PopStyleVar();

		ImGui::Columns(1);

		ImGui::PopID();
	}
	
	template<typename T, typename UIFunction, typename RemoveFunction>
	static void DrawComponent(const std::string& name, Entity entity, UIFunction uiFunction, RemoveFunction removeFunction)
	{
		const ImGuiTreeNodeFlags treeNodeFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowItemOverlap | ImGuiTreeNodeFlags_FramePadding;
		if (entity.HasComponent<T>())
		{
			auto& component = entity.GetComponent<T>();
			ImVec2 contentRegionAvailable = ImGui::GetContentRegionAvail();

			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ 4, 4 });
			float lineHeight = GImGui->FontSize + GImGui->Style.FramePadding.y * 2.0f;
			ImGui::Separator();
			bool open = ImGui::TreeNodeEx((void*)typeid(T).hash_code(), treeNodeFlags, name.c_str());
			ImGui::PopStyleVar(
			);
			ImGui::SameLine(contentRegionAvailable.x - lineHeight * 0.5f);
			if (ImGui::Button("+", ImVec2{ lineHeight, lineHeight }))
			{
				ImGui::OpenPopup("ComponentSettings");
			}

			bool removeComponent = false;
			if (ImGui::BeginPopup("ComponentSettings"))
			{
				if (ImGui::MenuItem("Remove component"))
					removeComponent = true;

				ImGui::EndPopup();
			}

			if (open)
			{
				uiFunction(component);
				ImGui::TreePop();
			}

			if (removeComponent)
				removeFunction();
		}
	}

	SceneHierarchyPanel::EditResult SceneHierarchyPanel::DrawComponents(Entity entity)
	{
		EditResult result;
		const bool wasEditingAtStart = m_IsEditingProperties;
		const auto startEditSession = [this, &result]()
		{
			if (!m_IsEditingProperties)
			{
				m_IsEditingProperties = true;
				result.EditSessionStarted = true;
			}
		};
		const auto commitEditSession = [this, &result]()
		{
			if (m_IsEditingProperties)
			{
				m_IsEditingProperties = false;
				result.EditSessionCommitted = true;
			}
		};
		ImGui::BeginChild("PropertiesPanelContent", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_AlwaysUseWindowPadding);

		if (entity.HasComponent<TagComponent>())
		{
			if (ImGui::CollapsingHeader("Identity", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::TextDisabled("Selected Entity");
				ImGui::SameLine();
				ImGui::TextUnformatted(entity.GetName().c_str());

				auto& tag = entity.GetComponent<TagComponent>().Tag;
				char buffer[256];
				memset(buffer, 0, sizeof(buffer));
				strncpy_s(buffer, sizeof(buffer), tag.c_str(), sizeof(buffer));
				const bool renamed = ImGui::InputText("Name", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue);
				if (renamed)
				{
					m_PendingAction = { ActionType::RenameEntity, entity.GetUUID(), std::string(buffer) };
				}
				else if (ImGui::IsItemDeactivatedAfterEdit())
				{
					const std::string editedName = buffer;
					if (editedName != tag)
						m_PendingAction = { ActionType::RenameEntity, entity.GetUUID(), editedName };
				}

				ImGui::TextDisabled("UUID: %llu", (uint64_t)entity.GetUUID());

				ImGui::BeginDisabled(m_ReadOnly);
				if (ImGui::Button("Duplicate Entity", ImVec2(130.0f, 0.0f)))
					m_PendingAction = { ActionType::DuplicateEntity, entity.GetUUID() };

				ImGui::SameLine();
				if (ImGui::Button("Delete Entity", ImVec2(120.0f, 0.0f)))
					m_PendingAction = { ActionType::DeleteEntity, entity.GetUUID() };
				ImGui::EndDisabled();

				ImGui::SameLine();
				if (ImGui::Button("Focus", ImVec2(80.0f, 0.0f)))
					m_PendingAction = { ActionType::FocusEntity, entity.GetUUID() };
			}
		}

		if (ImGui::CollapsingHeader("Add Component", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::BeginCombo("##AddComponentCombo", "Add Component"))
			{
				DisplayAddComponentEntry<CameraComponent>("Camera");
				DisplayAddComponentEntry<ScriptComponent>("Script");
				DisplayAddComponentEntry<SpriteRendererComponent>("Sprite Renderer");
				DisplayAddComponentEntry<CircleRendererComponent>("Circle Renderer");
				DisplayAddComponentEntry<MeshRendererComponent>("Mesh Renderer");
				DisplayAddComponentEntry<DirectionalLightComponent>("Directional Light");
				DisplayAddComponentEntry<PointLightComponent>("Point Light");
				DisplayAddComponentEntry<SkyboxComponent>("Skybox");
				DisplayAddComponentEntry<WaterComponent>("Water");
				DisplayAddComponentEntry<TerrainComponent>("Terrain");
				DisplayAddComponentEntry<ParticleEmitterComponent>("Particle Emitter");
				DisplayAddComponentEntry<FogComponent>("Fog");
				DisplayAddComponentEntry<PostProcessVolumeComponent>("Post Process Volume");
				DisplayAddComponentEntry<EnvironmentProbeComponent>("Environment Probe");
				DisplayAddComponentEntry<Rigidbody2DComponent>("Rigidbody 2D");
				DisplayAddComponentEntry<BoxCollider2DComponent>("Box Collider 2D");
				DisplayAddComponentEntry<CircleCollider2DComponent>("Circle Collider 2D");
				DisplayAddComponentEntry<RenderFeatureBridgeComponent>("Render Feature Bridge");
				//DisplayAddComponentEntry<TextComponent>("Text Component");

				ImGui::EndCombo();
			}
			ImGui::EndDisabled();
		}

		ImGui::SeparatorText("Components");

		DrawComponent<TransformComponent>("Transform", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::Button("Reset Transform", ImVec2(140.0f, 0.0f)))
			{
				m_PendingAction = { ActionType::ResetTransform, entity.GetUUID() };
			}

			glm::vec3 previousTranslation = component.Translation;
			glm::vec3 previousRotation = component.Rotation;
			glm::vec3 previousScale = component.Scale;

			DrawVec3Control("Translation", component.Translation);
			glm::vec3 rotation = glm::degrees(component.Rotation);
			DrawVec3Control("Rotation", rotation);
			component.Rotation = glm::radians(rotation);
			DrawVec3Control("Scale", component.Scale, 1.0f);

			if (component.Translation != previousTranslation || component.Rotation != previousRotation || component.Scale != previousScale)
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, []() {});

		DrawComponent<CameraComponent>("Camera", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			auto& camera = component.Camera;

			if (ImGui::Checkbox("Primary", &component.Primary))
			{
				startEditSession();
				result.SceneChanged = true;
			}

			const char* projectionTypeStrings[] = { "Perspective", "Orthographic" };
			const char* currentProjectionTypeString = projectionTypeStrings[(int)camera.GetProjectionType()];
			if (ImGui::BeginCombo("Projection", currentProjectionTypeString))
			{
				for (int i = 0; i < 2; i++)
				{
					bool isSelected = currentProjectionTypeString == projectionTypeStrings[i];
					if (ImGui::Selectable(projectionTypeStrings[i], isSelected))
					{
						currentProjectionTypeString = projectionTypeStrings[i];
						camera.SetProjectionType((SceneCamera::ProjectionType)i);
						startEditSession();
						result.SceneChanged = true;
					}

					if (isSelected)
						ImGui::SetItemDefaultFocus();
				}

				ImGui::EndCombo();
			}

			if (camera.GetProjectionType() == SceneCamera::ProjectionType::Perspective)
			{
				float perspectiveVerticalFov = glm::degrees(camera.GetPerspectiveVerticalFOV());
				if (ImGui::DragFloat("Vertical FOV", &perspectiveVerticalFov))
				{
					startEditSession();
					camera.SetPerspectiveVerticalFOV(glm::radians(perspectiveVerticalFov));
					result.SceneChanged = true;
				}

				float perspectiveNear = camera.GetPerspectiveNearClip();
				if (ImGui::DragFloat("Near", &perspectiveNear))
				{
					startEditSession();
					camera.SetPerspectiveNearClip(perspectiveNear);
					result.SceneChanged = true;
				}

				float perspectiveFar = camera.GetPerspectiveFarClip();
				if (ImGui::DragFloat("Far", &perspectiveFar))
				{
					startEditSession();
					camera.SetPerspectiveFarClip(perspectiveFar);
					result.SceneChanged = true;
				}
			}

			if (camera.GetProjectionType() == SceneCamera::ProjectionType::Orthographic)
			{
				float orthoSize = camera.GetOrthographicSize();
				if (ImGui::DragFloat("Size", &orthoSize))
				{
					startEditSession();
					camera.SetOrthographicSize(orthoSize);
					result.SceneChanged = true;
				}

				float orthoNear = camera.GetOrthographicNearClip();
				if (ImGui::DragFloat("Near", &orthoNear))
				{
					startEditSession();
					camera.SetOrthographicNearClip(orthoNear);
					result.SceneChanged = true;
				}

				float orthoFar = camera.GetOrthographicFarClip();
				if (ImGui::DragFloat("Far", &orthoFar))
				{
					startEditSession();
					camera.SetOrthographicFarClip(orthoFar);
					result.SceneChanged = true;
				}

				if (ImGui::Checkbox("Fixed Aspect Ratio", &component.FixedAspectRatio))
				{
					startEditSession();
					result.SceneChanged = true;
				}
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveCameraComponent, entity.GetUUID() }; });

		DrawComponent<ScriptComponent>("Script", entity, [&, entity, scene = m_Context](auto& component) mutable
		{
			ImGui::BeginDisabled(m_ReadOnly);

			std::vector<std::string> classNames;
			classNames.reserve(ScriptEngine::GetEntityClasses().size());
			for (const auto& [className, scriptClass] : ScriptEngine::GetEntityClasses())
				classNames.push_back(className);
			std::sort(classNames.begin(), classNames.end());

			const char* previewValue = component.ClassName.empty() ? "<Select Script Class>" : component.ClassName.c_str();
			if (ImGui::BeginCombo("Class", previewValue))
			{
				for (const auto& className : classNames)
				{
					const bool isSelected = component.ClassName == className;
					if (ImGui::Selectable(className.c_str(), isSelected))
					{
						component.ClassName = className;
						ScriptEngine::GetScriptFieldMap(entity).clear();
						startEditSession();
						result.SceneChanged = true;
					}

					if (isSelected)
						ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}

			char buffer[128];
			memset(buffer, 0, sizeof(buffer));
			strncpy_s(buffer, sizeof(buffer), component.ClassName.c_str(), sizeof(buffer) - 1);
			if (ImGui::InputText("Class Name", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue))
			{
				component.ClassName = buffer;
				ScriptEngine::GetScriptFieldMap(entity).clear();
				startEditSession();
				result.SceneChanged = true;
			}
			else if (ImGui::IsItemDeactivatedAfterEdit())
			{
				const std::string editedName = buffer;
				if (editedName != component.ClassName)
				{
					component.ClassName = editedName;
					ScriptEngine::GetScriptFieldMap(entity).clear();
					startEditSession();
					result.SceneChanged = true;
				}
			}

			const bool scriptClassExists = !component.ClassName.empty() && ScriptEngine::EntityClassExists(component.ClassName);
			if (!component.ClassName.empty() && !scriptClassExists)
				ImGui::TextColored(ImVec4(0.92f, 0.35f, 0.25f, 1.0f), "Class not found in loaded script assembly.");

			if (scriptClassExists)
			{
				Ref<ScriptClass> entityClass = ScriptEngine::GetEntityClass(component.ClassName);
				const auto& fields = entityClass->GetFields();
				auto& entityFields = ScriptEngine::GetScriptFieldMap(entity);

				if (!fields.empty())
					ImGui::SeparatorText("Script Fields");

				if (scene->IsRunning())
				{
					Ref<ScriptInstance> scriptInstance = ScriptEngine::GetEntityScriptInstance(entity.GetUUID());
					if (!scriptInstance)
					{
						ImGui::TextDisabled("Runtime instance not available yet.");
					}
					else
					{
						for (const auto& [name, field] : fields)
						{
							if (entityFields.find(name) == entityFields.end())
							{
								ScriptFieldInstance& fieldInstance = entityFields[name];
								fieldInstance.Field = field;
							}

							ScriptFieldInstance& fieldInstance = entityFields.at(name);
							switch (field.Type)
							{
								case ScriptFieldType::Float: fieldInstance.SetValue(scriptInstance->GetFieldValue<float>(name)); break;
								case ScriptFieldType::Double: fieldInstance.SetValue(scriptInstance->GetFieldValue<double>(name)); break;
								case ScriptFieldType::Bool: fieldInstance.SetValue(scriptInstance->GetFieldValue<bool>(name)); break;
								case ScriptFieldType::Char: fieldInstance.SetValue(scriptInstance->GetFieldValue<char>(name)); break;
								case ScriptFieldType::Byte: fieldInstance.SetValue(scriptInstance->GetFieldValue<int8_t>(name)); break;
								case ScriptFieldType::Short: fieldInstance.SetValue(scriptInstance->GetFieldValue<int16_t>(name)); break;
								case ScriptFieldType::Int: fieldInstance.SetValue(scriptInstance->GetFieldValue<int32_t>(name)); break;
								case ScriptFieldType::Long: fieldInstance.SetValue(scriptInstance->GetFieldValue<int64_t>(name)); break;
								case ScriptFieldType::UByte: fieldInstance.SetValue(scriptInstance->GetFieldValue<uint8_t>(name)); break;
								case ScriptFieldType::UShort: fieldInstance.SetValue(scriptInstance->GetFieldValue<uint16_t>(name)); break;
								case ScriptFieldType::UInt: fieldInstance.SetValue(scriptInstance->GetFieldValue<uint32_t>(name)); break;
								case ScriptFieldType::ULong: fieldInstance.SetValue(scriptInstance->GetFieldValue<uint64_t>(name)); break;
								case ScriptFieldType::Vector2: fieldInstance.SetValue(scriptInstance->GetFieldValue<glm::vec2>(name)); break;
								case ScriptFieldType::Vector3: fieldInstance.SetValue(scriptInstance->GetFieldValue<glm::vec3>(name)); break;
								case ScriptFieldType::Vector4: fieldInstance.SetValue(scriptInstance->GetFieldValue<glm::vec4>(name)); break;
								case ScriptFieldType::Entity: fieldInstance.SetValue(scriptInstance->GetFieldValue<UUID>(name)); break;
								case ScriptFieldType::None: break;
							}

							if (DrawScriptFieldEditor(name, field.Type, fieldInstance))
							{
								switch (field.Type)
								{
									case ScriptFieldType::Float: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<float>()); break;
									case ScriptFieldType::Double: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<double>()); break;
									case ScriptFieldType::Bool: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<bool>()); break;
									case ScriptFieldType::Char: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<char>()); break;
									case ScriptFieldType::Byte: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<int8_t>()); break;
									case ScriptFieldType::Short: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<int16_t>()); break;
									case ScriptFieldType::Int: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<int32_t>()); break;
									case ScriptFieldType::Long: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<int64_t>()); break;
									case ScriptFieldType::UByte: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<uint8_t>()); break;
									case ScriptFieldType::UShort: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<uint16_t>()); break;
									case ScriptFieldType::UInt: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<uint32_t>()); break;
									case ScriptFieldType::ULong: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<uint64_t>()); break;
									case ScriptFieldType::Vector2: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<glm::vec2>()); break;
									case ScriptFieldType::Vector3: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<glm::vec3>()); break;
									case ScriptFieldType::Vector4: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<glm::vec4>()); break;
									case ScriptFieldType::Entity: scriptInstance->SetFieldValue(name, fieldInstance.GetValue<UUID>()); break;
									case ScriptFieldType::None: break;
								}
								startEditSession();
								result.SceneChanged = true;
							}
						}
					}
				}
				else
				{
					for (const auto& [name, field] : fields)
					{
						if (entityFields.find(name) == entityFields.end())
						{
							ScriptFieldInstance& fieldInstance = entityFields[name];
							fieldInstance.Field = field;
						}

						ScriptFieldInstance& fieldInstance = entityFields.at(name);
						fieldInstance.Field = field;
						if (DrawScriptFieldEditor(name, field.Type, fieldInstance))
						{
							startEditSession();
							result.SceneChanged = true;
						}
					}
				}
			}

			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveScriptComponent, entity.GetUUID() }; });

		DrawComponent<SpriteRendererComponent>("Sprite Renderer", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::ColorEdit4("Color", glm::value_ptr(component.Color)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			
			ImGui::Button("Texture", ImVec2(100.0f, 0.0f));
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path texturePath(path);
					if (IsTextureFilePath(texturePath))
						m_PendingAction = { ActionType::AssignSpriteTexture, entity.GetUUID(), texturePath.generic_string() };
					else
						HZ_WARN("Could not load texture {0}", texturePath.filename().string());
				}
				ImGui::EndDragDropTarget();
			}
			if (component.Texture)
			{
				ImGui::SameLine();
				ImGui::TextDisabled("%s", "Assigned");
				ImGui::SameLine();
				if (ImGui::SmallButton("Clear"))
				{
					m_PendingAction = { ActionType::ClearSpriteTexture, entity.GetUUID() };
				}
			}
			else
			{
				ImGui::SameLine();
				ImGui::TextDisabled("%s", "Drop a texture here");
			}

			if (ImGui::DragFloat("Tiling Factor", &component.TilingFactor, 0.1f, 0.0f, 100.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveSpriteRendererComponent, entity.GetUUID() }; });

		DrawComponent<CircleRendererComponent>("Circle Renderer", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::ColorEdit4("Color", glm::value_ptr(component.Color)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Thickness", &component.Thickness, 0.025f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Fade", &component.Fade, 0.00025f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveCircleRendererComponent, entity.GetUUID() }; });

		DrawComponent<MeshRendererComponent>("Mesh Renderer", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			SceneHierarchyPanel::Action updateAction;
			updateAction.Type = ActionType::UpdateMeshRenderer;
			updateAction.TargetEntityID = entity.GetUUID();
			updateAction.StringValue = component.MeshAsset;
			updateAction.SecondaryStringValue = component.MaterialAsset;
			updateAction.TertiaryStringValue = component.AlbedoTextureAsset;
			updateAction.QuaternaryStringValue = component.NormalTextureAsset;
			updateAction.QuintaryStringValue = component.SpecularTextureAsset;
			updateAction.ColorValue = component.TintColor;
			updateAction.SecondaryColorValue = glm::vec4(component.Reflectivity, component.ShineDamper, component.EnvironmentStrength, 1.0f);
			updateAction.BoolValues[0] = component.CastShadows;
			updateAction.BoolValues[1] = component.ReceiveShadows;
			updateAction.BoolValues[2] = component.Transparent;
			updateAction.BoolValues[3] = component.FakeLighting;
			updateAction.BoolValues[4] = component.UseTexture;
			updateAction.BoolValues[5] = component.UseNormalMap;
			updateAction.BoolValues[6] = component.UseSpecularMap;

			bool changed = false;
			if (ImGui::ColorEdit4("Tint", glm::value_ptr(updateAction.ColorValue)))
				changed = true;

			char meshBuffer[256];
			memset(meshBuffer, 0, sizeof(meshBuffer));
			strncpy_s(meshBuffer, sizeof(meshBuffer), component.MeshAsset.c_str(), sizeof(meshBuffer) - 1);
			const bool meshSubmitted = ImGui::InputText("Mesh Asset", meshBuffer, sizeof(meshBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (meshSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				updateAction.StringValue = meshBuffer;
				changed = changed || updateAction.StringValue != component.MeshAsset;
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path meshPath(path);
					if (meshPath.extension() == ".obj")
					{
						updateAction.StringValue = meshPath.generic_string();
						changed = true;
					}
				}
				ImGui::EndDragDropTarget();
			}

			char materialBuffer[256];
			memset(materialBuffer, 0, sizeof(materialBuffer));
			strncpy_s(materialBuffer, sizeof(materialBuffer), component.MaterialAsset.c_str(), sizeof(materialBuffer) - 1);
			const bool materialSubmitted = ImGui::InputText("Material Asset", materialBuffer, sizeof(materialBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (materialSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				updateAction.SecondaryStringValue = materialBuffer;
				changed = changed || updateAction.SecondaryStringValue != component.MaterialAsset;
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path materialPath(path);
					if (materialPath.extension() == ".mat")
					{
						updateAction.SecondaryStringValue = materialPath.generic_string();
						changed = true;
					}
				}
				ImGui::EndDragDropTarget();
			}

			char albedoBuffer[256];
			memset(albedoBuffer, 0, sizeof(albedoBuffer));
			strncpy_s(albedoBuffer, sizeof(albedoBuffer), component.AlbedoTextureAsset.c_str(), sizeof(albedoBuffer) - 1);
			const bool albedoSubmitted = ImGui::InputText("Albedo Texture", albedoBuffer, sizeof(albedoBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (albedoSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				updateAction.TertiaryStringValue = albedoBuffer;
				changed = changed || updateAction.TertiaryStringValue != component.AlbedoTextureAsset;
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path texturePath(path);
					if (IsTextureFilePath(texturePath))
					{
						updateAction.TertiaryStringValue = texturePath.generic_string();
						changed = true;
					}
				}
				ImGui::EndDragDropTarget();
			}

			char normalBuffer[256];
			memset(normalBuffer, 0, sizeof(normalBuffer));
			strncpy_s(normalBuffer, sizeof(normalBuffer), component.NormalTextureAsset.c_str(), sizeof(normalBuffer) - 1);
			const bool normalSubmitted = ImGui::InputText("Normal Texture", normalBuffer, sizeof(normalBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (normalSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				updateAction.QuaternaryStringValue = normalBuffer;
				changed = changed || updateAction.QuaternaryStringValue != component.NormalTextureAsset;
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path texturePath(path);
					if (IsTextureFilePath(texturePath))
					{
						updateAction.QuaternaryStringValue = texturePath.generic_string();
						changed = true;
					}
				}
				ImGui::EndDragDropTarget();
			}

			char specularBuffer[256];
			memset(specularBuffer, 0, sizeof(specularBuffer));
			strncpy_s(specularBuffer, sizeof(specularBuffer), component.SpecularTextureAsset.c_str(), sizeof(specularBuffer) - 1);
			const bool specularSubmitted = ImGui::InputText("Specular Texture", specularBuffer, sizeof(specularBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (specularSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				updateAction.QuintaryStringValue = specularBuffer;
				changed = changed || updateAction.QuintaryStringValue != component.SpecularTextureAsset;
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path texturePath(path);
					if (IsTextureFilePath(texturePath))
					{
						updateAction.QuintaryStringValue = texturePath.generic_string();
						changed = true;
					}
				}
				ImGui::EndDragDropTarget();
			}

			if (ImGui::Checkbox("Cast Shadows", &updateAction.BoolValues[0]))
				changed = true;
			if (ImGui::Checkbox("Receive Shadows", &updateAction.BoolValues[1]))
				changed = true;
			if (ImGui::Checkbox("Transparent", &updateAction.BoolValues[2]))
				changed = true;
			if (ImGui::Checkbox("Fake Lighting", &updateAction.BoolValues[3]))
				changed = true;
			if (ImGui::Checkbox("Use Albedo Texture", &updateAction.BoolValues[4]))
				changed = true;
			if (ImGui::Checkbox("Use Normal Map", &updateAction.BoolValues[5]))
				changed = true;
			if (ImGui::Checkbox("Use Specular Map", &updateAction.BoolValues[6]))
				changed = true;

			float reflectivity = component.Reflectivity;
			if (ImGui::DragFloat("Reflectivity", &reflectivity, 0.01f, 0.0f, 4.0f))
			{
				updateAction.SecondaryFloatValue = reflectivity;
				changed = true;
			}
			else
				updateAction.SecondaryFloatValue = component.Reflectivity;

			float shine = component.ShineDamper;
			if (ImGui::DragFloat("Shine Damper", &shine, 0.25f, 1.0f, 128.0f))
			{
				updateAction.TertiaryFloatValue = shine;
				changed = true;
			}
			else
				updateAction.TertiaryFloatValue = component.ShineDamper;

			float environmentStrength = component.EnvironmentStrength;
			if (ImGui::DragFloat("Environment Strength", &environmentStrength, 0.01f, 0.0f, 2.0f))
			{
				updateAction.QuaternaryFloatValue = environmentStrength;
				changed = true;
			}
			else
				updateAction.QuaternaryFloatValue = component.EnvironmentStrength;

			if (changed)
				m_PendingAction = updateAction;

			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveMeshRendererComponent, entity.GetUUID() }; });

		DrawComponent<DirectionalLightComponent>("Directional Light", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::DragFloat3("Direction", glm::value_ptr(component.Direction), 0.05f, -1.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("Color", glm::value_ptr(component.Color)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Intensity", &component.Intensity, 0.05f, 0.0f, 10.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::Checkbox("Cast Shadows", &component.CastShadows))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Shadow Distance", &component.ShadowDistance, 0.25f, 1.0f, 500.0f))
			{
				component.ShadowDistance = glm::max(component.ShadowDistance, 1.0f);
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Shadow Bias", &component.ShadowBias, 0.0001f, 0.0f, 0.05f, "%.4f"))
			{
				component.ShadowBias = glm::max(component.ShadowBias, 0.0f);
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Shadow Normal Bias", &component.ShadowNormalBias, 0.0001f, 0.0f, 0.05f, "%.4f"))
			{
				component.ShadowNormalBias = glm::max(component.ShadowNormalBias, 0.0f);
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Shadow Softness", &component.ShadowSoftness, 0.05f, 0.0f, 4.0f))
			{
				component.ShadowSoftness = glm::max(component.ShadowSoftness, 0.0f);
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragInt("Shadow PCF Samples", &component.ShadowPCFSamples, 1.0f, 1, 16))
			{
				component.ShadowPCFSamples = glm::clamp(component.ShadowPCFSamples, 1, 16);
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveDirectionalLightComponent, entity.GetUUID() }; });

		DrawComponent<PointLightComponent>("Point Light", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::ColorEdit4("Color", glm::value_ptr(component.Color)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Intensity", &component.Intensity, 0.05f, 0.0f, 10.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Range", &component.Range, 0.1f, 0.1f, 100.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemovePointLightComponent, entity.GetUUID() }; });

		DrawComponent<SkyboxComponent>("Skybox", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			SceneHierarchyPanel::Action updateAction;
			updateAction.Type = ActionType::UpdateSkybox;
			updateAction.TargetEntityID = entity.GetUUID();
			updateAction.StringValue = component.CubemapAsset;
			updateAction.FloatValue = component.Exposure;
			updateAction.SecondaryFloatValue = component.Rotation;
			updateAction.TertiaryFloatValue = component.DayNightBlend;
			bool changed = false;

			char cubemapBuffer[256];
			memset(cubemapBuffer, 0, sizeof(cubemapBuffer));
			strncpy_s(cubemapBuffer, sizeof(cubemapBuffer), component.CubemapAsset.c_str(), sizeof(cubemapBuffer) - 1);
			const bool cubemapSubmitted = ImGui::InputText("Cubemap Asset", cubemapBuffer, sizeof(cubemapBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (cubemapSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				updateAction.StringValue = cubemapBuffer;
				changed = changed || updateAction.StringValue != component.CubemapAsset;
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path cubemapPath(path);
					if (cubemapPath.extension() == ".png" || cubemapPath.extension() == ".jpg" || cubemapPath.extension() == ".jpeg")
					{
						updateAction.StringValue = cubemapPath.parent_path().generic_string();
						changed = true;
					}
				}
				ImGui::EndDragDropTarget();
			}
			if (ImGui::DragFloat("Exposure", &updateAction.FloatValue, 0.05f, 0.0f, 10.0f))
				changed = true;
			if (ImGui::DragFloat("Rotation", &updateAction.SecondaryFloatValue, 0.01f, -6.28f, 6.28f))
				changed = true;
			if (ImGui::DragFloat("Day/Night Blend", &updateAction.TertiaryFloatValue, 0.01f, 0.0f, 1.0f))
				changed = true;
			if (ImGui::ColorEdit3("Zenith", glm::value_ptr(component.ZenithColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit3("Horizon", glm::value_ptr(component.HorizonColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit3("Ground", glm::value_ptr(component.GroundColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit3("Fog Color", glm::value_ptr(component.FogColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}

			if (changed)
				m_PendingAction = updateAction;

			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveSkyboxComponent, entity.GetUUID() }; });

		DrawComponent<WaterComponent>("Water", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::DragFloat2("Size", glm::value_ptr(component.Size), 0.1f, 0.1f, 512.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Height", &component.Height, 0.05f, -32.0f, 32.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Wave Strength", &component.WaveStrength, 0.001f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Wave Speed", &component.WaveSpeed, 0.005f, 0.0f, 4.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Reflectivity", &component.Reflectivity, 0.01f, 0.0f, 4.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Fresnel Power", &component.FresnelPower, 0.05f, 0.1f, 12.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("Shallow Color", glm::value_ptr(component.ShallowColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("Deep Color", glm::value_ptr(component.DeepColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}

			char dudvBuffer[256];
			memset(dudvBuffer, 0, sizeof(dudvBuffer));
			strncpy_s(dudvBuffer, sizeof(dudvBuffer), component.DUDVMapAsset.c_str(), sizeof(dudvBuffer) - 1);
			const bool dudvSubmitted = ImGui::InputText("DUDV Map", dudvBuffer, sizeof(dudvBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (dudvSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				const std::string updatedPath = dudvBuffer;
				if (updatedPath != component.DUDVMapAsset)
				{
					component.DUDVMapAsset = updatedPath;
					startEditSession();
					result.SceneChanged = true;
				}
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path dudvPath(path);
					if (IsTextureFilePath(dudvPath) && dudvPath.generic_string() != component.DUDVMapAsset)
					{
						component.DUDVMapAsset = dudvPath.generic_string();
						startEditSession();
						result.SceneChanged = true;
					}
				}
				ImGui::EndDragDropTarget();
			}

			char normalBuffer[256];
			memset(normalBuffer, 0, sizeof(normalBuffer));
			strncpy_s(normalBuffer, sizeof(normalBuffer), component.NormalMapAsset.c_str(), sizeof(normalBuffer) - 1);
			const bool normalSubmitted = ImGui::InputText("Normal Map", normalBuffer, sizeof(normalBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
			if (normalSubmitted || ImGui::IsItemDeactivatedAfterEdit())
			{
				const std::string updatedPath = normalBuffer;
				if (updatedPath != component.NormalMapAsset)
				{
					component.NormalMapAsset = updatedPath;
					startEditSession();
					result.SceneChanged = true;
				}
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
				{
					const wchar_t* path = (const wchar_t*)payload->Data;
					std::filesystem::path normalPath(path);
					if (IsTextureFilePath(normalPath) && normalPath.generic_string() != component.NormalMapAsset)
					{
						component.NormalMapAsset = normalPath.generic_string();
						startEditSession();
						result.SceneChanged = true;
					}
				}
				ImGui::EndDragDropTarget();
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveWaterComponent, entity.GetUUID() }; });

		DrawComponent<TerrainComponent>("Terrain", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			auto updateAssetPath = [&](const char* label, std::string& assetPath)
			{
				char buffer[256];
				memset(buffer, 0, sizeof(buffer));
				strncpy_s(buffer, sizeof(buffer), assetPath.c_str(), sizeof(buffer) - 1);
				const bool submitted = ImGui::InputText(label, buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue);
				if (submitted || ImGui::IsItemDeactivatedAfterEdit())
				{
					const std::string updatedPath = buffer;
					if (updatedPath != assetPath)
					{
						assetPath = updatedPath;
						startEditSession();
						result.SceneChanged = true;
					}
				}
				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
					{
						const wchar_t* path = (const wchar_t*)payload->Data;
						std::filesystem::path droppedPath(path);
						if (IsTextureFilePath(droppedPath) && droppedPath.generic_string() != assetPath)
						{
							assetPath = droppedPath.generic_string();
							startEditSession();
							result.SceneChanged = true;
						}
					}
					ImGui::EndDragDropTarget();
				}
			};

			if (ImGui::DragFloat2("World Size", glm::value_ptr(component.WorldSize), 0.25f, 1.0f, 1024.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat2("Height Range", glm::value_ptr(component.HeightRange), 0.05f, -128.0f, 128.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Tiling", &component.Tiling, 0.1f, 0.1f, 128.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("Tint", glm::value_ptr(component.TintColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			updateAssetPath("Heightmap", component.HeightmapAsset);
			updateAssetPath("Blend Map", component.BlendMapAsset);
			updateAssetPath("Background", component.BackgroundTextureAsset);
			updateAssetPath("Layer R", component.RTextureAsset);
			updateAssetPath("Layer G", component.GTextureAsset);
			updateAssetPath("Layer B", component.BTextureAsset);
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveTerrainComponent, entity.GetUUID() }; });

		DrawComponent<ParticleEmitterComponent>("Particle Emitter", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::DragFloat("Spawn Rate", &component.SpawnRate, 0.1f, 0.0f, 512.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Lifetime", &component.Lifetime, 0.01f, 0.05f, 20.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat3("Velocity", glm::value_ptr(component.Velocity), 0.05f, -20.0f, 20.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("Start Color", glm::value_ptr(component.StartColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("End Color", glm::value_ptr(component.EndColor)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveParticleEmitterComponent, entity.GetUUID() }; });

		DrawComponent<FogComponent>("Fog", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::Checkbox("Enabled", &component.Enabled))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::ColorEdit4("Color", glm::value_ptr(component.Color)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Density", &component.Density, 0.0005f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Gradient", &component.Gradient, 0.01f, 0.1f, 8.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveFogComponent, entity.GetUUID() }; });

		DrawComponent<PostProcessVolumeComponent>("Post Process Volume", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::Checkbox("Enable HDR", &component.EnableHDR))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::Checkbox("Enable Bloom", &component.EnableBloom))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Exposure", &component.Exposure, 0.01f, 0.0f, 8.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Bloom Intensity", &component.BloomIntensity, 0.01f, 0.0f, 4.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemovePostProcessVolumeComponent, entity.GetUUID() }; });

		DrawComponent<EnvironmentProbeComponent>("Environment Probe", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			char cubemapBuffer[256];
			memset(cubemapBuffer, 0, sizeof(cubemapBuffer));
			strncpy_s(cubemapBuffer, sizeof(cubemapBuffer), component.CubemapAsset.c_str(), sizeof(cubemapBuffer) - 1);
			if (ImGui::InputText("Cubemap", cubemapBuffer, sizeof(cubemapBuffer), ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit())
			{
				component.CubemapAsset = cubemapBuffer;
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Intensity", &component.Intensity, 0.01f, 0.0f, 4.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Radius", &component.Radius, 0.1f, 0.1f, 512.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::Checkbox("Infinite", &component.Infinite))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveEnvironmentProbeComponent, entity.GetUUID() }; });

		DrawComponent<Rigidbody2DComponent>("Rigidbody 2D", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			const char* bodyTypeStrings[] = { "Static", "Dynamic", "Kinematic"};
			const char* currentBodyTypeString = bodyTypeStrings[(int)component.Type];
			if (ImGui::BeginCombo("Body Type", currentBodyTypeString))
			{
				for (int i = 0; i < 3; i++)
				{
					bool isSelected = currentBodyTypeString == bodyTypeStrings[i];
					if (ImGui::Selectable(bodyTypeStrings[i], isSelected))
					{
						currentBodyTypeString = bodyTypeStrings[i];
						component.Type = (Rigidbody2DComponent::BodyType)i;
						startEditSession();
						result.SceneChanged = true;
					}

					if (isSelected)
						ImGui::SetItemDefaultFocus();
				}

				ImGui::EndCombo();
			}

			if (ImGui::Checkbox("Fixed Rotation", &component.FixedRotation))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveRigidbody2DComponent, entity.GetUUID() }; });

		DrawComponent<BoxCollider2DComponent>("Box Collider 2D", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::DragFloat2("Offset", glm::value_ptr(component.Offset)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat2("Size", glm::value_ptr(component.Size)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Density", &component.Density, 0.01f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Friction", &component.Friction, 0.01f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Restitution", &component.Restitution, 0.01f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Restitution Threshold", &component.RestitutionThreshold, 0.01f, 0.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveBoxCollider2DComponent, entity.GetUUID() }; });

		DrawComponent<CircleCollider2DComponent>("Circle Collider 2D", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			if (ImGui::DragFloat2("Offset", glm::value_ptr(component.Offset)))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Radius", &component.Radius))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Density", &component.Density, 0.01f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Friction", &component.Friction, 0.01f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Restitution", &component.Restitution, 0.01f, 0.0f, 1.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			if (ImGui::DragFloat("Restitution Threshold", &component.RestitutionThreshold, 0.01f, 0.0f))
			{
				startEditSession();
				result.SceneChanged = true;
			}
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveCircleCollider2DComponent, entity.GetUUID() }; });

		DrawComponent<RenderFeatureBridgeComponent>("Render Feature Bridge", entity, [&](auto& component)
		{
			ImGui::BeginDisabled(m_ReadOnly);
			bool bridgeChanged = false;
			bridgeChanged = ImGui::Checkbox("Enable Shadows", &component.EnableShadows) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Bloom", &component.EnableBloom) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Skybox", &component.EnableSkybox) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Water", &component.EnableWater) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Fog", &component.EnableFog) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Terrain", &component.EnableTerrain) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Particles", &component.EnableParticles) || bridgeChanged;
			bridgeChanged = ImGui::Checkbox("Enable Environment", &component.EnableEnvironment) || bridgeChanged;

			char buffer[256];
			memset(buffer, 0, sizeof(buffer));
			strncpy_s(buffer, sizeof(buffer), component.ExternalProfile.c_str(), sizeof(buffer) - 1);
			const bool profileSubmitted = ImGui::InputText("External Profile", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue);
			const bool profileDeactivated = ImGui::IsItemDeactivatedAfterEdit();
			if (profileSubmitted || profileDeactivated || bridgeChanged)
			{
				Action updateAction;
				updateAction.Type = ActionType::UpdateRenderFeatureBridge;
				updateAction.TargetEntityID = entity.GetUUID();
				updateAction.StringValue = std::string(buffer);
				updateAction.BoolValues[0] = component.EnableShadows;
				updateAction.BoolValues[1] = component.EnableBloom;
				updateAction.BoolValues[2] = component.EnableSkybox;
				updateAction.BoolValues[3] = component.EnableWater;
				updateAction.SecondaryFloatValue = component.EnableFog ? 1.0f : 0.0f;
				updateAction.TertiaryFloatValue = component.EnableTerrain ? 1.0f : 0.0f;
				updateAction.QuaternaryFloatValue = component.EnableParticles ? 1.0f : 0.0f;
				updateAction.IntValue = component.EnableEnvironment ? 1 : 0;
				m_PendingAction = updateAction;
			}

			ImGui::TextDisabled("Bridge this entity to future opengl_3D render features.");
			ImGui::EndDisabled();
		}, [this, entity]() { m_PendingAction = { ActionType::RemoveRenderFeatureBridgeComponent, entity.GetUUID() }; });

		// DrawComponent<TextComponent>("Text Renderer", entity, [](auto& component)
		// {
		// 	ImGui::InputTextMultiline("Text String", &component.TextString);
		// 	ImGui::ColorEdit4("Color", glm::value_ptr(component.Color));
		// 	ImGui::DragFloat("Kerning", &component.Kerning, 0.025f);
		// 	ImGui::DragFloat("Line Spacing", &component.LineSpacing, 0.025f);
		// });

		ImGui::EndChild();
		const bool isEditingNow = IsPropertyEditingActive();
		if (!wasEditingAtStart && isEditingNow)
			startEditSession();
		else if (wasEditingAtStart && !isEditingNow)
			commitEditSession();
		return result;
	}
	
	template<typename T>
	void SceneHierarchyPanel::DisplayAddComponentEntry(const std::string& entryName) {
		if (!m_SelectionContext.HasComponent<T>())
		{
			if (ImGui::MenuItem(entryName.c_str()))
			{
				if constexpr (std::is_same_v<T, CameraComponent>)
					m_PendingAction = { ActionType::AddCameraComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, ScriptComponent>)
					m_PendingAction = { ActionType::AddScriptComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, SpriteRendererComponent>)
					m_PendingAction = { ActionType::AddSpriteRendererComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, CircleRendererComponent>)
					m_PendingAction = { ActionType::AddCircleRendererComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, MeshRendererComponent>)
					m_PendingAction = { ActionType::AddMeshRendererComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, DirectionalLightComponent>)
					m_PendingAction = { ActionType::AddDirectionalLightComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, PointLightComponent>)
					m_PendingAction = { ActionType::AddPointLightComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, SkyboxComponent>)
					m_PendingAction = { ActionType::AddSkyboxComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, WaterComponent>)
					m_PendingAction = { ActionType::AddWaterComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, TerrainComponent>)
					m_PendingAction = { ActionType::AddTerrainComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, ParticleEmitterComponent>)
					m_PendingAction = { ActionType::AddParticleEmitterComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, FogComponent>)
					m_PendingAction = { ActionType::AddFogComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, PostProcessVolumeComponent>)
					m_PendingAction = { ActionType::AddPostProcessVolumeComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, EnvironmentProbeComponent>)
					m_PendingAction = { ActionType::AddEnvironmentProbeComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, Rigidbody2DComponent>)
					m_PendingAction = { ActionType::AddRigidbody2DComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, BoxCollider2DComponent>)
					m_PendingAction = { ActionType::AddBoxCollider2DComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, CircleCollider2DComponent>)
					m_PendingAction = { ActionType::AddCircleCollider2DComponent, m_SelectionContext.GetUUID() };
				else if constexpr (std::is_same_v<T, RenderFeatureBridgeComponent>)
					m_PendingAction = { ActionType::AddRenderFeatureBridgeComponent, m_SelectionContext.GetUUID() };

				ImGui::CloseCurrentPopup();
			}
		}
	}

}
