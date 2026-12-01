#include "shadows.h"
#include "../camera.h"
#include "../../physics/gravitybody.h"
#include <gtc/type_ptr.hpp>

static constexpr GLsizei shadowMapResolution = 4096;
GLuint shadowMapFBO, shadowMapTexture;
Shader shadowShader;

/** @brief Initializes the shared shadow map resources. */
void initShadowMap() {
	shadowShader = initShadowMapShader();

	glGenFramebuffers(1, &shadowMapFBO);
	glGenTextures(1, &shadowMapTexture);
	glBindTexture(GL_TEXTURE_2D, shadowMapTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F,
		shadowMapResolution, shadowMapResolution, 0,
		GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
	const GLfloat borderDepth[] = { 1.0f, 1.0f, 1.0f, 1.0f };
	glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderDepth);

	glBindFramebuffer(GL_FRAMEBUFFER, shadowMapFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
		GL_TEXTURE_2D, shadowMapTexture, 0);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/** @brief Deletes the shared shadow map resources */
void shadowMapCleanup() {
	glDeleteTextures(1, &shadowMapTexture);
	glDeleteFramebuffers(1, &shadowMapFBO);
}

/**
 * @brief Draws object shadows onto a shadow map.
 * 
 * @param [out] shader Shader to receive the shadow map as a texture
 * @param [in] target Object to receive shadows
 */
void renderShadowMap(Shader& shader, const std::shared_ptr<Entity>& target) {
	if (!target ||
		target->modelIndex == -1 ||
		target == frameBodies[0]) {
		return;
	}

	// target fundamentals: absolute and relative positions, size, distance
	const glm::dvec3 targetPos = target->root ?
		target->root->position + target->position : target->position;
	const std::shared_ptr<GravityBody> targetGravBody =
		std::dynamic_pointer_cast<GravityBody>(target);
	const double targetRadius = targetGravBody ?
		std::max(targetGravBody->radius, glm::length(targetGravBody->scale)) :
		glm::length(target->scale);
	const glm::dvec3 lightOffset = frameBodies[0]->position - targetPos;
	const double lightDistance = glm::length(lightOffset);

	// collate valid shadow-casting objects
	const glm::dvec3 toLight = lightOffset / lightDistance;
	double maxCasterDistance = 0.0;
	double maxCasterRadius = targetRadius;
	std::vector<std::shared_ptr<GravityBody>> bodyCasters;
	std::vector<std::shared_ptr<Entity>> entityCasters;
	bodyCasters.reserve(frameBodies.size());
	entityCasters.reserve(frameEntities.size());
	const auto isGeometricBody = [](const GravityBody& body) {
		return body.gravityType == CUBOID || body.gravityType == RING;
	};

	if (targetGravBody && isGeometricBody(*targetGravBody))
		bodyCasters.push_back(targetGravBody);
	for (const std::shared_ptr<GravityBody>& caster : frameBodies) {
		if (caster == targetGravBody ||
			caster->modelIndex == -1 ||
			!isGeometricBody(*caster))
			continue;

		const double casterRadius =
			std::max(caster->radius, glm::length(caster->scale));
		const glm::dvec3 offset = caster->position - targetPos;
		const double alongLight = glm::dot(offset, toLight);
		if (alongLight <= -casterRadius ||
			alongLight >= lightDistance - casterRadius)
			continue;
		const double perpendicular =
			glm::length(offset - alongLight * toLight);
		const double shadowReach = targetRadius + casterRadius +
			std::max(0.0, alongLight) * frameBodies[0]->radius / lightDistance;
		if (perpendicular > shadowReach)
			continue;

		bodyCasters.push_back(caster);
		maxCasterDistance =	std::max(maxCasterDistance,
			std::max(0.0, alongLight) + casterRadius);
		maxCasterRadius = std::max(maxCasterRadius, casterRadius);
	}

	for (const std::shared_ptr<Entity>& caster : frameEntities) {
		if (!caster || caster->modelIndex == -1)
			continue;
		const double casterRadius = glm::length(caster->scale);
		const glm::dvec3 casterWorldPosition = caster->root ?
			caster->root->position + caster->position : caster->position;
		const glm::dvec3 offset = casterWorldPosition - targetPos;
		const double alongLight = glm::dot(offset, toLight);
		if (caster != target &&
			(alongLight <= -casterRadius ||
				alongLight >= lightDistance - casterRadius))
			continue;
		const double perpendicular =
			glm::length(offset - alongLight * toLight);
		const double shadowReach = targetRadius + casterRadius +
			std::max(0.0, alongLight) * frameBodies[0]->radius / lightDistance;
		if (caster != target && perpendicular > shadowReach)
			continue;

		entityCasters.push_back(caster);
		maxCasterDistance = std::max(maxCasterDistance,
			std::max(0.0, alongLight) + casterRadius);
		maxCasterRadius = std::max(maxCasterRadius, casterRadius);
	}

	if (bodyCasters.empty() && entityCasters.empty())
		return;

	// calibrate light camera
	const double extent = targetRadius * 1.05;
	const double lightCameraDistance =
		maxCasterDistance + maxCasterRadius + 2.0 * extent;
	const double farPlane = lightCameraDistance + 2.0 * extent;
	const glm::dvec3 worldUp =
		fabs(glm::dot(toLight, glm::dvec3(0.0, 1.0, 0.0))) > 0.99 ?
		glm::dvec3(1.0, 0.0, 0.0) : glm::dvec3(0.0, 1.0, 0.0);
	const glm::dmat4 lightView =
		glm::lookAt(toLight * lightCameraDistance, glm::dvec3(0.0), worldUp);
	const glm::dmat4 lightProjection =
		glm::ortho(-extent, extent, -extent, extent, 0.1, farPlane);
	const glm::mat4 lightSpaceMatrix =
		glm::mat4(lightProjection * lightView);
	const GLfloat bias = GLfloat(0.002 * targetRadius / farPlane);

	// remember GL state
	GLint previousFramebuffer = 0;
	GLint previousViewport[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
	glGetIntegerv(GL_VIEWPORT, previousViewport);

	// initialize shadow map
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindFramebuffer(GL_FRAMEBUFFER, shadowMapFBO);
	glViewport(0, 0, shadowMapResolution, shadowMapResolution);
	glClear(GL_DEPTH_BUFFER_BIT);
	glEnable(GL_POLYGON_OFFSET_FILL);
	glPolygonOffset(2.0f, 4.0f);
	glUseProgram(shadowShader.index);

	// cast shadows from all valid casters
	glm::mat4 projection = glm::mat4(lightProjection);
	for (const std::shared_ptr<GravityBody>& caster : bodyCasters) {
		const glm::dmat4 offset =
			glm::translate(glm::dmat4(1.0), caster->position - targetPos);
		glm::mat4 view = glm::mat4(lightView * offset);
		setPV(shadowShader, projection, view);
		caster->draw(shadowShader, MODE_TEX);
	}
	for (const std::shared_ptr<Entity>& caster : entityCasters) {
		const glm::dvec3 center = caster->root ?
			caster->root->position + caster->position : caster->position;
		const glm::dmat4 offset =
			glm::translate(glm::dmat4(1.0), center - targetPos);
		glm::mat4 view = glm::mat4(lightView * offset);
		setPV(shadowShader, projection, view);
		glUniform1f(shadowShader.uniforms[OBJ_OBLATE], 0.0f);
		caster->draw(shadowShader, MODE_TEX);
	}

	glDisable(GL_POLYGON_OFFSET_FILL);

	// end shadow mapping, recover GL state
	glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFramebuffer));
	glViewport(previousViewport[0], previousViewport[1],
		previousViewport[2], previousViewport[3]);

	// bind shadow map to render pipeline
	glUseProgram(shader.index);
	glUniform1i(shader.uniforms[USE_SHADOW_MAP], 1);
	glUniformMatrix4fv(shader.uniforms[LIGHT_SPACE_MATRIX], 1,
		GL_FALSE, &lightSpaceMatrix[0][0]);
	glUniform1f(shader.uniforms[SHADOW_BIAS], bias);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, shadowMapTexture);
	glUniform1i(shader.uniforms[SHADOW_MAP], 2);
	glActiveTexture(GL_TEXTURE0);
}

/**
 * @brief Prepares spheroid eclipse shadows via occlusion data
 *        to the major shader: parent, satellite, and root occluders.
 * 
 * @param [out] shader Shader to receive occlusion data
 * @param [in] target Object to receive shadows
 * @param [in] index Object's frameBody index, if it has one
 */
void renderEclipses(
	Shader& shader,
	const std::shared_ptr<Entity>& target,
	size_t index)
{
	if (!target)
		return;

	// get possible eclipsing bodies
	std::vector<glm::vec4> occluders;
	const auto usesSpheroidEclipse = [](const GravityBody& body) {
		return body.gravityType != CUBOID && body.gravityType != RING;
	};

	const std::shared_ptr<GravityBody> targetGravBody =
		std::dynamic_pointer_cast<GravityBody>(target);
	if (targetGravBody) {
		const size_t parentIndex = targetGravBody->parentIndex;
		// request shadow from eclipsing parent body
		if (parentIndex > 0 && parentIndex < frameBodies.size() &&
			usesSpheroidEclipse(*frameBodies[parentIndex]))
			occluders.emplace_back(
				frameBodies[parentIndex]->position - target->position,
				frameBodies[parentIndex]->radius);
		// request shadows from this body's satellites
		for (size_t j = 0; j < frameBodies.size(); ++j) {
			if (j != index && frameBodies[j]->parentIndex == index &&
				usesSpheroidEclipse(*frameBodies[j]))
				occluders.emplace_back(
					frameBodies[j]->position - target->position,
					frameBodies[j]->radius);
		}
	}

	if (target->root) {
		const auto root = std::static_pointer_cast<GravityBody>(target->root);
		if (usesSpheroidEclipse(*root))
			occluders.emplace_back(-target->position, root->radius);
	}

	GLuint numOccluders = (GLuint)occluders.size();

	while (occluders.size() < 8)
		occluders.emplace_back(0.0f);

	glUniform4fv(shader.uniforms[OCCLUDERS], 8, glm::value_ptr(occluders[0]));
	glUniform1i(shader.uniforms[NUM_OCCLUDERS], numOccluders);
}