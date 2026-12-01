#include "render.h"
#include "render/shadows.h"
#include "controls.h"
#include "toolbar.h"
#include "../physics/barycenter.h"
#include "../util.h"
#include <mutex>
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include <gtc/type_ptr.hpp>

GLFWwindow* window;
float pipSize = 0.35f;

ImGuiStyle* style;
ImVector<ImWchar> ranges;

GLsizei starCapacity = 20;

GLuint quadVAO, quadVBO,
	pipFBO, pipTexture, pipDepthBuffer, instanceVBO, starTex;
ImFont* defaultFont, * largeFont;
Shader shader, skyboxShader, frameShader, spriteShader;

/**
 * @brief Resizes the window and update shared resources to fit it.
 * 
 * @param [in] window OpenGL window to be resized.
 * @param [in] width
 * @param [in] height
 */
void window_size_callback(GLFWwindow* window, int width, int height) {
	// Set the OpenGL viewport to match the new window size
	glViewport(0, 0, width, height);
	windowWidth = width;
	windowHeight = height;

	// Update the projection matrix with the new size
	camera.updateProjectionMatrix(window);
}

/** @brief Configures OpenGL and callback functions, initializes the window. */
void initWindow() {
	if (!glfwInit()) {
		fprintf(stderr, "GLFW initialization failed!\n");
		exit(EXIT_FAILURE);
	}

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	glfwWindowHint(GLFW_DEPTH_BITS, 32);

	// request multisampling
	glfwWindowHint(GLFW_SAMPLES, 4);

	// create window
	window = glfwCreateWindow(
		windowWidth, windowHeight, "N-Body Simulator", nullptr, nullptr);

	if (!window) {
		fprintf(stderr, "Window creation failed!\n");
		glfwTerminate();
		exit(EXIT_FAILURE);
	}

	// attach GL context
	GLFWmonitor* screen = glfwGetPrimaryMonitor();
	const GLFWvidmode* mode = glfwGetVideoMode(screen);
	const int xPos = (mode->width - windowWidth) / 2;
	const int yPos = (mode->height - windowHeight) / 2;
	glfwSetWindowPos(window, xPos, yPos);
	glfwMakeContextCurrent(window);
	glfwSetFramebufferSizeCallback(
		window, [](GLFWwindow*, int width, int height)
	{
		glViewport(0, 0, width, height);
	});

	glewInit();

	// connect mouse + key input to control scheme
	glfwSetCursorPosCallback(window, mouse_callback);
	glfwSetMouseButtonCallback(window, mouse_button_callback);
	glfwSetScrollCallback(window, scroll_callback);
	glfwSetKeyCallback(window, key_callback);
	// connect window's size handles to rendering handler
	glfwSetWindowSizeCallback(window, window_size_callback);

	// deactivate cursor, reset stored cursor data
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
	setXY(window);
}

/** @brief Initializes the main and picture-in-picture camera states. */
void initCamera() {
	glm::dvec3 direction = glm::normalize(
		bodies[bodies.size() - 1]->position - bodies[0]->position);
	glm::dvec3 right(1.0, 0.0, 0.0);
	glm::dvec3 up = glm::cross(right, direction);

	camera = Camera(
		bodies[bodies.size() - 1]->position,
		direction, up);
	camera.mode = LOCK_PLANET_CAM;
	camera.atIndex = camera.eyeIndex = 0;

	pipCam = Camera(
		glm::dvec3(0, 1e6, 0),
		glm::dvec3(0, -1, 0),
		glm::dvec3(1, 0, 0));
	pipCam.mode = LOCK_BARY_CAM;
	pipCam.lockDistanceFactor = 5000;
	pipCam.atIndex = pipCam.eyeIndex = 0;

	// obtain initial perspective information from
	// relationship between window and screen
	GLFWmonitor* screen = glfwGetPrimaryMonitor();
	const GLFWvidmode* mode = glfwGetVideoMode(screen);
	screenSize = mode->height;
	camera.updateProjectionMatrix(window);
}

/**
 * @brief Configures and loads as the render target a flat surface
 *        for sprites/billboards/overlays
 */
void initQuad() {
	GLfloat quadVertices[] = {
		// Positions			// Texture Coords
		-1.0f, -1.0f, 0.0f,		0.0f, 0.0f,  // Bottom-left
		1.0f, -1.0f, 0.0f,		1.0f, 0.0f,  // Bottom-right
		1.0f, 1.0f, 0.0f,		1.0f, 1.0f,  // Top-right
		1.0f, 1.0f, 0.0f,		1.0f, 1.0f,  // Top-right
		-1.0f, 1.0f, 0.0f,		0.0f, 1.0f,  // Top-left
		-1.0f, -1.0f, 0.0f,		0.0f, 0.0f   // Bottom-left
	};

	glGenVertexArrays(1, &quadVAO);
	glGenBuffers(1, &quadVBO);

	glBindVertexArray(quadVAO);
	glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices),
		quadVertices, GL_STATIC_DRAW);

	// load vertex data
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
		5 * sizeof(GLfloat), (GLvoid*)0);
	glEnableVertexAttribArray(0);

	// load uv mapping
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE,
		5 * sizeof(GLfloat), (GLvoid*)(3 * sizeof(GLfloat)));
	glEnableVertexAttribArray(1);
}

/**
 * @brief Allocates the texture and depth attachments
 *        for a picture-in-picture render.
 */
void initPIP() {
	glGenFramebuffers(1, &pipFBO);
	glGenTextures(1, &pipTexture);
	glGenRenderbuffers(1, &pipDepthBuffer);

	GLsizei pipWidth = GLsizei(windowWidth * pipSize);
	GLsizei pipHeight = GLsizei(windowHeight * pipSize);

	// texture space for holding render data
	glBindTexture(GL_TEXTURE_2D, pipTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, pipWidth, pipHeight,
		0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

	// attach texture buffer
	glBindFramebuffer(GL_FRAMEBUFFER, pipFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
		GL_TEXTURE_2D, pipTexture, 0);

	// attach depth buffer
	glBindRenderbuffer(GL_RENDERBUFFER, pipDepthBuffer);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT,
		pipWidth, pipHeight);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
		GL_RENDERBUFFER, pipDepthBuffer);
}

/** @brief Configures the ImGui context, fonts, backends, and style. */
void initImGui() {
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();

	// configure supported characters
	ImFontGlyphRangesBuilder builder;
	builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
	builder.AddChar(0x2699);
	builder.BuildRanges(&ranges);

	// import font data as header + body styling
	const char* fontPath = "../../assets/DejaVuSansMono.ttf";
	defaultFont = io.Fonts->AddFontFromFileTTF(
		fontPath, 16.0f, nullptr, ranges.Data);
	largeFont = io.Fonts->AddFontFromFileTTF(
		fontPath, 32.0f, nullptr, ranges.Data);

	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

	ImGui_ImplGlfw_InitForOpenGL(window, true);
	ImGui_ImplOpenGL3_Init("#version 330");
	style = &ImGui::GetStyle();
	style->GrabRounding = 5.0f;
	style->FrameRounding = 5.0f;
	style->WindowRounding = 5.0f;
	style->Colors[ImGuiCol_Text] = ImVec4(0.00f, 1.00f, 1.00f, 1.00f);
	style->Colors[ImGuiCol_WindowBg] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
}

/** @brief Compiles all shader programs. */
void initShaders() {
	shader = initStandardShader();
	skyboxShader = initSkyboxShader();
	frameShader = initFrameOverlayShader();
	spriteShader = initSpriteShader();
}

/** @brief Initializes instanced billboards for visible star bodies. */
void initStarBuffer() {
	starTex = Surface::importTexture("../../assets/star.png", true);

	glBindVertexArray(quadVAO); // Use existing quadVAO

	glGenBuffers(1, &instanceVBO);
	glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
	glBufferData(GL_ARRAY_BUFFER, starCapacity * sizeof(glm::vec3),
		nullptr, GL_DYNAMIC_DRAW);

	// Setup instance attribute (location = 2 for position)
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE,
		sizeof(glm::vec3), (void*)0);
	glVertexAttribDivisor(2, 1); // Update per instance
}

/** @brief Initializes shading, rendering, and UI resources. */
void initRenderSuite() {
	initShaders();
	initShadowMap();
	initTrails();
	initStarBuffer();
	initImGui();
}

/** @brief Cleans up OpenGL resources. */
void cleanup() {
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	trailsCleanup();

	glDeleteTextures(1, &starTex);
	glDeleteBuffers(1, &instanceVBO);
	glDeleteVertexArrays(1, &quadVAO);
	glDeleteBuffers(1, &quadVBO);

	shadowMapCleanup();

	glDeleteTextures(1, &pipTexture);
	glDeleteRenderbuffers(1, &pipDepthBuffer);
	glDeleteFramebuffers(1, &pipFBO);

	// delete all surface maps
	for (const std::shared_ptr<Entity>& entity : entities) {
		GLuint tex = entity->surface.getTexture();
		GLuint nor = entity->surface.getNormalMap();
		if (tex)
			glDeleteTextures(1, &tex);
		if (nor)
			glDeleteTextures(1, &nor);
	}
	for (const std::shared_ptr<GravityBody>& body : bodies) {
		GLuint tex = body->surface.getTexture();
		GLuint nor = body->surface.getNormalMap();
		if (tex)
			glDeleteTextures(1, &tex);
		if (nor)
			glDeleteTextures(1, &nor);
	}

	glfwTerminate();
}

/** 
 * @brief Uploads current frame body positions as seen by the camera.
 * 
 * @param [in] camera Camera viewing receiving body positions
 * @returns Number of star billboards produced
 */
static GLsizei updateStarPositions(const Camera& camera) {
	glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);

	std::vector<glm::vec3> positions;
	positions.reserve(frameBodies.size());
	for (const std::shared_ptr<GravityBody>& body : frameBodies) {
		if (body->mass > 1e5f)
			positions.push_back(body->position - camera.position);
	}

	GLsizei size = (GLsizei)positions.size();

	// reallocate buffer if the system requires more stars than it can hold
	if (size > starCapacity) {
		glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(2) * size * sizeof(glm::vec3),
			nullptr, GL_DYNAMIC_DRAW);
		starCapacity = 2 * size;
	}

	glBufferSubData(GL_ARRAY_BUFFER, 0,
		size * sizeof(glm::vec3), positions.data());  // Update positions

	return size;
}

/**
 * @brief Applies flight input to a free-moving camera.
 * 
 * @param [in, out] eye Active camera
 */
static void updateFreeCam(Camera& eye) {
	if (&eye == &camera)
		flyCam(window);
}

/**
 * @brief Positions and orients a camera locked to one or two bodies.
 *
 * @param [in, out] eye Active camera
 */
static void updateLockCam(Camera& eye) {
	rollCamera(eye, window);

	if (eye.atIndex >= frameBodies.size() && eye.atIndex != -1)
		eye.atIndex = 0;

	if (eye.atIndex != -1) {
		std::shared_ptr<GravityBody> body = frameBodies[eye.atIndex];
		if (eye.eyeIndex == -1 || eye.eyeIndex == eye.atIndex) {
			if (body->parentIndex < frameBodies.size() && overheadLock) {
				// camera faces top-down relative to target's ecliptic
				const std::shared_ptr<GravityBody>& parent =
					frameBodies[body->parentIndex];
				Barycenter* bodyBary = body->barycenter;
				Barycenter* parentBary = parent->barycenter;
				const glm::dvec3 bodyPosition = bodyBary ?
					bodyBary->position(frameBodies) : body->position;
				const glm::dvec3 bodyVelocity = bodyBary ?
					bodyBary->velocity(frameBodies) : body->velocity;
				const glm::dvec3 parentPosition = parentBary ?
					parentBary->position(frameBodies) : parent->position;
				const glm::dvec3 parentVelocity = parentBary ?
					parentBary->velocity(frameBodies) : parent->velocity;
				eye.right = glm::normalize(bodyPosition - parentPosition);
				eye.up = glm::normalize(bodyVelocity - parentVelocity);
				eye.direction = glm::cross(eye.up, eye.right);
				eye.right = glm::cross(eye.direction, eye.up);
			}
			Barycenter* bary = body->barycenter;
			// camera centered around either the target itself or a barycenter
			if (eye.mode == LOCK_BARY_CAM && bary)
				eye.position = bary->position(frameBodies) - 
					eye.lockDistanceFactor * body->radius * eye.direction;
			else
				eye.position = body->position - 
					eye.lockDistanceFactor * body->radius * eye.direction;
		}
		else {
			// camera always faces from the observer to the target
			eye.watchFrom(body, frameBodies[eye.eyeIndex]);
		}
	}
}

/**
 * @brief Applies flight input to a gravity-bound camera object.
 * 
 * @param [in, out] eye Active camera
 */
static void updateGravCam(Camera& eye) {
	if (hasPhysics) {
		std::shared_ptr<GravityBody> camBody = bodies[eye.eyeIndex];
		eye.position = camBody->position;

		if (&eye == &camera) {
			flyCam(window);

			bodies[eye.eyeIndex]->position += eye.velocity * deltaTime;
			bodies[eye.eyeIndex]->velocity += eye.velocity;
		}
	}
}

/** 
 * @brief Applies user or simulation updates to
 * camera position and orientation.
 * 
 * @param [in, out] eye Camera to be updated
 */
static void updateCamera(Camera& eye) {
	switch (eye.mode) {
	case FREE_CAM:
		updateFreeCam(eye);
		break;
	case LOCK_PLANET_CAM:
	case LOCK_BARY_CAM:
		updateLockCam(eye);
		break;
	case GRAV_CAM:
		updateGravCam(eye);
		break;
	}
}

/** @brief Draws the simple quad. */
static void drawQuad() {
	glBindVertexArray(quadVAO);
	glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
	glDrawArrays(GL_TRIANGLES, 0, 6); // 6 vertices for a quad
	glBindVertexArray(0);
}

/**
 * @brief Draws star sprites as instanced billboards.
 * 
 * @param [in] camera Viewpoint for rendering
 * @param [in] windowSize Window dimensions in pixels
 */
static void renderBillboards(Camera& camera, glm::ivec2 windowSize) {
	glUseProgram(spriteShader.index);

	// update camera
	glm::mat4 view = glm::mat4(glm::mat3(camera.viewMatrix()));

	setPV(spriteShader, projection, view);
	glUniform2iv(spriteShader.uniforms[WINDOW_SIZE], 1, &windowSize[0]);

	// assign points in space for star billboards 
	// and get the number of billboards to be rendered
	GLsizei numStars = updateStarPositions(camera);

	// load star sprite
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, starTex);
	glUniform1i(spriteShader.uniforms[TEX_MAP], 0);

	// send texture metadata
	glm::ivec2 dims(0,0);
	glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &dims.x);
	glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &dims.y);
	glUniform2iv(spriteShader.uniforms[TEX_SIZE], 1, &dims[0]);

	// draw billboards at the configured locations
	glBindVertexArray(quadVAO);
	glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
	glDrawArraysInstanced(GL_TRIANGLES, 0, 6, numStars);
}

/**
 * @brief Renders the sky, bodies, attached entities, and trails.
 * 
 * @param [in] camera Viewpoint for rendering
 */
static void render(Camera& camera) {
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glDepthFunc(GL_LEQUAL);
	glUseProgram(skyboxShader.index);

	// set camera
	glm::mat4 view = camera.viewMatrix();

	glm::mat4 infiniteView = glm::mat4(glm::mat3(view));
	setPV(skyboxShader, projection, infiniteView);

	glDisable(GL_CULL_FACE);
	Entity::skybox->draw(skyboxShader, MODE_CUBEMAP);
	glDepthFunc(GL_LESS);
	glEnable(GL_CULL_FACE);

	if (doTrails)
		renderTrails(camera);

	// Activate the shader program
	glUseProgram(shader.index);
	glm::vec3 lightPos = frameBodies[0]->position;
	glm::vec3 lightColor = glm::vec3(1.0f);
	glUniform3fv(shader.uniforms[LIGHT_COLOR], 1, &lightColor[0]);
	glUniform1f(shader.uniforms[LIGHT_RADIUS], GLfloat(frameBodies[0]->radius));

	// render gravity bodies
	for (size_t i = 0; i < frameBodies.size(); ++i) {
		if (camera.testObjectVisibility(i)) {
			/**
			 * transformation matrix applied CPU-side
			 * 
			 * note: necessary to retain accuracy of vertex placement and
			 * avoid z-fighting on astronomical scales
			 */ 
			glm::dvec3 bodyPos = frameBodies[i]->position;
			glm::mat4 relativeViewMat = camera.viewMatrix(camera.position - bodyPos);
			glm::vec3 relativeViewPos = camera.position - bodyPos;
			// GPU receives body and light position in view space
			glUniform3fv(shader.uniforms[VIEW_POS], 1, &relativeViewPos[0]);
			glUniform3fv(shader.uniforms[LIGHT_POS], 1, &(lightPos - glm::vec3(bodyPos))[0]);

			// shadows
			if (i != 0)
				renderEclipses(shader, frameBodies[i], i);
			else
				glUniform1i(shader.uniforms[NUM_OCCLUDERS], 0);
			renderShadowMap(shader, frameBodies[i]);

			// push to render pipeline
			setPV(shader, projection, relativeViewMat);
			frameBodies[i]->draw(shader, MODE_TEX);

			glUniform1i(shader.uniforms[USE_SHADOW_MAP], 0);
		}
	}

	// get entities in order of increasing proximity to the camera
	std::map<double, std::shared_ptr<Entity>> orderedEntities;
	for (std::shared_ptr<Entity>& entity : frameEntities) {
		double distance = entity->root ? 
			glm::length(entity->position + entity->root->position - camera.position) :
			glm::length(entity->position - camera.position);
		orderedEntities[distance] = entity;
	}

	glDisable(GL_CULL_FACE);
	for (auto it = orderedEntities.rbegin(); it != orderedEntities.rend(); ++it) {
		std::shared_ptr<Entity> entity = it->second;
		glm::dvec3 bodyPos = entity->root ? entity->position + entity->root->position : entity->position;

		glm::mat4 relativeView = camera.viewMatrix(camera.position - bodyPos);
		glUniform3fv(shader.uniforms[LIGHT_POS], 1, &(lightPos - glm::vec3(bodyPos))[0]);
		
		// shadows
		//renderEclipses(shader, entity);

		double angularSize = camera.calcAngularSize(entity);
		if (windowHeight * angularSize / camera.FOV >= 0.5)
			renderShadowMap(shader, entity);

		// push to render pipeline
		setPV(shader, projection, relativeView);
		entity->draw(shader, MODE_TEX);

		glUniform1i(shader.uniforms[USE_SHADOW_MAP], 0);
	}
}

/** @brief Renders the picture-in-picture secondary view. */
static void renderPIP() {
	// update frame buffer
	glBindFramebuffer(GL_FRAMEBUFFER, pipFBO);
	GLsizei pipWidth = GLsizei(windowWidth * pipSize);
	GLsizei pipHeight = GLsizei(windowHeight * pipSize);
	glViewport(0, 0, pipWidth, pipHeight);

	// update texture buffer
	glBindTexture(GL_TEXTURE_2D, pipTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, pipWidth, pipHeight,
		0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
		GL_TEXTURE_2D, pipTexture, 0);
	glBindRenderbuffer(GL_RENDERBUFFER, pipDepthBuffer);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT,
		pipWidth, pipHeight);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
		GL_RENDERBUFFER, pipDepthBuffer);

	pipCam.updateProjectionMatrix(window);
	render(pipCam);
	if (doStarSprites)
		renderBillboards(pipCam, 
			glm::ivec2(pipSize * windowWidth, pipSize * windowHeight));

	// return to screen buffer
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, windowWidth, windowHeight);

	// render frame buffer contents to the screen
	glUseProgram(frameShader.index);

	// adjust quad shape to occupy bottom right corner
	glm::mat4 pipTransform = glm::translate(glm::mat4(1.0f),
		glm::vec3(1.0f - pipSize, -1.0f + pipSize, 0.0f));
	pipTransform = glm::scale(pipTransform, glm::vec3(pipSize, pipSize, 1.0f));
	glUniformMatrix4fv(frameShader.M, 1, GL_FALSE, &pipTransform[0][0]);
	glBindTexture(GL_TEXTURE_2D, pipTexture);

	drawQuad();  // Assume a quad is already defined for rendering
}

/** @brief Builds and renders ImGui overlays. */
static void drawGUI() {
	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();

	ImGui::NewFrame();

	ImVec2 w1Size, w1Pos;
	ImVec2 w2Size, w2Pos;

	// control menu
	if (showWelcomeMenu) {
		ImGui::SetNextWindowPos(ImVec2(padding, padding));
		ImGui::Begin("Welcome to N-Body Simulator",
			&showWelcomeMenu, ImGuiWindowFlags_AlwaysAutoResize);

		ImGui::TextWrapped("Controls:");
		ImGui::BulletText("WASD - Move the camera through space");
		ImGui::BulletText("Mouse - Pitch/yaw the camera");
		ImGui::BulletText("Q/E - Roll the camera");
		ImGui::BulletText("P - Toggle physics simulation");
		ImGui::BulletText("< / > - Adjust simulation speed");
		ImGui::BulletText("C - Cycle between locked, free, and grav cam");
		ImGui::BulletText("L - Toggle overhead lock on locked cam");
		ImGui::BulletText("T - Toggle trails");
		ImGui::BulletText("[ / ] - Increment up / down celestial bodies");
		ImGui::BulletText("G - Snap to current target");
		ImGui::BulletText("F12 - Toggle these menus");
		ImGui::BulletText("Esc - Exit the program");

		ImGui::Separator();

		if (ImGui::Button("Close")) {
			showWelcomeMenu = false;
		}

		ImGui::SameLine();

		if (ImGui::Button("Open Camera Controls")) {
			showLockIndexMenu = true;
		}
		w1Size = ImGui::GetWindowSize();
		w1Pos = ImGui::GetWindowPos();
		ImGui::End();
	}
	else {
		w1Pos = ImVec2(padding, 0.0f);
	}

	// target selector menu
	if (showLockIndexMenu) {
		ImGui::SetNextWindowPos(
			ImVec2(w1Pos.x, w1Pos.y + w1Size.y + padding));

		const char* windowTitle;
		switch (camera.mode) {
		case LOCK_PLANET_CAM:
		case LOCK_BARY_CAM:
			windowTitle = "Locked Camera";
			break;
		case FREE_CAM:
			windowTitle = "Free Camera";
			break;
		case GRAV_CAM:
			windowTitle = "Gravity-Based Camera";
			break;
		default:
			windowTitle = "";
		}

		ImVec2 titleSize = ImGui::CalcTextSize(windowTitle);
		ImGui::SetNextWindowSize(ImVec2(fmax(w1Size.x, 400.0f), w2Size.y));

		ImGui::Begin(windowTitle, &showLockIndexMenu,
			ImGuiWindowFlags_NoResize |
			ImGuiWindowFlags_AlwaysAutoResize);

		if (camera.mode == LOCK_PLANET_CAM || camera.mode == LOCK_BARY_CAM) {
			ImGui::Text("Select a body of interest:");

			// user access to change a locked camera's position and target
			int numBodies = (int)frameBodies.size() - 2;
			int atIndex = std::max(0, std::min((int)camera.atIndex, numBodies));
			int eyeIndex = std::max(0, std::min((int)camera.eyeIndex, numBodies));
			ImGui::SliderInt("Target", &atIndex, 0, numBodies);
			ImGui::SliderInt("Observer", &eyeIndex, 0, numBodies);

			camera.atIndex = std::max(0, std::min(atIndex, numBodies));
			camera.eyeIndex = std::max(0, std::min(eyeIndex, numBodies));
		}
		else if (camera.mode == FREE_CAM) {
			ImGui::Text("X: %11.3e\nY: %11.3e\nZ: %11.3e",
				camera.position.x, camera.position.y, camera.position.y);
		}
		else if (camera.mode == GRAV_CAM) {
			ImGui::Text("X: %11.3e\nY: %11.3e\nZ: %11.3e\nVel: %11.3e",
				camera.position.x, camera.position.y, camera.position.y,
				glm::length(frameBodies[camera.eyeIndex]->velocity));
		}

		ImGui::Separator();

		if (ImGui::Button("Close")) {
			showLockIndexMenu = false;
		}

		w2Size = ImGui::GetWindowSize();
		w2Pos = ImGui::GetWindowPos();

		ImGui::End();
	}

	// time display
	{
		ImGui::SetNextWindowPos(ImVec2(padding, w2Pos.y + w2Size.y + padding));

		ImGui::Begin("Elapsed Time Display", nullptr,
			ImGuiWindowFlags_NoBackground |
			ImGuiWindowFlags_NoResize |
			ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoTitleBar);

		ImGui::Text("Elapsed time: %.1f yrs", elapsedTime / 86400 / 365.25);
		ImGui::Text("Time Step: %.3f s", frameTime);
		ImGui::Text("Frame Time: %.3f ms", deltaTime * 1000);
		ImGui::Text("%.3f s", elapsedTime);

		ImGui::End();
	}

	// draw the toolbar or the active tool
	switch (toolbarState) {
		case STATE_DEFAULT:
			drawToolbar(&toolbarState, largeFont);
			break;
		case STATE_SANDBOX:
			drawSandboxDialog(&toolbarState);
			break;
		case STATE_PHYSICS:
			drawPhysicsDialog(&toolbarState);
			break;
		default:
			break;
	}

	// render dialogs
	ImGui::EndFrame();
	ImGui::UpdatePlatformWindows();
	ImGui::Render();
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

/** @brief Takes a snapshot of the physics engine for rendering. */
static void updateRenderContext() {
	physicsStart.notify_one(); // if the physics thread is waiting, signal to go

	// capture physics results when they are ready
	std::unique_lock<std::mutex> lock(physicsMutex);
	physicsDone.wait(lock);
	lock.unlock();

	// transfer entities from physics thread to rendering buffers
	frameBodies.clear();
	frameEntities.clear();
	for (const std::shared_ptr<GravityBody>& body : bodies) {
		frameBodies.push_back(std::make_shared<GravityBody>(*body));
		for (const std::shared_ptr<Entity>& entity : entities) {
			if (entity->root == body) {
				frameEntities.push_back(std::make_shared<Entity>(*entity));
				frameEntities[frameEntities.size() - 1]->root = frameBodies[frameBodies.size() - 1];
			}
		}
	}

	if (doTrails)
		updateTrails(frameBodies);
	else
		clearTrails();
}

/** @brief Schedules frame rendering, camera updates, I/O, physics samples. */
void renderLoop() {
	Clock::time_point lastFrameTime = Clock::now();
	Clock::time_point currentTime = Clock::now();

	try {
		while (!glfwWindowShouldClose(window)) {
			if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
				// stop rendering while window is minimized
				glfwWaitEvents();
				continue;
			}

			deltaTime = std::chrono::duration<double>(currentTime - lastFrameTime).count();
			if (deltaTime > MIN_FRAME_TIME) {
				// copy latest physics data to render context
				if (hasPhysics)
					updateRenderContext();

				updateCamera(camera);
				camera.updateProjectionMatrix(window);
				render(camera);
				if (doStarSprites)
					renderBillboards(camera, glm::ivec2(windowWidth, windowHeight));

				updateCamera(pipCam);
				renderPIP();

				lastFrameTime = currentTime;

				drawGUI();

				glfwSwapBuffers(window);
				glfwPollEvents();
			}

			currentTime = Clock::now();
		}
	}
	catch (std::exception e) {
		printf("Render error: %s\n", e.what());
	}
}