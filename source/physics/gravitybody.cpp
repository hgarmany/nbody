#include "gravitybody.h"
#include "barycenter.h"
#include <stdexcept>

context bodies, frameBodies;

/** @brief Initializes a body without assigning an orbital state. */
GravityBody::GravityBody(double mass) {
	parentIndex = -1;
	trail = nullptr;
	barycenter = nullptr;
	this->mass = mass;
	gravityType = POINT;
	radius = j2 = 0.0;
	oblateness = 0.0f;
	hasCustomAxisymmetricData = false;
	momentOfInertia = angularMomentum = torque = nextTorque = glm::dvec3(0.0);
}

/** 
 * @brief Converts orbital elements to a barycentrically consistent
 *        Cartesian state.
 * 
 * @param [in] mass Mass in kg of the new body
 * @param [in] orbit Keplerian orbital parameters for the new body
 * @param [in] parentIndex Body around which the new body should orbit
 * @param [in] addToBary Switch for adding the new body to a barycenter
 */
GravityBody::GravityBody(
	double mass,
	Orbit orbit,
	size_t parentIndex,
	bool addToBary)
{
	this->parentIndex = parentIndex;
	trail = nullptr;
	barycenter = nullptr;
	this->mass = mass;
	gravityType = POINT;
	radius = j2 = 0.0;
	oblateness = 0.0f;
	hasCustomAxisymmetricData = false;
	momentOfInertia = angularMomentum = torque = nextTorque = glm::dvec3(0.0);

	// select the parent's center-of-mass frame when it already has companions
	const std::shared_ptr<GravityBody>& parent = bodies[parentIndex];
	glm::dvec3 parentPos, parentVel;
	double parentMass;

	Barycenter* parentBary = parent->barycenter;
	if (parentBary) {
		parentPos = parentBary->position(bodies);
		parentVel = parentBary->velocity(bodies);
		parentMass = parentBary->mass(bodies);
	}
	else {
		parentPos = parent->position;
		parentVel = parent->velocity;
		parentMass = parent->mass;
	}

	double massRatio = mass / parentMass;

	// equations sourced from René Schwarz
	// "Keplerian Orbit Elements -> Cartesian State Vectors"
	float eccentricAnomaly =
		rootSolver<float>(orbit.func, orbit.derivFunc, 0.0f);
	float trueAnomaly = 2 * atan2f(
		sqrtf(1.0f + orbit.eccentricity) * sinf(eccentricAnomaly * 0.5f),
		sqrtf(1.0f - orbit.eccentricity) * cosf(eccentricAnomaly * 0.5f));
	double distance = orbit.semiMajorAxis *
		(1.0 - (double)(orbit.eccentricity * cosf(eccentricAnomaly)));
	double parentOffset = distance * massRatio;
	double apparentMass = parentMass * distance * distance /
		((distance + parentOffset) * (distance + parentOffset));
	double gravParameter = G * apparentMass;

	// motion relative to the orbital frame
	glm::dvec2 velDirection = glm::dvec2(-sinf(eccentricAnomaly),
		sqrtf(1 - orbit.eccentricity * orbit.eccentricity)
		* cosf(eccentricAnomaly));
	glm::dvec2 velInFrame =
		sqrt(gravParameter * orbit.semiMajorAxis) / distance * velDirection;
	glm::dvec2 positionInFrame =
		distance * glm::dvec2(cosf(trueAnomaly), sinf(trueAnomaly));

	// motion rotated out to world space
	float sinX = sinf(orbit.inclination);
	float sinY = sinf(orbit.anLongitude);
	float sinZ = sinf(orbit.argPeriapsis);
	float cosX = cosf(orbit.inclination);
	float cosY = cosf(orbit.anLongitude);
	float cosZ = cosf(orbit.argPeriapsis);

	glm::mat4 rotate = glm::mat4(
		cosY * cosZ - sinY * cosX * sinZ,
		sinY * sinX,
		-cosY * sinZ - sinY * cosX * cosZ,
		0.0f,

		sinX * sinZ,
		cosX,
		sinX * cosZ,
		0.0f,

		sinY * cosZ + cosY * cosX * sinZ,
		-cosY * sinX,
		-sinY * sinZ + cosY * cosX * cosZ,
		0.0f,

		0.0f, 0.0f, 0.0f, 1.0f
	);

	rotQuat = glm::dquat(rotate);

	glm::dvec3 orbitalVelocity =
		rotate * glm::dvec4(-velInFrame.x, 0.0f, velInFrame.y, 0.0f);

	velocity = orbitalVelocity + parentVel;

	// offset the parent system so the new orbit preserves its center of mass
	if (parentBary)
		parentBary->velocityOffset(bodies, -orbitalVelocity * massRatio);
	else
		parent->velocity -= orbitalVelocity * massRatio;

	glm::dvec3 orbitalPosition =
		rotate * glm::dvec4(-positionInFrame.x, 0.0f, positionInFrame.y, 0.0f);
	position = orbitalPosition + parentPos;
	prevPosition = position;

	if (parentBary) {
		parentBary->positionOffset(bodies, -orbitalPosition * massRatio);
		if (addToBary)
			parentBary->add(bodies.size());
	}
	else {
		parent->position -= orbitalPosition * massRatio;
		if (addToBary)
			parent->barycenter =
				new ComplexBarycenter(parentIndex, bodies.size());
	}
}

/**
 * @brief Converts world angular momentum to body-frame angular velocity.
 */
glm::dvec3 GravityBody::getRotVelocity() {
	glm::dmat3 inverseInertialTensor(
		1.0 / momentOfInertia.x, 0.0, 0.0,
		0.0, 1.0 / momentOfInertia.y, 0.0,
		0.0, 0.0, 1.0 / momentOfInertia.z
	);

	return inverseInertialTensor *
		(glm::transpose(glm::mat3_cast(rotQuat)) * angularMomentum);
}

/*
std::vector<MaterialLayer> GravityBody::makeLayers() {
	// g / cm3
	double coreDensity = 11.0f, mantleDensity = 4.0f, crustDensity = 3.0f;


}

void GravityBody::initTidalParams() {
	std::vector<MaterialLayer> layers = makeLayers();

	glm::float64 meanRadius = radius * (1 - oblateness * 0.5);

	// volume-weighted effective shear modulus and viscosity
	glm::float64 effShearMod = 0;
	glm::float64 effViscosity = 0;
	for (const auto& layer : layers) {
		glm::float64 volFrac = (pow(layer.outerRadius, 3) - pow(layer.innerRadius, 3));
		effShearMod += volFrac * layer.shearMod;
		effViscosity += volFrac * layer.viscosity;
	}

	glm::float64 density = mass / ((4.0 / 3.0) * pi * pow(radius, 3));
	glm::float64 surfaceGravity = G * mass / (radius * radius);
	loveNumber = float(1.5 / (1.0 + (19.0 * effShearMod) / (2.0 * density * surfaceGravity * radius)));

	glm::float64 distance = glm::distance(position, bodies[parentIndex]->position);
	glm::float64 speed = glm::distance(velocity, bodies[parentIndex]->velocity);
	glm::float64 semiMajorAxis = 1.0 / (2.0 / distance - speed * speed / (G * bodies[parentIndex]->mass));

	double omega = 1 / sqrt(semiMajorAxis * semiMajorAxis * semiMajorAxis / (G * bodies[parentIndex]->mass)); // orbital velocity, rad/s
	qualityFactor = float(effShearMod / (omega * effViscosity));
}
*/

/** @brief Initializes the body's J2 coefficient from principal inertia. */
void GravityBody::initJ2() {
	if (hasCustomAxisymmetricData)
		return;
	j2 = (momentOfInertia.y - momentOfInertia.x) / (mass * radius * radius);
}

/**
 * @brief Initializes inertia from measured data or the selected shape model.
 */
void GravityBody::initI() {
	if (hasCustomAxisymmetricData)
		return;

	if (gravityType == OBLATE_SPHERE) {
		double polarRadius = radius * (1 - oblateness);
		double equatorialMoment =
			0.2 * mass * (radius * radius + polarRadius * polarRadius);
		double polarMoment = 0.4 * mass * radius * radius;
		momentOfInertia =
			glm::dvec3(equatorialMoment, polarMoment, equatorialMoment);
	}
	else if (gravityType == CUBOID) {
		double xSq = scale.x * scale.x;
		double ySq = scale.y * scale.y;
		double zSq = scale.z * scale.z;
		momentOfInertia =
			(mass / 12) * glm::dvec3(ySq + zSq, xSq + zSq, xSq + ySq);
	}
	else {
		momentOfInertia = glm::dvec3(0.4 * mass * radius * radius);
	}
}

/**
 * @brief Computes quaternion rate from orientation and
 *        angular momentum estimates.
 * 
 * @param [in] orientation Sample vector describing object's orientation
 * @param [in] momentum Sample vector describing object's angular momentum
 * @returns Quaternion rate at the estimated conditions
 */
glm::dquat GravityBody::rotateDeriv(
	const glm::dquat& orientation,
	const glm::dvec3& momentum)
{
	glm::dmat3 rotMatrix = glm::mat3_cast(orientation);

	// angular momentum in body frame
	glm::dvec3 momentumBody = glm::transpose(rotMatrix) * momentum;

	// angular velocity in body frame
	glm::dvec3 velocityBody = {
		momentumBody.x / momentOfInertia.x,
		momentumBody.y / momentOfInertia.y,
		momentumBody.z / momentOfInertia.z
	};
	
	// angular velocity in world frame
	glm::dvec3 velocityWorld = rotMatrix * velocityBody;

	return glm::dquat(0, velocityWorld.x, velocityWorld.y, velocityWorld.z)
		* orientation * 0.5;
}

/**
 * @brief Integrates rigid-body orientation and momentum over a time step.
 *        Accurate over wide time steps and extended simulations.
 * 
 * @param [in] dt Time step in seconds
 */
void GravityBody::rotateRK4(double dt) {
	// evaluate the four Runge-Kutta stages using intermediate states
	glm::dquat k1 = rotateDeriv(rotQuat, angularMomentum);
	glm::dquat k2 = rotateDeriv(
		glm::normalize(rotQuat + k1 * dt * 0.5),
		angularMomentum + torque * dt * 0.5);
	glm::dquat k3 = rotateDeriv(
		glm::normalize(rotQuat + k2 * dt * 0.5),
		angularMomentum + torque * dt * 0.5);
	glm::dquat k4 = rotateDeriv(
		glm::normalize(rotQuat + k3 * dt),
		angularMomentum + torque * dt);

	glm::dquat rotationChange = (k1 + k2 * 2.0 + k3 * 2.0 + k4) * (dt / 6.0);
	rotQuat = glm::normalize(rotQuat + rotationChange); // new orientation quat
	angularMomentum += torque * dt;
}

/**
 * @brief Writes over oblate sphere information with custom properties.
 *        Object retains its visual flatness but behaves according to new
 *        mass distribution.
 * 
 * @param [in] j2 Dimensionless second zonal harmonic
 * @param [in] normalizedPolarMoment Polar moment divided by mr2
 * @param [in] referenceRadius Radius at which the coefficients are defined
 */
void GravityBody::setCustomAxisymmetricData(
	double j2,
	double normalizedPolarMoment,
	double referenceRadius)
{
	if (gravityType != OBLATE_SPHERE || mass <= 0.0 ||
		radius <= 0.0 || referenceRadius <= 0.0)
		throw std::invalid_argument("Custom axisymmetric data requires"
			"positive mass, polar moment, and reference/body radii on an"
			"oblate body");

	// convert from the reference radius to the equatorial radius
	const double referenceScale =
		(referenceRadius / radius) * (referenceRadius / radius);
	j2 *= referenceScale;
	normalizedPolarMoment *= referenceScale;

	if (momentOfInertia == glm::dvec3(0.0))
		initI();
	const glm::dvec3 angularVelocity = getRotVelocity();
	// recover dimensional moments
	const double mr2 = mass * radius * radius;
	const double polarMoment = normalizedPolarMoment * mr2;
	const double equatorialMoment = polarMoment - j2 * mr2;
	if (polarMoment <= 0.0 || equatorialMoment <= 0.0)
		throw std::invalid_argument("Custom J2 and polar moment imply a"
			" non-positive equatorial moment");

	// preserve current angular velocity while replacing the inertia tensor
	hasCustomAxisymmetricData = true;
	this->j2 = j2;
	momentOfInertia =
		glm::dvec3(equatorialMoment, polarMoment, equatorialMoment);
	angularMomentum = rotQuat * (momentOfInertia * angularVelocity);
}

/** 
 * @brief Draws the object according to Entity rules,
 *        with an additional instruction for flattening a spheroid.
 * 
 * @param [in, out] shader Rendering program to draw the object
 * @param [in] mode Render mode (texture, solid)
 */
void GravityBody::draw(Shader& shader, uint8_t mode) {
	glUniform1f(shader.uniforms[OBJ_OBLATE], oblateness);

	((Entity*)this)->draw(shader, mode);
}