#pragma once

namespace EGGEngine {

    class EditorWindow
    {
    public:
        virtual ~EditorWindow() = default;

        virtual void Update() {}
        virtual void Draw() = 0;

        virtual const char* GetName() const = 0;

        bool IsOpen() const { return isOpen_; }
        void SetOpen(bool open) { isOpen_ = open; }

    protected:
        bool isOpen_ = true;
    };

}