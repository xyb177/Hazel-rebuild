#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Core/UUID.h"
#include "Hazel/Scene/Scene.h"
#include "Hazel/Scene/Entity.h"

namespace Hazel {

	class SceneHierarchyPanel
	{
	public:
		enum class ActionType
		{
			None = 0,
			CreateEmptyEntity,
			DeleteEntity,
			DuplicateEntity,
			FocusEntity,
			RenameEntity,
			ResetTransform,
			AssignSpriteTexture,
			ClearSpriteTexture,
			UpdateMeshRenderer,
			UpdateSkybox,
			UpdateRenderFeatureBridge,
			AddCameraComponent,
			AddScriptComponent,
			AddSpriteRendererComponent,
			AddCircleRendererComponent,
			AddMeshRendererComponent,
			AddDirectionalLightComponent,
			AddPointLightComponent,
			AddSkyboxComponent,
			AddRigidbody2DComponent,
			AddBoxCollider2DComponent,
			AddCircleCollider2DComponent,
			AddRenderFeatureBridgeComponent,
			RemoveCameraComponent,
			RemoveScriptComponent,
			RemoveSpriteRendererComponent,
			RemoveCircleRendererComponent,
			RemoveMeshRendererComponent,
			RemoveDirectionalLightComponent,
			RemovePointLightComponent,
			RemoveSkyboxComponent,
			RemoveRigidbody2DComponent,
			RemoveBoxCollider2DComponent,
			RemoveCircleCollider2DComponent,
			RemoveRenderFeatureBridgeComponent
		};

		struct Action
		{
			ActionType Type = ActionType::None;
			UUID TargetEntityID = 0;
			std::string StringValue;
			std::string SecondaryStringValue;
			glm::vec4 ColorValue = glm::vec4(1.0f);
			float FloatValue = 0.0f;
			bool BoolValues[4] = { false, false, false, false };
		};

		struct EditResult
		{
			bool SceneChanged = false;
			bool SelectionChanged = false;
			bool EditSessionStarted = false;
			bool EditSessionCommitted = false;
		};

		SceneHierarchyPanel() = default;
		SceneHierarchyPanel(const Ref<Scene>& scene);

		void SetContext(const Ref<Scene>& scene);
		void SetReadOnly(bool readOnly) { m_ReadOnly = readOnly; }
		bool IsReadOnly() const { return m_ReadOnly; }

		EditResult OnImGuiRender();
		Action ConsumePendingAction();
		void ClearSelection() { m_SelectionContext = {}; }
		bool DeleteSelectedEntity();
		Entity DuplicateSelectedEntity();
		Entity CreateEmptyEntity();
		bool HasSelection() const { return (bool)m_SelectionContext; }

		Entity GetSelectedEntity() const { return m_SelectionContext; }
		void SetSelectedEntity(Entity entity);
	private:
		template<typename T>
		void DisplayAddComponentEntry(const std::string& entryName);
	
		EditResult DrawEntityNode(Entity entity);
		EditResult DrawComponents(Entity entity);
	private:
		Ref<Scene> m_Context;
		Entity m_SelectionContext;
		std::string m_SearchBuffer;
		Action m_PendingAction;
		bool m_IsEditingProperties = false;
		bool m_ReadOnly = false;
	};

}
