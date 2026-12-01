#pragma once

#include "../ui/model.h"
#include "../ui/shader.h"
#include "../ui/surface.h"
#include <gtc/matrix_transform.hpp>
#include <gtc/quaternion.hpp>
#include <memory>

enum drawType : uint8_t {
	DRAW_NONE,
	DRAW_SPHEROID,
	DRAW_CUBE,
	DRAW_COMPLEX
};

class Entity {
public:
	static std::shared_ptr<Entity> skybox;

	glm::dmat4 modelMatrix;
	// quaternion representation of orientation, rotates body to world frame
	glm::dquat rotQuat;
	// linear motion characteristics, world frame
	glm::dvec3 position, prevPosition, velocity, acceleration;
	glm::dvec3 scale;
	size_t modelIndex;
	std::shared_ptr<Entity> root;
	Surface surface;

	Entity() {
		modelMatrix = glm::dmat4(1.0f);
		rotQuat = glm::dquat(1.0, 0.0, 0.0, 0.0);

		position = prevPosition = velocity = acceleration = glm::dvec3(0.0f);
		scale = glm::dvec3(1.0f);

		surface = Surface(glm::vec4(0.1f, 1.0f, 1.0f, 0.0f));
		modelIndex = -1;

		root = nullptr;
	}

	//glm::dvec3 updateRotationMatrix();
	glm::dmat4 updateMatrix(bool doScale = true);
	void draw(Shader& shader, uint8_t mode);

	virtual ~Entity() {}
};

// simulation entities and their rendering snapshots
extern std::vector<std::shared_ptr<Entity>> entities, frameEntities;