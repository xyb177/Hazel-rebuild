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
			AddWaterComponent,
			AddTerrainComponent,
			AddParticleEmitterComponent,
			AddFogComponent,
			AddPostProcessVolumeComponent,
			AddEnvironmentProbeComponent,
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
			RemoveWaterComponent,
			RemoveTerrainComponent,
			RemoveParticleEmitterComponent,
			RemoveFogComponent,
			RemovePostProcessVolumeComponent,
			RemoveEnvironmentProbeComponent,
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
			std::string TertiaryStringValue;
			std::string QuaternaryStringValue;
			std::string QuintaryStringValue;
			glm::vec4 ColorValue = glm::vec4(1.0f);
			glm::vec4 SecondaryColorValue = glm::vec4(1.0f);
			glm::vec2 Vec2Value = glm::vec2(0.0f);
			glm::vec2 SecondaryVec2Value = glm::vec2(0.0f);
			glm::vec3 Vec3Value = glm::vec3(0.0f);
			glm::vec3 SecondaryVec3Value = glm::vec3(0.0f);
			float FloatValue = 0.0f;
			float SecondaryFloatValue = 0.0f;
			float TertiaryFloatValue = 0.0f;
			float QuaternaryFloatValue = 0.0f;
			int IntValue = 0;
			bool BoolValues[7] = { false, false, false, false, false, false, false };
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
