
namespace GameEngine
{ 
    public abstract class Component
    {
        public Entity Entity { get; internal set; }
    }

    public class TransformComponent : Component
    { 
        public Vector3 Translation
        {
            get
            {
                InternalCalls.TransformComponent_GetTranslation(Entity.ID, out Vector3 translation);
                return translation;
            }
            set
            {
                InternalCalls.TransformComponent_SetTranslation(Entity.ID, ref value);
            }
        }
    }

    public class Rigidbody2DComponent : Component
    { 

        public enum BodyType { Static = 0, Dynamic, Kinematic}

        public Vector2 LinearVelocity
        {
            get
            {
                InternalCalls.Rigidbody2DComponent_GetLinearVelocity(Entity.ID, out Vector2 velocity);
                return velocity;
            }

            set
            {
                InternalCalls.Rigidbody2DComponent_SetLinearVelocity(Entity.ID, ref value);
            }
        }

        public BodyType Type
        {
            get => InternalCalls.Rigidbody2DComponent_GetType(Entity.ID);
            set => InternalCalls.Rigidbody2DComponent_SetType(Entity.ID, value);
        }

        public void ApplyForce(Vector2 force, Vector2 worldPosition, bool wake)
        {
            InternalCalls.Rigidbody2DComponent_ApplyForce(Entity.ID, ref force, ref worldPosition, wake);
        }

        public void ApplyLinearImpulse(Vector2 impulse, Vector2 worldPosition, bool wake)
        {
            InternalCalls.Rigidbody2DComponent_ApplyLinearImpulse(Entity.ID, ref impulse, ref worldPosition, wake);
        }

        public void ApplyLinearImpulse(Vector2 impulse, bool wake)
        {
            InternalCalls.Rigidbody2DComponent_ApplyLinearImpulseToCenter(Entity.ID, ref impulse, wake);
        }
    }

    public class SpriteAnimationComponent : Component 
    {
        public int Row
        {
            get
            {
                InternalCalls.SpriteAnimationComponent_GetRow(Entity.ID, out int Row);
                return Row;
            }
            set
            {
                InternalCalls.SpriteAnimationComponent_SetRow(Entity.ID, ref value);
            }
        }

        public bool Playing
        {
            get
            {
                InternalCalls.SpriteAnimationComponent_GetPlaying(Entity.ID, out bool playing);
                return playing;
            }
            set
            {
                InternalCalls.SpriteAnimationComponent_SetPlaying(Entity.ID, ref value);
            }
        }
    }

}