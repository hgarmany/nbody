#include "barycenter.h"

/**
 * @brief Select the more massive member as primary and initialize its trail.
 * 
 * @param [in] a Index of first body
 * @param [in] b Index of second body 
 */
TwoBodyBarycenter::TwoBodyBarycenter(size_t a, size_t b) {
	if (bodies.size() < a || bodies.size() < b) {
		primary = -1;
		secondary = -1;
	}
	else if (bodies[a]->mass >= bodies[b]->mass) {
		primary = a;
		secondary = b;

		bodies[a]->barycenter = this;
	}
	else {
		primary = b;
		secondary = a;

		bodies[b]->barycenter = this;
	}

	glm::vec3 newColor = bodies[primary]->trail->color;

	if (primary % 3 == 0)
		newColor.r = newColor.r > 0.5f ? newColor.r - 0.5f : newColor.r + 0.5f;
	if (primary % 3 == 1)
		newColor.g = newColor.g > 0.5f ? newColor.g - 0.5f : newColor.g + 0.5f;
	if (primary % 3 == 2)
		newColor.b = newColor.b > 0.5f ? newColor.b - 0.5f : newColor.b + 0.5f;

	primaryOrbit = new Trail(newColor, primary);
}

/**
 * @brief Sums the masses of the barycentric pair.
 * 
 * @param [in] context Set of bodies
 * @returns Total mass of the barycentric system
 */
double TwoBodyBarycenter::mass(context& context) {
	return context[primary]->mass + context[secondary]->mass;
}

/**
 * @brief Calculates the center of mass of the barycentric pair.
 *
 * @param [in] context Set of bodies
 * @returns Center of mass position
 */
glm::dvec3 TwoBodyBarycenter::position(context& context) {
	return (context[primary]->mass * context[primary]->position +
		context[secondary]->mass * context[secondary]->position) /
		(context[primary]->mass + context[secondary]->mass);
}

/**
 * @brief Calculates the velocity of
 *        the center of mass of the barycentric pair.
 *
 * @param [in] context Set of bodies
 * @returns Center of mass velocity
 */
glm::dvec3 TwoBodyBarycenter::velocity(context& context) {
	return (context[primary]->mass * context[primary]->velocity +
		context[secondary]->mass * context[secondary]->velocity) /
		(context[primary]->mass + context[secondary]->mass);
}

/**
 * @brief Calculates the effective mass of the pair as it concerns the
 *        gravitational acceleration experienced by an observing object
 *
 * @param [in] context Set of bodies
 * @param [in] observer Index of the observing object
 * @returns Effective mass of the system
 */
double TwoBodyBarycenter::apparentMass(context& context, size_t observer) {
	glm::dvec3 com = (context[primary]->mass * context[primary]->position +
		context[secondary]->mass * context[secondary]->position) /
		(context[primary]->mass + context[secondary]->mass);
	double d1 = glm::distance(context[primary]->position, com);
	double d2 = glm::distance(context[secondary]->position, com);

	if (observer == primary)
		return context[secondary]->mass * (d1 * d1) / ((d1 + d2) * (d1 + d2));
	if (observer == secondary)
		return context[primary]->mass * (d2 * d2) / ((d1 + d2) * (d1 + d2));
	return context[primary]->mass + context[secondary]->mass;
}

/**
 * @brief Moves both objects in the barycentric pair by the same offset.
 * 
 * @param [in] context Set of bodies
 * @param [in] offset Relative change in position
 */
void TwoBodyBarycenter::positionOffset(context& context, glm::dvec3 offset) {
	context[primary]->position -= offset;
	context[secondary]->position -= offset;
}

/**
 * @brief Changes the velocity of both objects in the barycentric pair.
 *
 * @param [in] context Set of bodies
 * @param [in] offset Relative change in velocity
 */
void TwoBodyBarycenter::velocityOffset(context& context, glm::dvec3 offset) {
	context[primary]->velocity -= offset;
	context[secondary]->velocity -= offset;
}

/**
 * @brief Initialize a barycenter with a known primary and a secondary.
 *
 * @param primary [in] index of primary body
 * @param secondary [in] index of secondary body
 */
ComplexBarycenter::ComplexBarycenter(size_t primary, size_t secondary) {
	this->primary = primary;
	this->secondaries.push_back(secondary);

	bodies[primary]->barycenter = this;

	Trail* primaryTrail = bodies[primary]->trail;
	if (primaryTrail) {
		glm::vec3 newColor = bodies[primary]->trail->color;

		if (primary % 3 == 0)
			newColor.r = newColor.r > 0.5f ?
				newColor.r - 0.5f : newColor.r + 0.5f;
		if (primary % 3 == 1)
			newColor.g = newColor.g > 0.5f ?
				newColor.g - 0.5f : newColor.g + 0.5f;
		if (primary % 3 == 2)
			newColor.b = newColor.b > 0.5f ?
				newColor.b - 0.5f : newColor.b + 0.5f;

		primaryOrbit = new Trail(newColor, primary);
	}
	else {
		const glm::vec3 newColor = glm::vec3(primary % 10 * 0.1f,
			(3 + primary % 10) * 0.1f, (7 + primary % 10) * 0.1f);
		primaryOrbit = new Trail(newColor, primary);
	}
}

/**
 * @brief Initialize a barycenter with a known primary and
 *        a list of secondaries.
 *
 * @param primary [in] index of primary body
 * @param secondaries [in] list of indices of secondary bodies
 */
ComplexBarycenter::ComplexBarycenter(
	size_t primary,
	std::vector<size_t> secondaries)
{
	this->primary = primary;
	this->secondaries = secondaries;

	bodies[primary]->barycenter = this;
	primaryOrbit = new Trail(bodies[primary]->trail->color, primary);
}

/**
 * @brief Initialize a barycenter from a list of bodies;
 *        The most massive member is made the primary.
 *
 * @param indices [in] list of indices of bodies
 */
/** @brief Choose the most massive member as primary from a body list. */
ComplexBarycenter::ComplexBarycenter(std::vector<size_t> indices) {
	double highestMass = 0.0;
	size_t highestMassIndex = -1;
	for (size_t i : indices) {
		if (bodies[i]->mass > highestMass) {
			highestMass = bodies[i]->mass;
			highestMassIndex = i;
		}
	}
	primary = highestMassIndex;
	bodies.erase(bodies.begin() + highestMassIndex);
	secondaries = indices;

	bodies[primary]->barycenter = this;
	primaryOrbit = new Trail(bodies[primary]->trail->color, primary);
}

/**
 * @brief Sums the masses of the barycentric system.
 *
 * @param [in] context Set of bodies
 * @returns Total mass of the barycentric system
 */
double ComplexBarycenter::mass(context& context) {
	double mass = context[primary]->mass;
	for (size_t secondary : secondaries)
		mass += context[secondary]->mass;
	return mass;
}

/**
 * @brief Calculates the center of mass of the barycentric system.
 *
 * @param [in] context Set of bodies
 * @returns Center of mass position
 */
glm::dvec3 ComplexBarycenter::position(context& context) {
	double mass = context[primary]->mass;
	glm::dvec3 massWeightedPos =
		context[primary]->mass * context[primary]->position;
	for (size_t secondary : secondaries) {
		mass += context[secondary]->mass;
		massWeightedPos +=
			context[secondary]->mass * context[secondary]->position;
	}
	return massWeightedPos / mass;
}

/**
 * @brief Calculates the velocity of
 *        the center of mass of the barycentric system.
 *
 * @param [in] context Set of bodies
 * @returns Center of mass velocity
 */
glm::dvec3 ComplexBarycenter::velocity(context& context) {
	double mass = context[primary]->mass;
	glm::dvec3 massWeightedVel =
		context[primary]->mass * context[primary]->velocity;
	for (size_t secondary : secondaries) {
		mass += context[secondary]->mass;
		massWeightedVel +=
			context[secondary]->mass * context[secondary]->velocity;
	}
	return massWeightedVel / mass;
}

/**
 * @brief Calculates the effective mass of the system as it concerns the
 *        gravitational acceleration experienced by an observing object
 *
 * @param [in] context Set of bodies
 * @param [in] observer Index of the observing object
 * @returns Effective mass of the system
 */
double ComplexBarycenter::apparentMass(context& context, size_t observer) {
	glm::dvec3 netAcceleration(0.0);

	if (observer != primary) {
		glm::dvec3 r =
			context[primary]->position - context[observer]->position;
		double d = glm::length(r);
		netAcceleration +=
			context[primary]->mass * glm::normalize(r) / (d * d);
	}
	for (size_t secondary : secondaries) {
		if (observer != secondary) {
			glm::dvec3 r =
				context[secondary]->position - context[observer]->position;
			double d = glm::length(r);
			netAcceleration +=
				context[secondary]->mass * glm::normalize(r) / (d * d);
		}
	}

	glm::dvec3 com = position(context);
	double comDistance = glm::distance(context[observer]->position, com);

	return glm::length(netAcceleration) * comDistance * comDistance;
}

/**
 * @brief Moves all objects in the barycentric system by the same offset.
 *
 * @param [in] context Set of bodies
 * @param [in] offset Relative change in position
 */
void ComplexBarycenter::positionOffset(context& context, glm::dvec3 offset) {
	context[primary]->position -= offset;
	for (size_t secondary : secondaries)
		context[secondary]->position -= offset;
}

/**
 * @brief Changes the velocity of all objects in the barycentric system.
 *
 * @param [in] context Set of bodies
 * @param [in] offset Relative change in velocity
 */
void ComplexBarycenter::velocityOffset(context& context, glm::dvec3 offset) {
	context[primary]->velocity -= offset;
	for (size_t secondary : secondaries)
		context[secondary]->velocity -= offset;
}