#pragma once

namespace EGGEngine {

    class EditorWindow
    {
    public:
        virtual ~EditorWindow() = default;

        virtual void Update() {}
        virtual void Draw() = 0;
        // エンジンの終了時 (Editor::Finalize。DirectXCommon::Finalize より前) に呼ばれる。
        // GPU の資源 (プレビューの描画先など) を持っているウィンドウは、ここで手放す (デバイスより後まで残ると解放漏れになる)
        virtual void Finalize() {}

        virtual const char* GetName() const = 0;

        bool IsOpen() const { return isOpen_; }
        void SetOpen(bool open) { isOpen_ = open; }

    protected:
        bool isOpen_ = true;
    };

}