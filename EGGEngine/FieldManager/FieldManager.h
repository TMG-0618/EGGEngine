#pragma once
#include"EGGEngine/Math/MathIncludeFile.h"
#include"EGGEngine/Collision/Collision.h"
#include <vector>

struct AccelerationField {

	Vector3 acceleration;
	CollisionShapes::AABB area;

};

class FieldManager
{

public:

	FieldManager() = default;
	~FieldManager() = default;

	void AddAccelerationField(const AccelerationField& field) {
		accelerationFields_.push_back(field);
	}

	const std::vector<AccelerationField>& GetAccelerationFields() const {
		return accelerationFields_;
	}

private:

	std::vector<AccelerationField> accelerationFields_;

};

