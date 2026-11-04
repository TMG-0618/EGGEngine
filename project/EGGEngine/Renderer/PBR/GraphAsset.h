#pragma once
// ============================================================
// GraphAsset : ノードのグラフ 1 ファイル分 (エディタのグラフのウィンドウが使う窓口)
//
//   MaterialGraphAsset (マテリアル、.matgraph.json) と PostEffectAsset (ポストエフェクト、.postfx.json) が実装する。
//   グラフをいじったら MarkEdited。保存・読み直し・シェーダーの状態を、どちらも同じ形で扱えるようにする
// ============================================================
#include <string>

#include "EGGEngine/Renderer/PBR/MaterialGraph.h"

namespace EGGEngine {

    class GraphAsset {
    public:
        virtual ~GraphAsset() = default;

        virtual const std::string& GetPath() const = 0;
        virtual MaterialGraph::Graph& GetGraph() = 0;
        virtual const MaterialGraph::Graph& GetGraph() const = 0;
        virtual void MarkEdited() = 0;
        virtual bool HasUnsavedChanges() const = 0;
        virtual bool Save() = 0;                // ファイルに書く
        virtual bool Reload() = 0;              // ファイルから読み直す (いじった物は捨てる)

        virtual bool IsCompiling() const = 0;
        virtual bool IsUpToDate() const = 0;    // 今のグラフのシェーダーで描けている
        virtual const std::string& GetError() const = 0;    // 直近のエラー。無ければ空
    };

} // namespace EGGEngine
