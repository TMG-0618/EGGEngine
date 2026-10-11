#pragma once

#include "EGGEngine/Math/MathIncludeFile.h"

namespace CollisionShapes {
	// 衝突判定のための構造体を定義する
	// これらの構造体は、衝突判定アルゴリズムで使用される基本的な形状を表す

	struct Sphere {
		Vector3 center;
		float radius;
	};

	struct Line {
		Vector3 origin;
		Vector3 diff;
	};

	struct Ray {

		Vector3 origin;
		Vector3 diff;
	};

	struct Segment {
		Vector3 origin;
		Vector3 diff;
	};


	struct Plane {
		Vector3 normal;
		float distance;
	};

	struct Triangle {
		Vector3 vertices[3];
	};

	struct AABB {
		Vector3 min;
		Vector3 max;
	};

	struct OBB {

		Vector3 center;
		Vector3 orientations[3];
		Vector3 size;

	};

	struct Spring {
		Vector3 anchor;
		float naturalLength;
		float stiffness;
		float dampingCoefficient;
	};

	struct Ball {
		Vector3 position;
		Vector3 velocity;
		Vector3 acceleration;
		float mass;
		float radius;
		unsigned int color;
	};

	struct Pendulum {
		Vector3 anchor;
		float length;
		float angle;
		float angularVelocity;
		float angularAcceleration;
	};

	struct ConicalPendulum {
		Vector3 anchor;
		float length;
		float halfApexAngle;
		float angle;
		float angularVelocity;

	};

	struct Capsule {
		Segment segment;
		float radius;
	};

}

class Collision {

public:



	static bool IsCollision(const CollisionShapes::Sphere& s1, const CollisionShapes::Sphere& s2);

	static bool IsCollision(const CollisionShapes::Sphere& sphere, const CollisionShapes::Plane& plane);

	static bool IsCollision(const CollisionShapes::Segment& segment, const CollisionShapes::Plane& plane);

	static bool IsCollision(const CollisionShapes::Triangle& triangle, const CollisionShapes::Segment& segment);

	static bool IsCollision(const CollisionShapes::AABB& aabb1, const CollisionShapes::AABB& aabb2);

	static bool IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Sphere& sphere);

	static bool IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Segment& segment);

	static bool IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Ray& ray);

	static bool IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Line& line);

	static bool IsCollision(const CollisionShapes::AABB& aabb, const Vector3& point);

	static bool IsCollision(const CollisionShapes::OBB& obb, const CollisionShapes::Sphere& sphere);

	static bool IsCollision(const CollisionShapes::Segment& segment, const CollisionShapes::OBB& obb);

	static bool IsCollision(const CollisionShapes::Ray& ray, const CollisionShapes::OBB& obb);

	static bool IsCollision(const CollisionShapes::Line& line, const CollisionShapes::OBB& obb);

	static bool IsCollision(const CollisionShapes::OBB& obb1, const CollisionShapes::OBB& obb2);

	static bool IsCollision(const CollisionShapes::Capsule& capsule, const CollisionShapes::Plane& plane);
};

