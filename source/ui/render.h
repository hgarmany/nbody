#pragma once

#include "shader.h"
#include "../physics/physics.h"

void initWindow();
void initCamera();
void initQuad();
void initShadowMap();
void initPIP();
void initRenderSuite();
void cleanup();

void renderLoop();