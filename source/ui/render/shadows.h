#include "../../physics/entity.h"
#include "../../util.h"

void initShadowMap();
void shadowMapCleanup();
void renderShadowMap(Shader& shader, const std::shared_ptr<Entity>& target);
void renderEclipses(Shader& shader, const std::shared_ptr<Entity>& target, size_t index = -1);