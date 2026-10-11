#include "Collision.h"
#include"EGGEngine/Math/MathIncludeFile.h"
#include <cmath>
#include<algorithm>
#include<limits>

bool Collision::IsCollision(const CollisionShapes::Sphere& s1, const CollisionShapes::Sphere& s2) {

	float distance = Vector3::Length(Vector3::Subtract(s2.center, s1.center));

	if (distance <= s1.radius + s2.radius) {
		return true;
	}
	return false;
}

bool Collision::IsCollision(const CollisionShapes::Sphere& sphere, const CollisionShapes::Plane& plane) {

	float dist = Vector3::Dot(plane.normal, sphere.center) - plane.distance;

	float absDist = std::fabs(dist);

	return absDist <= sphere.radius;

}

bool Collision::IsCollision(const CollisionShapes::Segment& segment, const CollisionShapes::Plane& plane) {

	float dot = Vector3::Dot(segment.diff, plane.normal);

	if (dot == 0.0f) {
		return false;
	}

	float t = (plane.distance - Vector3::Dot(segment.origin, plane.normal)) / Vector3::Dot(segment.diff, plane.normal);

	if (t >= 0.0f && t <= 1.0f) {
		return true;
	}

	return false;
}


bool Collision::IsCollision(const CollisionShapes::Triangle& triangle, const CollisionShapes::Segment& segment) {

	Vector3 v01 = Vector3::Subtract(triangle.vertices[1], triangle.vertices[0]);
	Vector3 v02 = Vector3::Subtract(triangle.vertices[2], triangle.vertices[0]);

	Vector3 normal = Vector3::Cross(v01, v02);

	normal = Vector3::Normalize(normal);
	// 2. 平面方程式の距離 D を求める (平面積: Dot(normal, P) - D = 0 -> D = Dot(normal, v0))
	float planeDistance = Vector3::Dot(normal, triangle.vertices[0]);

	// 3. 線分と平面の交差チェック (既存の Segment vs Plane のロジック)
	float denominator = Vector3::Dot(segment.diff, normal);

	// 線分と平面が平行な場合は当たらない
	if (std::fabs(denominator) < 0.00001f) {
		return false;
	}

	// 交点までの媒介変数 t を求める
	float t = (planeDistance - Vector3::Dot(segment.origin, normal)) / denominator;

	// 線分の範囲（0.0 ～ 1.0）になければ、平面と交差していない
	if (t < 0.0f || t > 1.0f) {
		return false;
	}

	// 4. 実際の交点 p を計算
	Vector3 p = Vector3::Add(segment.origin, Vector3::Multiply(t, segment.diff));

	// ------------------------------------------------------------------------
	// ステップ2: 交点 p が三角形の内側にあるか判定する（送られた画像のロジック）
	// ------------------------------------------------------------------------

	// 各頂点から次の頂点へのベクトル
	// v01 は上で計算済み
	Vector3 v12 = Vector3::Subtract(triangle.vertices[2], triangle.vertices[1]);
	Vector3 v20 = Vector3::Subtract(triangle.vertices[0], triangle.vertices[2]);

	// 各頂点から交点pへのベクトル
	Vector3 v0p = Vector3::Subtract(p, triangle.vertices[0]);
	Vector3 v1p = Vector3::Subtract(p, triangle.vertices[1]);
	Vector3 v2p = Vector3::Subtract(p, triangle.vertices[2]);

	// 各辺と交点pのクロス積を取る
	Vector3 cross01 = Vector3::Cross(v01, v1p);
	Vector3 cross12 = Vector3::Cross(v12, v2p);
	Vector3 cross20 = Vector3::Cross(v20, v0p);

	// すべての小三角形のクロス積が、面の法線と同じ方向を向いているか（ドット積が0以上か）
	if (Vector3::Dot(cross01, normal) >= 0.0f &&
		Vector3::Dot(cross12, normal) >= 0.0f &&
		Vector3::Dot(cross20, normal) >= 0.0f) {

		return true; // 衝突！
	}

	return false;
}

bool Collision::IsCollision(const CollisionShapes::AABB& aabb1, const CollisionShapes::AABB& aabb2) {

	if ((aabb1.min.x <= aabb2.max.x && aabb1.max.x >= aabb2.min.x) &&
		(aabb1.min.y <= aabb2.max.y && aabb1.max.y >= aabb2.min.y) &&
		(aabb1.min.z <= aabb2.max.z && aabb1.max.z >= aabb2.min.z)) {
		return true;
	}

	return false;
}

bool Collision::IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Sphere& sphere) {

	Vector3 closestPoint{
		std::clamp(sphere.center.x,aabb.min.x,aabb.max.x),
		std::clamp(sphere.center.y,aabb.min.y,aabb.max.y),
		std::clamp(sphere.center.z,aabb.min.z,aabb.max.z),
	};

	float distance = Vector3::Length(Vector3::Subtract(closestPoint, sphere.center));

	if (distance <= sphere.radius) {
		return true;
	}

	return false;
}


bool Collision::IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Segment& segment) {

	float txMin, txMax, tyMin, tyMax, tzMin, tzMax;

	// X軸: diffが0の場合(軸に平行)は、originがAABBの範囲内かで±∞を設定
	if (std::fabs(segment.diff.x) < 1e-8f) {
		if (segment.origin.x < aabb.min.x || segment.origin.x > aabb.max.x) return false;
		txMin = -std::numeric_limits<float>::infinity();
		txMax = std::numeric_limits<float>::infinity();
	} else {
		txMin = (aabb.min.x - segment.origin.x) / segment.diff.x;
		txMax = (aabb.max.x - segment.origin.x) / segment.diff.x;
	}

	// Y軸
	if (std::fabs(segment.diff.y) < 1e-8f) {
		if (segment.origin.y < aabb.min.y || segment.origin.y > aabb.max.y) return false;
		tyMin = -std::numeric_limits<float>::infinity();
		tyMax = std::numeric_limits<float>::infinity();
	} else {
		tyMin = (aabb.min.y - segment.origin.y) / segment.diff.y;
		tyMax = (aabb.max.y - segment.origin.y) / segment.diff.y;
	}

	// Z軸
	if (std::fabs(segment.diff.z) < 1e-8f) {
		if (segment.origin.z < aabb.min.z || segment.origin.z > aabb.max.z) return false;
		tzMin = -std::numeric_limits<float>::infinity();
		tzMax = std::numeric_limits<float>::infinity();
	} else {
		tzMin = (aabb.min.z - segment.origin.z) / segment.diff.z;
		tzMax = (aabb.max.z - segment.origin.z) / segment.diff.z;
	}

	Vector3 tNear{
		std::min(txMin, txMax),
		std::min(tyMin, tyMax),
		std::min(tzMin, tzMax),
	};

	Vector3 tFar{
		std::max(txMin, txMax),
		std::max(tyMin, tyMax),
		std::max(tzMin, tzMax),
	};

	float tMin = std::max(std::max(tNear.x, tNear.y), tNear.z);
	float tMax = std::min(std::min(tFar.x, tFar.y), tFar.z);

	if (tMin <= tMax && tMax >= 0.0f && tMin <= 1.0f) {
		return true;
	}

	return false;
}

bool Collision::IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Ray& ray) {
	float txMin, txMax, tyMin, tyMax, tzMin, tzMax;

	// X軸: diffが0の場合(軸に平行)は、originがAABBの範囲内かで±∞を設定
	if (std::fabs(ray.diff.x) < 1e-8f) {
		if (ray.origin.x < aabb.min.x || ray.origin.x > aabb.max.x) return false;
		txMin = -std::numeric_limits<float>::infinity();
		txMax = std::numeric_limits<float>::infinity();
	} else {
		txMin = (aabb.min.x - ray.origin.x) / ray.diff.x;
		txMax = (aabb.max.x - ray.origin.x) / ray.diff.x;
	}

	// Y軸
	if (std::fabs(ray.diff.y) < 1e-8f) {
		if (ray.origin.y < aabb.min.y || ray.origin.y > aabb.max.y) return false;
		tyMin = -std::numeric_limits<float>::infinity();
		tyMax = std::numeric_limits<float>::infinity();
	} else {
		tyMin = (aabb.min.y - ray.origin.y) / ray.diff.y;
		tyMax = (aabb.max.y - ray.origin.y) / ray.diff.y;
	}

	// Z軸
	if (std::fabs(ray.diff.z) < 1e-8f) {
		if (ray.origin.z < aabb.min.z || ray.origin.z > aabb.max.z) return false;
		tzMin = -std::numeric_limits<float>::infinity();
		tzMax = std::numeric_limits<float>::infinity();
	} else {
		tzMin = (aabb.min.z - ray.origin.z) / ray.diff.z;
		tzMax = (aabb.max.z - ray.origin.z) / ray.diff.z;
	}

	Vector3 tNear{
		std::min(txMin, txMax),
		std::min(tyMin, tyMax),
		std::min(tzMin, tzMax),
	};

	Vector3 tFar{
		std::max(txMin, txMax),
		std::max(tyMin, tyMax),
		std::max(tzMin, tzMax),
	};

	float tMin = std::max(std::max(tNear.x, tNear.y), tNear.z);
	float tMax = std::min(std::min(tFar.x, tFar.y), tFar.z);

	if (tMin <= tMax && tMax >= 0.0f) {
		return true;
	}

	return false;
}

bool Collision::IsCollision(const CollisionShapes::AABB& aabb, const CollisionShapes::Line& line) {
	float txMin, txMax, tyMin, tyMax, tzMin, tzMax;

	// X軸: diffが0の場合(軸に平行)は、originがAABBの範囲内かで±∞を設定
	if (std::fabs(line.diff.x) < 1e-8f) {
		if (line.origin.x < aabb.min.x || line.origin.x > aabb.max.x) return false;
		txMin = -std::numeric_limits<float>::infinity();
		txMax = std::numeric_limits<float>::infinity();
	} else {
		txMin = (aabb.min.x - line.origin.x) / line.diff.x;
		txMax = (aabb.max.x - line.origin.x) / line.diff.x;
	}

	// Y軸
	if (std::fabs(line.diff.y) < 1e-8f) {
		if (line.origin.y < aabb.min.y || line.origin.y > aabb.max.y) return false;
		tyMin = -std::numeric_limits<float>::infinity();
		tyMax = std::numeric_limits<float>::infinity();
	} else {
		tyMin = (aabb.min.y - line.origin.y) / line.diff.y;
		tyMax = (aabb.max.y - line.origin.y) / line.diff.y;
	}

	// Z軸
	if (std::fabs(line.diff.z) < 1e-8f) {
		if (line.origin.z < aabb.min.z || line.origin.z > aabb.max.z) return false;
		tzMin = -std::numeric_limits<float>::infinity();
		tzMax = std::numeric_limits<float>::infinity();
	} else {
		tzMin = (aabb.min.z - line.origin.z) / line.diff.z;
		tzMax = (aabb.max.z - line.origin.z) / line.diff.z;
	}

	Vector3 tNear{
		std::min(txMin, txMax),
		std::min(tyMin, tyMax),
		std::min(tzMin, tzMax),
	};

	Vector3 tFar{
		std::max(txMin, txMax),
		std::max(tyMin, tyMax),
		std::max(tzMin, tzMax),
	};

	float tMin = std::max(std::max(tNear.x, tNear.y), tNear.z);
	float tMax = std::min(std::min(tFar.x, tFar.y), tFar.z);

	if (tMin <= tMax) {
		return true;
	}

	return false;
}

bool Collision::IsCollision(const CollisionShapes::OBB& obb, const CollisionShapes::Sphere& sphere) {

	Matrix4x4 obbWorldMatrix;
	obbWorldMatrix = Matrix4x4::MakeOBBWorldMatrix(obb.center, obb.orientations);
	Matrix4x4 obbWorldMatrixInverse;
	obbWorldMatrixInverse = Matrix4x4::Inverse(obbWorldMatrix);

	Vector3 centerInOBBLocalSpace = Matrix4x4::Transform(sphere.center, obbWorldMatrixInverse);

	CollisionShapes::AABB aabbOBBLocal{
		{ -obb.size.x, -obb.size.y, -obb.size.z },
		{ obb.size.x,obb.size.y,obb.size.z },
	};

	CollisionShapes::Sphere sphereOBBLocal{
		centerInOBBLocalSpace,
		sphere.radius
	};

	return IsCollision(aabbOBBLocal, sphereOBBLocal);
}

bool Collision::IsCollision(const CollisionShapes::Segment& segment, const CollisionShapes::OBB& obb) {
	Matrix4x4 obbWorldMatrix;
	obbWorldMatrix = Matrix4x4::MakeOBBWorldMatrix(obb.center, obb.orientations);
	Matrix4x4 obbWorldMatrixInverse;
	obbWorldMatrixInverse = Matrix4x4::Inverse(obbWorldMatrix);

	Vector3 localOrigin = Matrix4x4::Transform(segment.origin, obbWorldMatrixInverse);
	Vector3 localEnd = Matrix4x4::Transform(Vector3::Add(segment.origin, segment.diff), obbWorldMatrixInverse);

	CollisionShapes::AABB localAABB{
		{-obb.size.x,-obb.size.y,-obb.size.z},
		{obb.size.x,obb.size.y,obb.size.z},
	};

	CollisionShapes::Segment localSegment{
		localOrigin,
		Vector3::Subtract(localEnd,localOrigin),
	};

	return IsCollision(localAABB, localSegment);
}

bool Collision::IsCollision(const CollisionShapes::Ray& ray, const CollisionShapes::OBB& obb) {
	Matrix4x4 obbWorldMatrix;
	obbWorldMatrix = Matrix4x4::MakeOBBWorldMatrix(obb.center, obb.orientations);
	Matrix4x4 obbWorldMatrixInverse;
	obbWorldMatrixInverse = Matrix4x4::Inverse(obbWorldMatrix);

	Vector3 localOrigin = Matrix4x4::Transform(ray.origin, obbWorldMatrixInverse);
	Vector3 localEnd = Matrix4x4::Transform(Vector3::Add(ray.origin, ray.diff), obbWorldMatrixInverse);

	CollisionShapes::AABB localAABB{
		{-obb.size.x,-obb.size.y,-obb.size.z},
		{obb.size.x,obb.size.y,obb.size.z},
	};

	CollisionShapes::Ray localRay{
		localOrigin,
		Vector3::Subtract(localEnd,localOrigin),
	};

	return IsCollision(localAABB, localRay);
}

bool Collision::IsCollision(const CollisionShapes::Line& line, const CollisionShapes::OBB& obb) {
	Matrix4x4 obbWorldMatrix;
	obbWorldMatrix = Matrix4x4::MakeOBBWorldMatrix(obb.center, obb.orientations);
	Matrix4x4 obbWorldMatrixInverse;
	obbWorldMatrixInverse = Matrix4x4::Inverse(obbWorldMatrix);

	Vector3 localOrigin = Matrix4x4::Transform(line.origin, obbWorldMatrixInverse);
	Vector3 localEnd = Matrix4x4::Transform(Vector3::Add(line.origin, line.diff), obbWorldMatrixInverse);

	CollisionShapes::AABB localAABB{
		{-obb.size.x,-obb.size.y,-obb.size.z},
		{obb.size.x,obb.size.y,obb.size.z},
	};

	CollisionShapes::Line localLine{
		localOrigin,
		Vector3::Subtract(localEnd,localOrigin),
	};

	return IsCollision(localAABB, localLine);
}

bool Collision::IsCollision(const CollisionShapes::OBB& obb1, const CollisionShapes::OBB& obb2) {
	Vector3 axes[] = {
		// 面法線 6本
		obb1.orientations[0],
		obb1.orientations[1],
		obb1.orientations[2],
		obb2.orientations[0],
		obb2.orientations[1],
		obb2.orientations[2],

		// クロス積 9本
		Vector3::Cross(obb1.orientations[0], obb2.orientations[0]),
		Vector3::Cross(obb1.orientations[0], obb2.orientations[1]),
		Vector3::Cross(obb1.orientations[0], obb2.orientations[2]),
		Vector3::Cross(obb1.orientations[1], obb2.orientations[0]),
		Vector3::Cross(obb1.orientations[1], obb2.orientations[1]),
		Vector3::Cross(obb1.orientations[1], obb2.orientations[2]),
		Vector3::Cross(obb1.orientations[2], obb2.orientations[0]),
		Vector3::Cross(obb1.orientations[2], obb2.orientations[1]),
		Vector3::Cross(obb1.orientations[2], obb2.orientations[2]),
	};

	for (auto& axis : axes) {

		if (Vector3::Dot(axis, axis) < 1e-6f) continue;

		// OBBを軸に投影した影の長さ
		float L1 = std::abs(Vector3::Dot(Vector3::Multiply( obb1.size.x, obb1.orientations[0]), axis))
			+ std::abs(Vector3::Dot(Vector3::Multiply(obb1.size.y, obb1.orientations[1]), axis))
			+ std::abs(Vector3::Dot(Vector3::Multiply(obb1.size.z, obb1.orientations[2]), axis));

		float L2 = std::abs(Vector3::Dot(Vector3::Multiply(obb2.size.x, obb2.orientations[0]), axis))
			+ std::abs(Vector3::Dot(Vector3::Multiply(obb2.size.y, obb2.orientations[1]), axis))
			+ std::abs(Vector3::Dot(Vector3::Multiply(obb2.size.z, obb2.orientations[2]), axis));

		// 中心間距離を軸に投影
		Vector3 diff = Vector3::Subtract(obb2.center, obb1.center);
		float distance = std::abs(Vector3::Dot(diff, axis));

		// 分離軸が見つかれば衝突していない
		if (distance > L1 + L2) {
			return false;
		}
	}

	// 全軸で重なっていた＝衝突
	return true;
}

// ファイルの末尾などに追加してください

bool Collision::IsCollision(const CollisionShapes::Capsule& capsule, const CollisionShapes::Plane& plane) {
	// 1. 始点（前フレームの位置）の平面からの符号付き距離
	float distStart = Vector3::Dot(plane.normal, capsule.segment.origin) - plane.distance;

	// 2. 終点（現フレームの位置）の平面からの符号付き距離
	Vector3 endPoint = Vector3::Add(capsule.segment.origin, capsule.segment.diff);
	float distEnd = Vector3::Dot(plane.normal, endPoint) - plane.distance;

	// A. 始点と終点が平面をまたいでいる場合（符号が異なる、または片方が平面上）
	if (distStart * distEnd <= 0.0f) {
		return true;
	}

	// B. またいでいないが、どちらかの端点が平面にめり込んでいる場合（絶対距離が半径以下）
	if (std::fabs(distStart) <= capsule.radius || std::fabs(distEnd) <= capsule.radius) {
		return true;
	}

	return false;
}

bool Collision::IsCollision(const CollisionShapes::AABB& aabb, const Vector3& point) {

	if (point.x >= aabb.min.x && point.x <= aabb.max.x &&
		point.y >= aabb.min.y && point.y <= aabb.max.y &&
		point.z >= aabb.min.z && point.z <= aabb.max.z) {
		return true;
	}

	return false;
}