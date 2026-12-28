#include "gepch.h"
#include "Scene.h"

#include "Entity.h"
#include "Components.h"
#include "ScriptableEntity.h"

#include "GameEngine/Renderer/Renderer2D.h"
#include "GameEngine/Scripting/ScriptEngine.h"
#include "GameEngine/Physics/Physics2D.h"

#include <glm/glm.hpp>

#include <box2d/b2_world.h>
#include <box2d/b2_body.h>
#include <box2d/b2_fixture.h>
#include <box2d/b2_polygon_shape.h>
#include <box2d/b2_circle_shape.h>


namespace GameEngine
{
	Scene::Scene()
	{
	}

	Scene::~Scene()
	{
		delete m_PhysicsWorld;
	}

	template<typename... Component>
	static void CopyComponent(entt::registry& dst, entt::registry& src, const std::unordered_map<UUID, entt::entity>& enttMap)
	{
		([&]()
		{
			src.view<Component>().each([&](auto e, auto& component)
				{
					UUID uuid = src.get<IDComponent>(e).ID;
					GE_CORE_ASSERT(enttMap.find(uuid) != enttMap.end());
					entt::entity dstEnttID = enttMap.at(uuid);

					dst.emplace_or_replace<Component>(dstEnttID, component);
				});
		}(), ...);
	}

	template<typename... Component>
	static void CopyComponent(ComponentGroup<Component...>, entt::registry& dst, entt::registry& src, const std::unordered_map<UUID, entt::entity>& enttMap)
	{
		CopyComponent<Component...>(dst, src, enttMap);
	}

	template<typename... Component>
	static void CopyComponentIfExists(Entity dst, Entity src)
	{
		([&]()
			{
				if (src.HasComponent<Component>())
					dst.AddOrReplaceComponent<Component>(src.GetComponent<Component>());
			}(), ...);
	}

	template<typename... Component>
	static void CopyComponentIfExists(ComponentGroup<Component...>, Entity dst, Entity src)
	{
		CopyComponentIfExists<Component...>(dst, src);
	}

	Ref<Scene> Scene::Copy(Ref<Scene> other)
	{
		Ref<Scene> newScene = CreateRef<Scene>();

		newScene->m_ViewportWidth = other->m_ViewportWidth;
		newScene->m_ViewportHeight = other->m_ViewportHeight;

		auto& srcSceneRegistry = other->m_Registry;
		auto& dstSceneRegistry = newScene->m_Registry;
		std::unordered_map<UUID, entt::entity> enttMap;

		// Create entities in new scene
		auto idView = srcSceneRegistry.view<IDComponent, TagComponent>();
		idView.each([&](auto e, auto& uuid, auto& tag)
			{
				Entity newEntity = newScene->CreateEntityWithUUID(uuid.ID, tag.Tag);
				enttMap[uuid.ID] = (entt::entity)newEntity;
			});

		// Copy components (except IDComponent and TagComponent)
		CopyComponent(AllComponents{}, dstSceneRegistry, srcSceneRegistry, enttMap);

		return newScene;
	}

	Entity Scene::CreateEntity(const std::string& name)
	{
		return CreateEntityWithUUID(UUID(), name);
	}

	Entity Scene::CreateEntityWithUUID(UUID uuid, const std::string& name)
	{
		Entity entity = { m_Registry.create(), this };
		entity.AddComponent<IDComponent>(uuid);
		entity.AddComponent<TransformComponent>();
		auto& tag = entity.AddComponent<TagComponent>();
		tag.Tag = name.empty() ? "Entity" : name;

		m_EntityMap[uuid] = entity;

		return entity;
	}

	void Scene::DestroyEntity(Entity entity)
	{
		auto& tag = entity.GetComponent<TagComponent>().Tag;
		GE_CORE_INFO("Destroying entity: {0}", tag.c_str());
		m_EntityMap.erase(entity.GetUUID());
		m_Registry.destroy(entity);
	}

	void Scene::OnRuntimeStart()
	{
		m_IsRunning = true;

		OnPhysics2DStart();

		// Scripting
		{
			ScriptEngine::OnRuntimeStart(this);

			// instantiate all script entities
			auto view = m_Registry.view<ScriptComponent>();
			view.each([&](auto e, auto& script)
			{
				Entity entity = { e, this };
				ScriptEngine::OnCreateEntity(entity);
			});
		}
	}

	void Scene::OnRuntimeStop()
	{
		m_IsRunning = false;

		OnPhysics2DStop();

		ScriptEngine::OnRuntimeStop();
	}

	void Scene::OnSimulationStart()
	{
		OnPhysics2DStart();
	}

	void Scene::OnSimulationStop()
	{
		OnPhysics2DStop();
	}

	void Scene::OnUpdateRuntime(Timestep ts)
	{
		// update scripts
		{			
			// c# entity onUpdate
			m_Registry.view<ScriptComponent>().each([&](auto e, auto& script)
			{
				Entity entity = { e, this };
				ScriptEngine::OnUpdateEntity(entity, ts);
			});
			

			m_Registry.view<NativeScriptComponent>().each([=](auto entity, auto& nsc)
				{
					if (!nsc.Instance)
					{
						nsc.Instance = nsc.InstantiateScript();
						nsc.Instance->m_Entity = Entity{ entity, this };
						nsc.Instance->OnCreate();
					}
					
					nsc.Instance->OnUpdate(ts);
				});
		}

		// update animation
		{
			m_Registry.view<SpriteAnimationComponent>().each([ts](auto entity, auto& anim)
				{
					if (!anim.Playing || anim.FrameTime <= 0.0f || anim.FrameCount <= 0)
					{
						anim.Frame = 0; // starting frame
						anim.Timer = 0.0f;
						return;
					}

					anim.Timer += ts;
					while (anim.Timer >= anim.FrameTime)
					{
						anim.Timer -= anim.FrameTime;
						anim.Frame = (anim.Frame + 1) % anim.FrameCount;
					}

				});
		}


		// update tilemap
		m_Registry.view<TransformComponent, TilemapComponent>().each([](auto entity, auto& transform, auto& map)
			{
				if (!map.Palette) return;


				for (auto& [key, id] : map.Tiles)
				{
					int x = (int32_t)(key >> 32), y = (int32_t)(uint32_t)key;
					glm::vec2 uv[4];
					map.Palette->GetUVs(id, uv);

					glm::mat4 model = transform.GetTransform()
						* glm::translate(glm::mat4(1.0f), glm::vec3((glm::vec2(x, y) + 0.5f) * map.CellSize, 0.0f))
						* glm::scale(glm::mat4(1.0f), glm::vec3(map.CellSize, map.CellSize, 1.0f));

					Renderer2D::DrawQuad(model, map.Palette->Atlas, uv, glm::vec4(1.0f), (int)entity);
				}

			});

		// Physics
		{
			const int32_t velocityIterations = 6;
			const int32_t positionIterations = 2;
			m_PhysicsWorld->Step(ts, velocityIterations, positionIterations);

			// Retrieve info from Box2D
			auto view = m_Registry.view<TransformComponent, Rigidbody2DComponent>();
			view.each([&](auto entity, auto& transform, auto& rb2d)
				{
					b2Body* body = (b2Body*)rb2d.RuntimeBody;
					const auto& position = body->GetPosition();
					transform.Translation.x = position.x;
					transform.Translation.y = position.y;
					transform.Rotation.z = body->GetAngle();
				});
		}

		Camera* mainCamera = nullptr;
		glm::mat4 cameraTransformMatrix;
		glm::mat4* cameraTransform = nullptr;
		{
			auto view = m_Registry.view<TransformComponent, CameraComponent>(); 
			view.each([&](auto entity, auto& transform, auto& camera)
				{
					if (camera.Primary)
					{
						mainCamera = &camera.Camera;
						cameraTransformMatrix = transform.GetTransform(); 
						cameraTransform = &cameraTransformMatrix;        
					}
				});
		}

		if (mainCamera)
		{
			Renderer2D::BeginScene(*mainCamera, *cameraTransform);

			m_Registry.view<TransformComponent, SpriteRendererComponent>().each([](auto entity, auto& transform, auto& sprite)
				{
					Renderer2D::DrawSprite(transform.GetTransform(), sprite, (int)entity);
				});

			m_Registry.view<TransformComponent, CircleRendererComponent>().each([](auto entity, auto& transform, auto& circle)
				{
					Renderer2D::DrawCircle(transform.GetTransform(), circle.Color, circle.Thickness, circle.Fade, (int)entity);
				});

			m_Registry.view<TransformComponent, SpriteAnimationComponent>().each([](auto entity, auto& transform, auto& anim)
				{
					if (!anim.Sheet)
						return;

					glm::vec2 uv[4];
					anim.Sheet->GetUVs(anim.Row* anim.Sheet->Columns() + anim.Frame, uv);
					Renderer2D::DrawQuad(transform.GetTransform(), anim.Sheet->Atlas, uv, glm::vec4(1.0f), (int)entity);
				});

			// tilemap
			m_Registry.view<TransformComponent, TilemapComponent>().each([](auto entity, auto& transform, auto& map)
				{
					if (!map.Palette) return;


					for (auto& [key, id] : map.Tiles)
					{
						int x = (int32_t)(key >> 32), y = (int32_t)(uint32_t)key;
						glm::vec2 uv[4];
						map.Palette->GetUVs(id, uv);

						glm::mat4 model = transform.GetTransform()
							* glm::translate(glm::mat4(1.0f), glm::vec3((glm::vec2(x, y) + 0.5f) * map.CellSize, 0.0f))
							* glm::scale(glm::mat4(1.0f), glm::vec3(map.CellSize, map.CellSize, 1.0f));

						Renderer2D::DrawQuad(model, map.Palette->Atlas, uv, glm::vec4(1.0f), (int)entity);
					}

				});

			Renderer2D::EndScene();
		}
	}

	void Scene::OnUpdateSimulation(Timestep ts, EditorCamera& camera)
	{
		// Physics
		{
			const int32_t velocityIterations = 6;
			const int32_t positionIterations = 2;
			m_PhysicsWorld->Step(ts, velocityIterations, positionIterations);

			// Retrieve info from Box2D
			auto view = m_Registry.view<TransformComponent, Rigidbody2DComponent>();
			view.each([&](auto entity, auto& transform, auto& rb2d)
				{
					b2Body* body = (b2Body*)rb2d.RuntimeBody;
					const auto& position = body->GetPosition();
					transform.Translation.x = position.x;
					transform.Translation.y = position.y;
					transform.Rotation.z = body->GetAngle();
				});
		}

		RenderScene(camera);
	}

	void Scene::OnUpdateEditor(Timestep ts, EditorCamera& camera)
	{
		RenderScene(camera);
	}

	void Scene::OnViewportResize(uint32_t width, uint32_t height)
	{
		if (m_ViewportWidth == width && m_ViewportHeight == height)
			return;

		m_ViewportWidth = width;
		m_ViewportHeight = height;

		// resize non-fixed aspect camera
		auto view = m_Registry.view<CameraComponent>();
		for (auto entity : view)
		{
			auto& cameraComponent = view.get<CameraComponent>(entity);
			if (!cameraComponent.FixedAspectRatio)
			{
				cameraComponent.Camera.SetViewportSize(width, height);
			}
		}
	}

	Entity Scene::DuplicateEntity(Entity entity)
	{
		std::string name = entity.GetName();
		Entity newEntity = CreateEntity(entity.GetName());
		CopyComponentIfExists(AllComponents{}, newEntity, entity);

		return newEntity;
	}

	Entity Scene::GetPrimaryCameraEntity()
	{
		auto view = m_Registry.view<CameraComponent>();

		for (auto entity : view)
		{
			const auto& camera = view.get<CameraComponent>(entity);
			if (camera.Primary)
				return Entity{ entity, this };
		}
		
		return {};
	}

	template<typename T>
	void Scene::OnComponentAdded(Entity entity, T& component)
	{
		//static_assert(false);

	}

	Entity Scene::FindEntityByName(std::string_view name)
	{
		auto view = m_Registry.view<TagComponent>();
		for (auto entity : view)
		{
			const TagComponent& tc = view.get<TagComponent>(entity);
			if (tc.Tag == name)
				return Entity{ entity, this };
		}
		return {};
	}

	Entity Scene::GetEntityByUUID(UUID uuid)
	{
		if (m_EntityMap.find(uuid) != m_EntityMap.end())
			return { m_EntityMap.at(uuid), this };

		return {};
	}

	void Scene::OnPhysics2DStart()
	{
		m_PhysicsWorld = new b2World({ 0.0f, 0.0f });

		auto view = m_Registry.view<TransformComponent, Rigidbody2DComponent>();
		view.each([&](auto e, auto& transform, auto& rb2d)
			{
				Entity entity{ e, this };

				b2BodyDef bodyDef;
				bodyDef.type = Utils::Rigidbody2DTypeToBox2DBody(rb2d.Type);
				bodyDef.position.Set(transform.Translation.x, transform.Translation.y);
				bodyDef.angle = transform.Rotation.z;
				//bodyDef.gravityScale = 0.0f;

				b2Body* body = m_PhysicsWorld->CreateBody(&bodyDef);
				body->SetFixedRotation(rb2d.FixedRotation);
				rb2d.RuntimeBody = body;

				if (entity.HasComponent<BoxCollider2DComponent>())
				{
					auto& bc2d = entity.GetComponent<BoxCollider2DComponent>();

					b2PolygonShape boxShape;
					boxShape.SetAsBox(bc2d.Size.x * transform.Scale.x, bc2d.Size.y * transform.Scale.y);

					b2FixtureDef fixtureDef;
					fixtureDef.shape = &boxShape;
					fixtureDef.density = bc2d.Density;
					fixtureDef.friction = bc2d.Friction;
					fixtureDef.restitution = bc2d.Restitution;
					fixtureDef.restitutionThreshold = bc2d.RestitutionThreshold;
					body->CreateFixture(&fixtureDef);
				}

				if (entity.HasComponent<CircleCollider2DComponent>())
				{
					auto& cc2d = entity.GetComponent<CircleCollider2DComponent>();

					b2CircleShape circleShape;
					circleShape.m_p.Set(cc2d.Offset.x, cc2d.Offset.y);
					circleShape.m_radius = transform.Scale.x * cc2d.Radius;

					b2FixtureDef fixtureDef;
					fixtureDef.shape = &circleShape;
					fixtureDef.density = cc2d.Density;
					fixtureDef.friction = cc2d.Friction;
					fixtureDef.restitution = cc2d.Restitution;
					fixtureDef.restitutionThreshold = cc2d.RestitutionThreshold;
					body->CreateFixture(&fixtureDef);
				}
			});
	}

	void Scene::OnPhysics2DStop()
	{
		delete m_PhysicsWorld;
		m_PhysicsWorld = nullptr;
	}

	void Scene::RenderScene(EditorCamera& camera)
	{
		Renderer2D::BeginScene(camera);

		m_Registry.view<TransformComponent, SpriteRendererComponent>().each([](auto entity, auto& transform, auto& sprite)
			{
				Renderer2D::DrawSprite(transform.GetTransform(), sprite, (int)entity);
			});

		m_Registry.view<TransformComponent, CircleRendererComponent>().each([](auto entity, auto& transform, auto& circle)
			{
				Renderer2D::DrawCircle(transform.GetTransform(), circle.Color, circle.Thickness, circle.Fade, (int)entity);
			});

		m_Registry.view<TransformComponent, SpriteAnimationComponent>().each([](auto entity, auto& transform, auto& anim)
			{
				if (!anim.Sheet)
					return;

				glm::vec2 uv[4];
				anim.Sheet->GetUVs(anim.Row * anim.Sheet->Columns() + anim.Frame, uv);
				Renderer2D::DrawQuad(transform.GetTransform(), anim.Sheet->Atlas, uv, glm::vec4(1.0f), (int)entity);
			});

		m_Registry.view<TransformComponent, TilemapComponent>().each([](auto entity, auto& transform, auto& map)
			{
				if (!map.Palette) return;


				for (auto& [key, id] : map.Tiles)
				{
					int x = (int32_t)(key >> 32), y = (int32_t)(uint32_t)key;
					glm::vec2 uv[4];
					map.Palette->GetUVs(id, uv);

					glm::mat4 model = transform.GetTransform()
						* glm::translate(glm::mat4(1.0f), glm::vec3((glm::vec2(x, y) + 0.5f) * map.CellSize, 0.0f))
						* glm::scale(glm::mat4(1.0f), glm::vec3(map.CellSize, map.CellSize, 1.0f));

					Renderer2D::DrawQuad(model, map.Palette->Atlas, uv, glm::vec4(1.0f), (int)entity);
				}

			});

		Renderer2D::EndScene();
	}

	template<>
	void Scene::OnComponentAdded<IDComponent>(Entity entity, IDComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<TransformComponent>(Entity entity, TransformComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<CameraComponent>(Entity entity, CameraComponent& component)
	{
		if (m_ViewportWidth > 0 && m_ViewportHeight > 0)
			component.Camera.SetViewportSize(m_ViewportWidth, m_ViewportHeight);
	}

	template<>
	void Scene::OnComponentAdded<TilemapComponent>(Entity entity, TilemapComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<ScriptComponent>(Entity entity, ScriptComponent& component)
	{		
	}

	template<>
	void Scene::OnComponentAdded<SpriteAnimationComponent>(Entity entity, SpriteAnimationComponent& component)
	{		
	}

	template<>
	void Scene::OnComponentAdded<SpriteRendererComponent>(Entity entity, SpriteRendererComponent& component)
	{		
	}

	template<>
	void Scene::OnComponentAdded<CircleRendererComponent>(Entity entity, CircleRendererComponent& component)
	{		
	}

	template<>
	void Scene::OnComponentAdded<TagComponent>(Entity entity, TagComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<NativeScriptComponent>(Entity entity, NativeScriptComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<Rigidbody2DComponent>(Entity entity, Rigidbody2DComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<BoxCollider2DComponent>(Entity entity, BoxCollider2DComponent& component)
	{
	}

	template<>
	void Scene::OnComponentAdded<CircleCollider2DComponent>(Entity entity, CircleCollider2DComponent& component)
	{
	}


}

