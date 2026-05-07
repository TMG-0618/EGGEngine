#pragma once

struct Vector2 {
    float x;
    float y;

    // ベクトル演算
    Vector2 operator+(const Vector2& other) const;
    Vector2 operator+(float scalar) const;
    Vector2 operator-(const Vector2& other) const;
    Vector2 operator-(float scalar) const;
    Vector2 operator*(const Vector2& other)const;
    Vector2 operator*(float scalar) const;
    Vector2 operator/(const Vector2& other)const;
    Vector2 operator/(float scalar) const;
    Vector2& operator+=(const Vector2& other);
    Vector2& operator+=(float scalar);
    Vector2& operator-=(const Vector2& other);
    Vector2& operator-=(float scalar);
    Vector2& operator*=(const Vector2& other);
    Vector2& operator*=(float scalar);
    Vector2& operator/=(const Vector2& other);
    Vector2& operator/=(float scalar);

    //比較演算子
    bool operator==(const Vector2& other) const; 
    bool operator!=(const Vector2& other) const; 

    // ベクトル長さ
    float Length() const;

    // 正規化（長さを1にする）
    Vector2 Normalize() const;

    // 内積
    static float Dot(const Vector2& a, const Vector2& b);

    //外積
    static float Cross(const Vector2& a, const Vector2& b);

    //距離
    static float Distance(const Vector2& a, const Vector2& b);

    //距離の二乗
    static float DistanceSquared(const Vector2& a, const Vector2& b);

    //回転
    Vector2 Rotate(float radians) const; 

    //線形補完
    static Vector2 Lerp(const Vector2& a, const Vector2& b, float t);

};

