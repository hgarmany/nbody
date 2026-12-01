#pragma once

#include <gtc/quaternion.hpp>
#include "../physics/entity.h"

extern glm::mat4 projection;
extern int windowWidth, windowHeight, screenSize;
static const float SENSITIVITY = 0.002f; // control on mouse sensitivity

/** @brief Upload projection and view matrices to a shader. */
static void setPV(Shader& shader, glm::mat4& P, glm::mat4& V) {
	glUniformMatrix4fv(shader.P, 1, GL_FALSE, &P[0][0]);
	glUniformMatrix4fv(shader.V, 1, GL_FALSE, &V[0][0]);
}

/** @brief Camera pose, projection settings, and lock-target state. */
class Camera {
public:
	glm::dvec3 position, velocity;
	glm::dvec3 direction, up, right;
	size_t eyeIndex, atIndex;
	float FOV;
	float lockDistanceFactor;
	camera_mode mode;

	/** @brief Create a camera with a position and viewing basis. */
	Camera(
		glm::dvec3 position = glm::dvec3(0.0), 
		glm::dvec3 direction = glm::dvec3(-1.0, 0.0, 0.0), 
		glm::dvec3 up = glm::dvec3(0.0, 1.0, 0.0)
	) {
		this->position = position;
		this->direction = direction;
		this->up = up;

		velocity = glm::dvec3(0.0);
		right = glm::cross(direction, up);
		eyeIndex = atIndex = -1;
		FOV = glm::radians(45.0f);
		lockDistanceFactor = 5.0f;
		mode = FREE_CAM;
	}

	/** @brief Build a view transform relative to a supplied world position. */
	glm::dmat4 viewMatrix(glm::dvec3 position) {
		return glm::dmat4(
			right.x, up.x, -direction.x, 0.0,
			right.y, up.y, -direction.y, 0.0,
			right.z, up.z, -direction.z, 0.0,
			-glm::dot(right, position),
				-glm::dot(up, position),
				glm::dot(direction, position),
				1.0
		);
	}

	/** @brief Build a view transform relative to this camera's position. */
	glm::dmat4 viewMatrix() {
		return viewMatrix(position);
	}

	/**
	 * @brief Aims camera from one entity toward another
	 *        using their current positions.
	 * 
	 * @param [in] at Center target of the camera
	 * @param [in] eye Entity to use as the camera's viewing position
	 */
	void watchFrom(std::shared_ptr<Entity> at, std::shared_ptr<Entity> eye)	{
		position = eye->position;
		direction = glm::normalize(at->position - position);
		position += eye->scale.x * direction;
		right = glm::normalize(glm::cross(direction, up));
		up = glm::cross(right, direction);
	}

	/**
	 * @brief Applies local yaw, pitch, then roll rotations to the camera.
	 * 
	 * @param [in] pitch Pitch change in radians
	 * @param [in] yaw Yaw change in radians
	 * @param [in] roll Roll change in radians
	 */
	void setOrientation(glm::float64 pitch, glm::float64 yaw, glm::float64 roll) {
		glm::dquat yawQuat = glm::angleAxis(yaw * SENSITIVITY, up);
		direction = yawQuat * direction;
		right = yawQuat * right;

		glm::dquat pitchQuat = glm::angleAxis(pitch * SENSITIVITY, right);
		direction = pitchQuat * direction;
		up = pitchQuat * up;

		glm::dquat rollQuat = glm::angleAxis(roll * SENSITIVITY, direction);
		up = rollQuat * up;
		right = rollQuat * right;
	}

	void updateProjectionMatrix(GLFWwindow* window);
	double calcAngularSize(const std::shared_ptr<Entity>& object);
	bool testObjectVisibility(size_t index);
	bool testObjectVisibility(const std::shared_ptr<Entity>& object);
};