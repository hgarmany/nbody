#include "trails.h"
#include "../shader.h"
#include "../../physics/physics.h"

size_t cameraFutureTrailLength = 2500;
GLsizei trailCapacity = 0;

GLuint trailVAO, trailVBO, trailAlphaBuf;
Shader trailShader;

std::vector<glm::vec3> trailVertices;
std::vector<float> trailAlphas;

/** @brief Initializes the trail rendering resources. */
void initTrails() {
	trailShader = initTrailShader();

	glGenVertexArrays(1, &trailVAO);
	glGenBuffers(1, &trailVBO);
	glGenBuffers(1, &trailAlphaBuf);

	updateTrails(bodies);
}

/** @brief Deletes the trail rendering resources */
void trailsCleanup() {
	glDeleteVertexArrays(1, &trailVAO);
	glDeleteBuffers(1, &trailVBO);
	glDeleteBuffers(1, &trailAlphaBuf);
}

/**
 * @brief Draws body axes, and movement paths relative to parent objects.
 * 
 * @param [in] camera Viewpoint for rendering
 */
void renderTrails(Camera& camera) {
	// clean trail buffer
	trailVertices.clear();
	trailAlphas.clear();

	glUseProgram(trailShader.index);

	for (const std::shared_ptr<GravityBody>& body : frameBodies) {
		if (camera.testObjectVisibility(body)) {
			// axis
			glm::dvec3 axisOfRotation(0.0, 1.0, 0.0);
			axisOfRotation = body->rotQuat * axisOfRotation;

			trailVertices.push_back(2 * body->radius * axisOfRotation);
			trailVertices.push_back(-2 * body->radius * axisOfRotation);
			trailAlphas.push_back(1.0f);
			trailAlphas.push_back(1.0f);

			trailVertices.push_back(glm::dvec3(0.0));
			trailVertices.push_back(
				2.0 * body->radius * glm::normalize(body->torque));
			trailAlphas.push_back(1.0f);
			trailAlphas.push_back(1.0f);

			trailVertices.push_back(glm::dvec3(0.0));
			trailVertices.push_back(
				2.0 * body->radius * glm::normalize(body->angularMomentum));
			trailAlphas.push_back(1.0f);
			trailAlphas.push_back(1.0f);
		}

		if (body->trail) {
			// orbit
			trailVertices.insert(
				trailVertices.end(),
				body->trail->begin(),
				body->trail->end());
			for (size_t j = body->trail->size(); j > 0; j--)
				trailAlphas.push_back(1.0f);
		}

		Barycenter* bary = body->barycenter;
		if (bary && bary->primaryOrbit) {
			// orbit of primary about its own system barycenter
			trailVertices.insert(
				trailVertices.end(),
				bary->primaryOrbit->begin(),
				bary->primaryOrbit->end());
			for (size_t j = bary->primaryOrbit->size(); j > 0; j--)
				trailAlphas.push_back(1.0f);
		}
	}

	glBindVertexArray(trailVAO);
	glBindBuffer(GL_ARRAY_BUFFER, trailVBO);
	if (trailVertices.size() * sizeof(glm::vec3) > trailCapacity) {
		glBufferData(GL_ARRAY_BUFFER, trailVertices.size() * sizeof(glm::vec3),
			nullptr, GL_DYNAMIC_DRAW);
		trailCapacity = (GLsizei)(trailVertices.size() * sizeof(glm::vec3));
	}
	glBufferSubData(GL_ARRAY_BUFFER, 0,
		trailVertices.size() * sizeof(glm::vec3), trailVertices.data());

	glEnableVertexAttribArray(0); // Assuming location 0 for positions
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), 0);

	glBindBuffer(GL_ARRAY_BUFFER, trailAlphaBuf);
	glBufferData(GL_ARRAY_BUFFER, trailAlphas.size() * sizeof(float),
		trailAlphas.data(), GL_DYNAMIC_DRAW);

	glEnableVertexAttribArray(1); // Assuming location 1 for alphas
	glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(float), 0);

	GLint offset = 0;

	for (const std::shared_ptr<GravityBody>& body : frameBodies) {
		glm::mat4 modelMatrix(1.0f);
		glm::vec3 color = body->trail ? body->trail->color : glm::vec3(1.0);

		glUniform3fv(trailShader.uniforms[OBJ_COLOR], 1, &color[0]);

		// set camera
		Camera tempCam = camera;
		tempCam.position -= body->position;
		glm::mat4 view = tempCam.viewMatrix();
		setPV(trailShader, projection, view);

		// axis
		if (camera.testObjectVisibility(body)) {
			glUniformMatrix4fv(trailShader.M, 1, GL_FALSE, &modelMatrix[0][0]);
			glDrawArrays(GL_LINE_STRIP, offset, 6);
			offset += 6;
		}

		if (body->trail) {
			size_t parentIndex = body->trail->parentIndex;

			// orbit
			if (parentIndex != -1) {
				glm::mat4 rotate = relativeRotationalMatrix(frameBodies, body,
					frameBodies[parentIndex], true);

				Barycenter* parentBary = frameBodies[parentIndex]->barycenter;

				modelMatrix = glm::translate(glm::dmat4(1.0),
					parentBary ?
					parentBary->position(frameBodies) - body->position :
					frameBodies[parentIndex]->position - body->position);

				modelMatrix *= rotate;
			}

			glUniformMatrix4fv(trailShader.M, 1, GL_FALSE, &modelMatrix[0][0]);

			glDrawArrays(GL_LINE_STRIP, offset, (GLsizei)body->trail->size());
			offset += (GLint)body->trail->size();
		}

		// additional orbit for primary of a barycenter
		Barycenter* bary = body->barycenter;
		if (bary && bary->primaryOrbit) {
			modelMatrix = glm::translate(glm::dmat4(1.0),
				bary->position(frameBodies) - body->position);

			glUniform3fv(trailShader.uniforms[OBJ_COLOR], 1,
				&(bary->primaryOrbit->color)[0]);
			glUniformMatrix4fv(trailShader.M, 1, GL_FALSE, &modelMatrix[0][0]);

			glDrawArrays(GL_LINE_STRIP, offset,
				(GLsizei)bary->primaryOrbit->size());
			offset += (GLint)bary->primaryOrbit->size();
		}
	}

	glDisableVertexAttribArray(0);
	glDisableVertexAttribArray(1);
	glBindVertexArray(0); // Unbind VAO
}

void clearTrails() {
	if (trailVertices.size() > 0) {
		for (const std::shared_ptr<GravityBody>& body : bodies) {
			if (body->trail)
				body->trail->queue.clear();
		}
		trailVertices = std::vector<glm::vec3>();
		trailAlphas = std::vector<float>();
	}
}