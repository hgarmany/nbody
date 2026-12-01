#pragma once

#include "physics/gravitybody.h"
#include "physics/barycenter.h"

/**
 * @brief Assembles a renderable entity from mesh, transform, and surface data.
 */
class EntityBuilder {
protected:
	std::shared_ptr<Entity> entity;
public:
	/** @brief Creates a builder without assigning an entity. */
	EntityBuilder() {
	}

	/** @brief Starts a fresh generic entity configuration. */
	void init() {
		entity = std::make_shared<Entity>();
	}

	/** @brief Selects a mesh from the model library. */
	void setModel(size_t modelIndex) {
		entity->modelIndex = modelIndex;
	}

	/** @brief Sets initial world position and velocity. */
	void setMotion(
		glm::dvec3 position,
		glm::dvec3 velocity = glm::dvec3(0.0f)
	) {
		entity->position = position;
		entity->prevPosition = position;
		entity->velocity = velocity;
	}

	/** @brief Sets initial orientation and angular velocity. */
	void setRotation(
		glm::dvec3 orientation,
		glm::dvec3 rotVelocity = glm::dvec3(0.0f)
	) {
		entity->rotQuat = entity->rotQuat * glm::dquat(orientation);
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity)) {
			body->initI();
			body->angularMomentum =
				body->rotQuat * (body->momentOfInertia * rotVelocity);
			if (body->gravityType == OBLATE_SPHERE)
				body->initJ2();
		}
	}

	/** @brief Sets the entity's scale. */
	void setScale(glm::dvec3 scale) {
		entity->scale = scale;
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity)) {
			body->radius = std::min({ scale.x, scale.y, scale.z });
		}
	}

	/** @brief Assigns surface material, color, and texture data. */
	void setSurface(Surface surface) {
		entity->surface = surface;
	}

	/** @brief Attaches the entity to a parent's transformation matrix. */
	void setRoot(std::shared_ptr<Entity> root) {
		entity->root = root;
	}

	/** @brief Finalizes transforms and return the configured entity. */
	std::shared_ptr<Entity> get() {
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity)) {
			if (body->momentOfInertia == glm::dvec3(0.0))
				body->initI();
			body->angularMomentum =
				body->rotQuat *
				(body->momentOfInertia * body->getRotVelocity());
			if (body->gravityType == OBLATE_SPHERE && body->j2 == 0.0)
				body->initJ2();
		}
		entity->updateMatrix();
		return entity;
	}

	/** @brief Creates the skybox entity from the specified mesh. */
	void buildSky(size_t modelIndex);
};


/** @brief Assembles gravity bodies and adds them to simulation contexts. */
class GravityBodyBuilder : public EntityBuilder {
public:
	/** @brief Creates a builder for gravity bodies. */
	GravityBodyBuilder() {
	}

	/** @brief Starts a simple mass body configuration. */
	void init(double mass = DBL_MIN) {
		if (entity)
			entity.reset();
		entity = std::make_shared<GravityBody>(mass);
	}

	/**
	 * @brief Starts a body configuration from
	 *        orbital elements and a parent body.
	 */
	void init(double mass, Orbit orbit, size_t parentIndex, bool addToBary = true) {
		entity = std::make_shared<GravityBody>(mass, orbit, parentIndex, addToBary);
	}

	/** @brief Sets the body's radius and oblateness. */
	void setRadius(float radius, float oblateness = 0.0f) {
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity)) {
			body->radius = radius;
			body->scale = glm::dvec3(radius);
			body->oblateness = oblateness;
			if (oblateness != 0.0f) {
				body->gravityType = OBLATE_SPHERE;
			}
		}
	}

	/** @brief Sets the body's gravity and geometric shape classification. */
	void setGravityType(gravType type) {
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity))
			body->gravityType = type;
	}

	/** @brief Sets measured axisymmetric gravity and inertia coefficients. */
	void setCustomAxisymmetricData(
		double j2,
		double normalizedPolarMoment,
		double referenceRadius)
	{
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity))
			body->setCustomAxisymmetricData(
				j2, normalizedPolarMoment, referenceRadius);
	}

	/** @brief Creates a trajectory trail in a selected reference frame. */
	void addTrail(glm::vec3 color = glm::vec3(1.0f), size_t parentIndex = -1) {
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity)) {
			if (parentIndex == -1)
				body->trail = new Trail(color, body->parentIndex);
			else
				body->trail = new Trail(color, parentIndex);
		}
	}

	/** @brief Finalizes inertia, gravity coefficients, and transforms. */
	std::shared_ptr<GravityBody> get() {
		if (auto body = std::dynamic_pointer_cast<GravityBody>(entity)) {
			if (body->momentOfInertia == glm::dvec3(0.0))
				body->initI();
			if (body->gravityType == OBLATE_SPHERE && body->j2 == 0.0)
				body->initJ2();
			body->updateMatrix();
			return body;
		}
		return nullptr;
	}

	/** @brief Adds the finalized body to physics and render contexts. */
	void addToBodiesLists() {
		std::shared_ptr<GravityBody> entity = get();
		bodies.push_back(entity);
		frameBodies.push_back(entity);
	}

	void buildSolarSystem();
	void buildAlienSystem();
	void buildTestSystem();
};

void buildObjects();