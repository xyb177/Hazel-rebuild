using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

using Hazel;

namespace Sandbox
{
	public class Player : Entity
	{
		private TransformComponent m_Transform;
		private Rigidbody2DComponent m_Rigidbody;
		private Vector3 m_StartPosition;

		public float Speed;
		public float Time = 0.0f;
		public bool AutoMove = true;
		public float MoveRadius = 1.5f;

		void OnCreate()
		{
			Console.WriteLine($"Player.OnCreate - {ID}");

			m_Transform = GetComponent<TransformComponent>();
			m_Rigidbody = GetComponent<Rigidbody2DComponent>();
			if (m_Transform != null)
				m_StartPosition = m_Transform.Translation;
		}

		void OnUpdate(float ts)
		{
			Time += ts;
			if (m_Transform == null)
				return;

			float speed = Speed <= 0.0f ? 1.0f : Speed;
			Vector3 inputDirection = Vector3.Zero;

			if (Input.IsKeyDown(KeyCode.W) || Input.IsKeyDown(KeyCode.Up))
				inputDirection.Y = 1.0f;
			else if (Input.IsKeyDown(KeyCode.S) || Input.IsKeyDown(KeyCode.Down))
				inputDirection.Y = -1.0f;

			if (Input.IsKeyDown(KeyCode.A) || Input.IsKeyDown(KeyCode.Left))
				inputDirection.X = -1.0f;
			else if (Input.IsKeyDown(KeyCode.D) || Input.IsKeyDown(KeyCode.Right))
				inputDirection.X = 1.0f;

			Entity cameraEntity = FindEntityByName("Main Camera");
			if (cameraEntity == null)
				cameraEntity = FindEntityByName("Camera");

			if (cameraEntity != null)
			{
				Camera camera = cameraEntity.As<Camera>();

				if (camera != null)
				{
					if (Input.IsKeyDown(KeyCode.Q))
						camera.DistanceFromPlayer += speed * ts;
					else if (Input.IsKeyDown(KeyCode.E))
						camera.DistanceFromPlayer -= speed * ts;
				}
			}

			bool hasManualInput = inputDirection.X != 0.0f || inputDirection.Y != 0.0f;
			if (hasManualInput)
			{
				Vector3 translation = m_Transform.Translation;
				translation += inputDirection * speed * ts;
				m_Transform.Translation = translation;

				if (m_Rigidbody != null)
					m_Rigidbody.ApplyLinearImpulse((inputDirection * speed).XY, true);
				return;
			}

			if (AutoMove)
			{
				Vector3 translation = m_StartPosition;
				translation.X += (float)Math.Sin(Time * speed) * MoveRadius;
				translation.Y += (float)Math.Cos(Time * speed) * MoveRadius * 0.35f;
				m_Transform.Translation = translation;
			}
		}

	}
}
