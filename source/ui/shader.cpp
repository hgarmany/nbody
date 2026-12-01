#include "shader.h"
#include <iostream>

/** @brief Compile and link vertex and fragment sources, report failures. */
static GLuint compileShader(const char* vertSource, const char* fragSource) {
	GLint success;

	GLuint vertShader = glCreateShader(GL_VERTEX_SHADER);
	glShaderSource(vertShader, 1, &vertSource, nullptr);
	glCompileShader(vertShader);

	GLuint fragShader = glCreateShader(GL_FRAGMENT_SHADER);
	glShaderSource(fragShader, 1, &fragSource, nullptr);
	glCompileShader(fragShader);

	glGetShaderiv(vertShader, GL_COMPILE_STATUS, &success);
	if (!success) {
		char infoLog[512];
		glGetShaderInfoLog(vertShader, 512, nullptr, infoLog);
		std::cerr << "Vertex Shader Compilation Error: " <<
			infoLog << std::endl;
	}
	glGetShaderiv(fragShader, GL_COMPILE_STATUS, &success);
	if (!success) {
		char infoLog[512];
		glGetShaderInfoLog(fragShader, 512, nullptr, infoLog);
		std::cerr << "Fragment Shader Compilation Error: " <<
			infoLog << std::endl;
	}

	// link both stages and release temporary shader objects after linking
	GLuint shaderProgram = glCreateProgram();
	glAttachShader(shaderProgram, vertShader);
	glAttachShader(shaderProgram, fragShader);
	glLinkProgram(shaderProgram);

	glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);
	if (!success) {
		char infoLog[512];
		glGetProgramInfoLog(shaderProgram, 512, nullptr, infoLog);
		std::cerr << "Program Linking Error: " << infoLog << std::endl;
	}

	glDeleteShader(vertShader);
	glDeleteShader(fragShader);

	return shaderProgram;
}

/**
 * @brief Builds the surface shader for lighting, eclipses,
 *        and geometric shadows.
 * 
 * @returns Completed shader package
 */
Shader initStandardShader() {
	const char* vertexSource = R"(
		#version 330 core
		layout (location = 0) in vec3 aPos;
		layout (location = 1) in vec3 aNormal;
		layout (location = 2) in vec2 aTex;
		layout (location = 3) in vec3 aTan;
		layout (location = 4) in vec3 aBitan;

		out vec3 FragPos;
		out vec3 Normal;
		out vec3 Tangent;
		out vec3 Bitangent;
		out vec2 TexCoords;
		out float viewDepth;
		out vec4 ShadowCoord;

		uniform mat4 model;
		uniform mat4 view;
		uniform mat4 projection;
		uniform mat4 lightSpaceMatrix;
		uniform float oblateness;

		void main() {
			FragPos = vec3(model * vec4(aPos.x, aPos.y * (1.0 - oblateness), aPos.z, 1.0));
			vec4 viewPos = view * vec4(FragPos, 1.0);
			
			Tangent = normalize(vec3(model * vec4(aTan, 0.0)));
			Bitangent = normalize(vec3(model * vec4(aBitan, 0.0)));
			Normal = normalize(vec3(model * vec4(aNormal, 0.0)));

			TexCoords = aTex;
			
			viewDepth = viewPos.z;
			ShadowCoord = lightSpaceMatrix * vec4(FragPos, 1.0);
			gl_Position = vec4(projection * viewPos);
		}
	)";

	const char* fragmentSource = R"(
		#version 330 core
		in vec3 FragPos;
		in vec3 Normal;
		in vec3 Tangent;
		in vec3 Bitangent;
		in vec2 TexCoords;
		in float viewDepth;
		in vec4 ShadowCoord;

		out vec4 FragColor;

		uniform vec3 objectColor;
		uniform vec4 material;
		uniform vec3 lightColor;
		uniform vec3 lightPos;
		uniform float lightRadius;
		uniform vec3 viewPos;
		uniform vec4 occluders[8];
		uniform int numOccluders;
		uniform sampler2D textureMap;
		uniform sampler2D normalMap;
		uniform int usesTexture;
		uniform int usesNormalMap;
		uniform sampler2D shadowMap;
		uniform int useShadowMap;
		uniform float shadowBias;
		
		const float PI = 3.141592653589793;
		const float EPSILON = 1e-6;

		float geometricShadow(vec3 norm) {
			if (useShadowMap == 0)
				return 1.0;

			vec3 projected = ShadowCoord.xyz / ShadowCoord.w;
			projected = projected * 0.5 + 0.5;
			if (projected.z < 0.0 || projected.z > 1.0 || projected.x < 0.0 || projected.x > 1.0 ||
				projected.y < 0.0 || projected.y > 1.0)
				return 1.0;

			float visibility = 0.0;
			vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
			float lightFacing = max(dot(normalize(norm), normalize(lightPos - FragPos)), 0.0);
			float bias = shadowBias * (1.0 + 4.0 * (1.0 - lightFacing));
			for (int x = -1; x <= 1; ++x) {
				for (int y = -1; y <= 1; ++y) {
					float closestDepth = texture(shadowMap, projected.xy + vec2(x, y) * texelSize).r;
					visibility += projected.z - bias <= closestDepth ? 1.0 : 0.0;
				}
			}
			return visibility / 9.0;
		}

		float eclipseFactor() {
			float thetaLight = abs(atan(lightRadius / length(lightPos - FragPos)));
			float areaLight = PI * thetaLight * thetaLight;
			float totalOcclusion = 0.0;

			for (int i = 0; i < numOccluders; i++) {
				vec3 occluderPos = occluders[i].xyz;
				float occluderRadius = occluders[i].w;

				float thetaOccluder = abs(atan(occluderRadius / length(occluderPos - FragPos)));
				float phi = acos(clamp(dot(normalize(lightPos - FragPos), normalize(occluderPos - FragPos)), 0.0, 1.0));

				float penumbraInner = abs(thetaLight - thetaOccluder);
				float penumbraOuter = thetaLight + thetaOccluder;

				if (thetaOccluder < 1e-9 || phi >= penumbraOuter)
					continue; // no overlap
				if (phi <= penumbraInner)
					return 0.0; // full occlusion
				totalOcclusion += smoothstep(penumbraOuter, penumbraInner, phi);
			}

			return 1.0 - totalOcclusion; // used to modulate lighting
		}

		void main() {
			gl_FragDepth = log(0.9 - viewDepth) / log(1e9 + 0.9);

			// Ambient
			float amb = material.x;

			// Diffuse
			vec3 norm;
			if (usesNormalMap == 1) {
				norm = texture(normalMap, TexCoords).rgb;
				norm = norm * 2.0 - 1.0;
				mat3 TBN = mat3(Tangent, Bitangent, Normal);
				norm = normalize(TBN * norm);
			}
			else {
				norm = normalize(Normal);
			}

			vec3 lightDir = normalize(lightPos - FragPos);
			float diff = material.y * max(dot(norm, lightDir), 0.0);

			// Specular
			vec3 viewDir = normalize(viewPos - FragPos);
			vec3 reflectDir = reflect(-lightDir, norm);
			vec3 halfwayDir = normalize(lightDir + viewDir);  
			float spec = material.z * pow(max(dot(norm, halfwayDir), 0.0), 32);

			float emission = material.w;

			// Final color
			float directLightVisibility = eclipseFactor() * geometricShadow(norm);
			vec3 result = (clamp(amb + (diff + spec) * directLightVisibility, 0.0, 1.0) * lightColor + emission) * objectColor;
			if (usesTexture == 1) {
				vec4 texColor = texture(textureMap, TexCoords);
				FragColor = texColor * vec4(result, 1.0);
			}
			else {
				FragColor = vec4(result, 1.0);
			}
		}
	)";

	GLuint shaderProgram = compileShader(vertexSource, fragmentSource);

	Shader shader;
	glUseProgram(shaderProgram);
	shader.index = shaderProgram;
	shader.M = glGetUniformLocation(shaderProgram, "model");
	shader.V = glGetUniformLocation(shaderProgram, "view");
	shader.P = glGetUniformLocation(shaderProgram, "projection");

	shader.uniforms[LIGHT_POS] =
		glGetUniformLocation(shaderProgram, "lightPos");
	shader.uniforms[LIGHT_COLOR] =
		glGetUniformLocation(shaderProgram, "lightColor");
	shader.uniforms[LIGHT_RADIUS] =
		glGetUniformLocation(shaderProgram, "lightRadius");
	shader.uniforms[OBJ_COLOR] =
		glGetUniformLocation(shaderProgram, "objectColor");
	shader.uniforms[OBJ_MAT] =
		glGetUniformLocation(shaderProgram, "material");
	shader.uniforms[OBJ_OBLATE] =
		glGetUniformLocation(shaderProgram, "oblateness");
	shader.uniforms[VIEW_POS] =
		glGetUniformLocation(shaderProgram, "viewPos");
	shader.uniforms[OCCLUDERS] =
		glGetUniformLocation(shaderProgram, "occluders");
	shader.uniforms[NUM_OCCLUDERS] =
		glGetUniformLocation(shaderProgram, "numOccluders");
	shader.uniforms[SHADOW_MAP] =
		glGetUniformLocation(shaderProgram, "shadowMap");
	shader.uniforms[USE_SHADOW_MAP] =
		glGetUniformLocation(shaderProgram, "useShadowMap");
	shader.uniforms[LIGHT_SPACE_MATRIX] =
		glGetUniformLocation(shaderProgram, "lightSpaceMatrix");
	shader.uniforms[SHADOW_BIAS] =
		glGetUniformLocation(shaderProgram, "shadowBias");
	shader.uniforms[TEX_BOOL] =
		glGetUniformLocation(shaderProgram, "usesTexture");
	shader.uniforms[NORM_BOOL] =
		glGetUniformLocation(shaderProgram, "usesNormalMap");
	shader.uniforms[TEX_MAP] =
		glGetUniformLocation(shaderProgram, "textureMap");
	shader.uniforms[NORMAL_MAP] =
		glGetUniformLocation(shaderProgram, "normalMap");
	glUniform1i(shader.uniforms[SHADOW_MAP], 2);

	return shader;
}

/** @brief Builds the depth-only shader used by geometric shadow passes. */
Shader initShadowMapShader() {
	const char* vertexSource = R"(
		#version 330 core
		layout (location = 0) in vec3 aPos;
		uniform mat4 model;
		uniform mat4 view;
		uniform mat4 projection;
		uniform float oblateness;
		void main() {
			vec3 localPos = vec3(aPos.x, aPos.y * (1.0 - oblateness), aPos.z);
			gl_Position = projection * view * model * vec4(localPos, 1.0);
		}
	)";
	const char* fragmentSource = R"(
		#version 330 core
		void main() { }
	)";

	const GLuint program = compileShader(vertexSource, fragmentSource);
	Shader shadowShader;
	shadowShader.index = program;
	glUseProgram(program);
	shadowShader.M = glGetUniformLocation(program, "model");
	shadowShader.V = glGetUniformLocation(program, "view");
	shadowShader.P = glGetUniformLocation(program, "projection");
	shadowShader.uniforms[OBJ_OBLATE] =
		glGetUniformLocation(program, "oblateness");
	shadowShader.uniforms[TEX_BOOL] =
		glGetUniformLocation(program, "usesTexture");
	shadowShader.uniforms[NORM_BOOL] =
		glGetUniformLocation(program, "usesNormalMap");
	shadowShader.uniforms[TEX_MAP] =
		glGetUniformLocation(program, "textureMap");
	shadowShader.uniforms[NORMAL_MAP] =
		glGetUniformLocation(program, "normalMap");
	return shadowShader;
}

/** @brief Builds the cubemap shader used to render the background. */
Shader initSkyboxShader() {
	const char* vertexSource = R"(
		#version 330 core
		layout (location = 0) in vec3 aPos;

		out vec3 TexCoords;

		uniform mat4 projection;
		uniform mat4 view;

		void main()
		{
			TexCoords = aPos;
			vec4 pos = projection * view * vec4(aPos, 1.0);
			gl_Position = vec4(pos.xyww);  // Keep the depth at the maximum value
		}  
	)";

	const char* fragmentSource = R"(
		#version 330 core
		in vec3 TexCoords;

		out vec4 FragColor;

		uniform samplerCube skybox;

		void main()
		{    
			FragColor = texture(skybox, TexCoords);
		}
	)";

	GLuint shaderProgram = compileShader(vertexSource, fragmentSource);

	Shader shader;
	glUseProgram(shaderProgram);
	shader.index = shaderProgram;
	shader.V = glGetUniformLocation(shaderProgram, "view");
	shader.P = glGetUniformLocation(shaderProgram, "projection");

	shader.uniforms[TEX_MAP] = glGetUniformLocation(shaderProgram, "skybox");

	return shader;
}

/** @brief Builds the shader used to render lines with per-vertex alpha. */
Shader initTrailShader() {
	const char* vertexSource = R"(
		#version 330 core
		layout (location = 0) in vec3 aPos;
		layout (location = 1) in float alpha;

		out float f_alpha;
		out float viewDepth;
		
		uniform mat4 model;
		uniform mat4 view;
		uniform mat4 projection;

		void main() {
			vec4 viewPos = view * model * vec4(aPos, 1.0);
			viewDepth = viewPos.z;
			f_alpha = alpha;

			gl_Position = projection * viewPos;
		}
	)";

	const char* fragmentSource = R"(
		#version 330 core
		in float f_alpha;
		in float viewDepth;

		out vec4 fragColor;

		uniform vec3 color;

		void main() {
			gl_FragDepth = log(0.9 - viewDepth) / log(1e9 + 0.9);

			fragColor = vec4(color, f_alpha); // Fade out trail with alpha
		}
	)";

	GLuint shaderProgram = compileShader(vertexSource, fragmentSource);

	Shader shader;
	glUseProgram(shaderProgram);
	shader.index = shaderProgram;
	shader.M = glGetUniformLocation(shaderProgram, "model");
	shader.V = glGetUniformLocation(shaderProgram, "view");
	shader.P = glGetUniformLocation(shaderProgram, "projection");
	shader.uniforms[OBJ_COLOR] =
		glGetUniformLocation(shaderProgram, "color");

	return shader;
}

/** @brief Builds the shader that composites the picture-in-picture texture. */
Shader initFrameOverlayShader() {
	const char* vertexSource = R"(
		#version 330 core
		layout (location = 0) in vec2 aPos;
		layout (location = 1) in vec2 aTex;

		out vec2 TexCoords;
		
		uniform mat4 model;
		
		void main() {
			TexCoords = aTex;
			gl_Position = model * vec4(aPos.x, aPos.y, 0.0, 1.0); 
			float depth = 2.0 * log(1.0 + gl_Position.w) / log(1e9 + 1.0) - 1.0;
			gl_Position.z = depth * gl_Position.w;
		}  
	)";

	const char* fragmentSource = R"(
		#version 330 core
		in vec2 TexCoords;

		out vec4 FragColor;

		uniform sampler2D textureMap;

		void main() { 
			FragColor = texture(textureMap, TexCoords);
		}
	)";

	GLuint shaderProgram = compileShader(vertexSource, fragmentSource);

	Shader shader;
	glUseProgram(shaderProgram);
	shader.index = shaderProgram;
	shader.M = glGetUniformLocation(shaderProgram, "model");
	shader.uniforms[TEX_MAP] =
		glGetUniformLocation(shaderProgram, "textureMap");

	return shader;
}

/** @brief Builds the instanced shader used to draw star billboards. */
Shader initSpriteShader() {
	const char* vertexSource = R"(
		#version 330 core

		layout (location = 0) in vec3 aPos;       // Quad vertex position (local space)
		layout (location = 1) in vec2 aTexCoord;  // Texture coordinates
		layout (location = 2) in vec3 instancePos; // Per-instance world position

		out vec2 TexCoord;

		uniform mat4 view;          // View matrix (without translation)
		uniform mat4 projection;
		uniform ivec2 windowSize;
		uniform ivec2 texSize;

		void main() {
			gl_Position = projection * view * vec4(instancePos, 1.0);

			TexCoord = aTexCoord;
	
			// scale the sprite based on window and texture dimensions
			vec2 ndcOffset = vec2(aPos.x * texSize.x / windowSize.x, aPos.y * texSize.y / windowSize.y);

			// Compute the final position of the sprite in clip space (considering its aspect ratio)
			gl_Position.xy += ndcOffset * gl_Position.w; // Scale correctly in perspective
			
			float depth = 2.0 * log(1.0 + gl_Position.w) / log(1e9 + 1.0) - 1.0;
			gl_Position.z = depth * gl_Position.w;
		}

	)";

	const char* fragmentSource = R"(
		#version 330 core

		in vec2 TexCoord;
		out vec4 FragColor;

		uniform sampler2D billboardTexture;

		void main() {
			FragColor = texture(billboardTexture, TexCoord);
			if (FragColor.a < 0.01)
				discard;
		}
	)";

	GLuint shaderProgram = compileShader(vertexSource, fragmentSource);

	Shader shader;
	glUseProgram(shaderProgram);
	shader.index = shaderProgram;
	shader.V = glGetUniformLocation(shaderProgram, "view");
	shader.P = glGetUniformLocation(shaderProgram, "projection");
	shader.uniforms[U_FOV] =
		glGetUniformLocation(shaderProgram, "aspect");
	shader.uniforms[WINDOW_SIZE] =
		glGetUniformLocation(shaderProgram, "windowSize");
	shader.uniforms[TEX_SIZE] =
		glGetUniformLocation(shaderProgram, "texSize");
	shader.uniforms[TEX_MAP] =
		glGetUniformLocation(shaderProgram, "billboardTexture");

	return shader;
}