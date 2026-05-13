#pragma once
#include"Vector3.h"
#include"Matrix4x4.h"
#include"Input.h"

class DebugCamera{

private:

	Vector3 rotation_ = { 0.0f,0.0f,0.0f };

	Vector3 translation = { 0.0f,0.0f,-50.0f };

	Matrix4x4 viewMatrix_ = Matrix4x4::MakeIdentity();
	
	//射影行列
	Matrix4x4 projectionMatrix_ = Matrix4x4::MakeIdentity();

	Input input_;

public:

	void Initialize();

	void Update();

};

