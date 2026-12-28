using GameEngine;
using System;

namespace Sandbox
{
    public class Player : Entity
    {
        private TransformComponent m_Transform;
        private Rigidbody2DComponent m_Rigidbody;
        private SpriteAnimationComponent m_SpriteAnimation;

        public float Speed;
        public float Time = 0.0f;

        void OnCreate()
        {
            Console.WriteLine($"Player.OnCreate - {ID}");

            m_Transform = GetComponent<TransformComponent>();
            m_Rigidbody = GetComponent<Rigidbody2DComponent>();
            m_SpriteAnimation = GetComponent<SpriteAnimationComponent>();
        }

        void OnUpdate(float ts)
        {
            Time += ts;

            float speed = Speed;
            Vector3 velocity = Vector3.Zero;

            if (Input.IsKeyDown(KeyCode.W))
                velocity.Y = 1.0f;
            else if (Input.IsKeyDown(KeyCode.S))
                velocity.Y = -1.0f;
            if (Input.IsKeyDown(KeyCode.A))
                velocity.X = -1.0f;
            else if (Input.IsKeyDown(KeyCode.D))
                velocity.X = 1.0f;

            bool moving = velocity.X != 0.0f || velocity.Y != 0.0f;
            m_SpriteAnimation.Playing = moving;


            if (velocity.X < 0.0f) m_SpriteAnimation.Row = 2; // left
            else if (velocity.X > 0.0f) m_SpriteAnimation.Row = 1; // right
            else if (velocity.Y < 0.0f) m_SpriteAnimation.Row = 3; // down
            else if (velocity.Y > 0.0f) m_SpriteAnimation.Row = 0; // up

            Entity cameraEntity = FindEntityByName("Camera");
            if (cameraEntity != null)
            {
                Camera camera = cameraEntity.As<Camera>();

                if (Input.IsKeyDown(KeyCode.Q))
                    camera.DistanceFromPlayer += speed * 2.0f * ts;
                else if (Input.IsKeyDown(KeyCode.E))
                    camera.DistanceFromPlayer -= speed * 2.0f * ts;
            }

            m_Rigidbody.LinearVelocity = velocity.XY * Speed;

            //velocity *= speed * ts;

            //m_Rigidbody.ApplyLinearImpulse(velocity.XY, true);
        }
    }
}
