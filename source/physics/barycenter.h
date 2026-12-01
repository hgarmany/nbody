#pragma once

#include "gravitybody.h"

class TwoBodyBarycenter : public Barycenter {
protected:
	size_t secondary;
public:
	/** @brief Create a center-of-mass group from two body indices. */
	TwoBodyBarycenter(size_t a, size_t b);

	/**
	 * @brief Set the secondary member of the pair.
	 * 
	 * @param [in] secondary Index of the secondary body
	 */
	void add(size_t secondary) {
		this->secondary = secondary;
	}

	double mass(context& context);
	glm::dvec3 position(context& context);
	glm::dvec3 velocity(context& context);
	double apparentMass(context& context, size_t observer);
	void positionOffset(context& context, glm::dvec3 offset);
	void velocityOffset(context& context, glm::dvec3 offset);
};

class ComplexBarycenter : public Barycenter {
protected:
	std::vector<size_t> secondaries;
public:
	ComplexBarycenter(size_t primary, size_t secondary);
	ComplexBarycenter(size_t primary, std::vector<size_t> secondaries);
	ComplexBarycenter(std::vector<size_t> indices);

	/**
	 * @brief Add a secondary member to the barycentric complex.
	 * 
	 * @param [in] secondary Index of the secondary body
	 */
	void add(size_t secondary) {
		if (std::find(secondaries.begin(), secondaries.end(), secondary) ==
			secondaries.end())
			secondaries.push_back(secondary);
	}

	double mass(context& context);
	glm::dvec3 position(context& context);
	glm::dvec3 velocity(context& context);
	double apparentMass(context& context, size_t observer);
	void positionOffset(context& context, glm::dvec3 offset);
	void velocityOffset(context& context, glm::dvec3 offset);
};