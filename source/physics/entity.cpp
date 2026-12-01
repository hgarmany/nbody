#include "entity.h"

std::shared_ptr<Entity> Entity::skybox;

std::vector<std::shared_ptr<Entity>> entities;
std::vector<std::shared_ptr<Entity>> frameEntities;

/**
 * @brief Updates the entity's model matrix based on its current data.
 * 
 * @param [in] doScale Switch for scaling entities with sizing requirements
 * @returns Updated model matrix
 */
glm::dmat4 Entity::updateMatrix(bool doScale) {
	glm::dmat4 rootMatrix = glm::dmat4(1.0);
	if (root)
		rootMatrix = glm::dmat4(root->rotQuat);

	modelMatrix = glm::dmat4(rotQuat);
	if (doScale)
		modelMatrix = glm::scale(modelMatrix, scale);

	return modelMatrix * rootMatrix;
}

/**
 * @brief Draws the object with surface properties and current transformation.
 * 
 * @param [in, out] shader Rendering program to draw the object
 * @param [in] mode Render mode (texture, solid, cubemap)
 */
void Entity::draw(Shader& shader, uint8_t mode) {
	if (modelIndex == -1)
		return; // cannot draw an object with no model

	glBindVertexArray(Model::modelLibrary[modelIndex].VAO);
	
	if (shader.uniforms.contains(OBJ_COLOR))
		glUniform3fv(shader.uniforms[OBJ_COLOR], 1, &surface.color[0]);
	if (shader.uniforms.contains(OBJ_MAT))
		glUniform4fv(shader.uniforms[OBJ_MAT], 1, &surface.material[0]);

	// bind a normal map if available
	if (surface.getNormalMap()) {
		glActiveTexture(GL_TEXTURE1); // Use a different texture unit
		glBindTexture(GL_TEXTURE_2D, surface.getNormalMap());
		// normal maps on texture unit 1
		glUniform1i(shader.uniforms[NORMAL_MAP], 1);
		glUniform1i(shader.uniforms[NORM_BOOL], 1);
	}
	else if (shader.uniforms.count(NORM_BOOL))
		glUniform1i(shader.uniforms[NORM_BOOL], 0);

	// bind a texture map if available
	GLuint texID = surface.getTexture();

	if (texID) {
		glActiveTexture(GL_TEXTURE0);
		if (mode == MODE_TEX) {
			glBindTexture(GL_TEXTURE_2D, texID);
			// texture maps on texture unit 0
			glUniform1i(shader.uniforms[TEX_MAP], 0);
			glUniform1i(shader.uniforms[TEX_BOOL], 1);
		}
		else if (mode == MODE_CUBEMAP) {
			glBindTexture(GL_TEXTURE_CUBE_MAP, texID);
		}
	}
	else {
		glBindTexture(GL_TEXTURE_2D, 0);
		glUniform1i(shader.uniforms[TEX_BOOL], 0);
	}

	// transmit finished model matrix
	if (mode != MODE_CUBEMAP) {
		glm::mat4 M = updateMatrix();
		glUniformMatrix4fv(shader.M, 1, GL_FALSE, &M[0][0]);
	}
	
	glDrawElements(GL_TRIANGLES, Model::modelLibrary[modelIndex].numFaces, GL_UNSIGNED_INT, 0);
	glBindVertexArray(0);
}