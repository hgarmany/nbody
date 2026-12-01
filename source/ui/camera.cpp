#include "camera.h"
#include "../physics/physics.h"

glm::mat4 projection;
int windowWidth = 900, windowHeight = 600;
int screenSize = windowWidth;

/**
 * @brief Recalculates the shared projection matrix based on
 *        the window's size and the camera's properties.
 *
 * @param [in] window OpenGL window that the camera's view will fit to.
 */
void Camera::updateProjectionMatrix(GLFWwindow* window) {
	int width, height;
	glfwGetFramebufferSize(window, &width, &height);

	if (height == 0) height = 1; // prevent division by zero

	float aspect = (float)width / (float)height;
	float fovY = FOV * height / screenSize;
	projection = glm::perspective(fovY, aspect, 1e-1f, 1e9f);
}

/**
 * @brief Calculates angular size of an object from the camera
 *
 * @param [in] object The target for measurement
 * @returns Angular size of the target in radians
 */
double Camera::calcAngularSize(const std::shared_ptr<Entity>& object) {
	glm::dvec3 objectPosition = object->position;

	std::shared_ptr<Entity> root = object->root;
	while (root) {
		objectPosition += root->position;
		root = root->root;
	}

	return 2.0 * atan2(glm::length(object->scale),
		glm::distance(position, objectPosition));
}

/**
 * @brief Measures whether a frame body with the given index
 *        can be seen by the camera.
 *
 * @param [in] index frameBodies index of the target body
 * @returns Visibility of target from this camera
 */
bool Camera::testObjectVisibility(size_t index) {
	// an observer cannot see itself
	if ((mode == LOCK_PLANET_CAM || mode == LOCK_BARY_CAM) &&
		index == eyeIndex && index != atIndex)
		return false;

	// if an object takes up less than 1 pixel, it cannot be seen
	double angularSize = calcAngularSize(frameBodies[index]);
	if (windowHeight * angularSize / FOV < 0.5)
		return false;

	// TODO: view frustum culling

	return true;
}

/**
 * @brief Measures whether the given object can be seen by the camera.
 *
 * @param [in] object Target body
 * @returns Visibility of target
 */
bool Camera::testObjectVisibility(const std::shared_ptr<Entity>& object) {
	// an observer cannot see itself
	if ((camera.mode == LOCK_PLANET_CAM || mode == LOCK_BARY_CAM) &&
		object == frameBodies[eyeIndex] &&
		object != frameBodies[atIndex])
		return false;

	// if an object takes up less than 1 pixel, it cannot be seen
	double angularSize = calcAngularSize(object);
	if (windowHeight * angularSize / FOV < 0.5)
		return false;

	// TODO: view frustum culling

	return true;
}