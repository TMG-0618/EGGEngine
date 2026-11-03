// ============================================================
// EGGEngine AngelScript : .as の色付け (VSCode の拡張機能)
//   ・名前の種類 (型・関数・ローカル変数・引数・メンバ変数など) を読んで色を付ける (semantic tokens)
//   ・ワークスペースの *.as と as.predefined からクラス・enum・メンバを集めておき、別のファイルの型も分かるようにする
//   ・ほかの AngelScript の拡張機能 (補完用の angel-lsp など) と一緒に入れても、色はこちらを使う
// ============================================================
'use strict';
const vscode = require('vscode');
const { analyze, createDb } = require('./analyzer');

const TOKEN_TYPES = ['namespace', 'class', 'enum', 'interface', 'struct', 'typeParameter', 'type', 'parameter', 'variable',
    'property', 'enumMember', 'function', 'method'];
const TOKEN_MODIFIERS = ['declaration', 'readonly', 'static', 'defaultLibrary'];
const legend = new vscode.SemanticTokensLegend(TOKEN_TYPES, TOKEN_MODIFIERS);

let workspaceDb = createDb();
const fileTexts = new Map();    // ワークスペースのファイル → 中身 (開いていない物)
let rebuildTimer = null;

function buildDb(excludeUri) {
    const db = createDb();
    for (const [uri, text] of fileTexts) {
        if (uri === excludeUri) continue;
        try { analyze(text, db, true); } catch (e) { /* 読めないファイルは飛ばす */ }
    }
    return db;
}

async function loadWorkspace() {
    fileTexts.clear();
    const uris = await vscode.workspace.findFiles('{**/*.as,**/as.predefined}', '**/node_modules/**', 2000);
    for (const uri of uris) {
        try {
            const bytes = await vscode.workspace.fs.readFile(uri);
            fileTexts.set(uri.toString(), Buffer.from(bytes).toString('utf8'));
        } catch (e) { /* 消えたファイルなど */ }
    }
    workspaceDb = buildDb(null);
}

function scheduleRebuild() {
    if (rebuildTimer) clearTimeout(rebuildTimer);
    rebuildTimer = setTimeout(() => { rebuildTimer = null; workspaceDb = buildDb(null); provider.fire(); }, 300);
}

// workspaceDb をこのファイルの分だけ書き換えたコピー (開いている最中の中身を使う)
function dbFor(document) {
    const key = document.uri.toString();
    const db = fileTexts.has(key) ? buildDb(key) : cloneDb(workspaceDb);
    analyze(document.getText(), db, true);
    return db;
}

function cloneDb(src) {
    const db = createDb();
    for (const [k, v] of src.types) db.types.set(k, v);
    for (const n of src.namespaces) db.namespaces.add(n);
    for (const [k, v] of src.classes) db.classes.set(k, { fields: new Set(v.fields), methods: new Set(v.methods), bases: [...v.bases] });
    for (const [k, v] of src.enums) db.enums.set(k, new Set(v));
    return db;
}

class Provider {
    constructor() {
        this.emitter = new vscode.EventEmitter();
        this.onDidChangeSemanticTokens = this.emitter.event;
    }
    fire() { this.emitter.fire(); }
    provideDocumentSemanticTokens(document) {
        const builder = new vscode.SemanticTokensBuilder(legend);
        let tokens = [];
        try {
            tokens = analyze(document.getText(), dbFor(document), false);
        } catch (e) {
            console.error('[EGG AngelScript]', e);
        }
        tokens.sort((a, b) => a.line - b.line || a.col - b.col);
        let lastLine = -1, lastEnd = -1;
        for (const t of tokens) {
            if (t.line === lastLine && t.col < lastEnd) continue;   // 重なりは最初の物だけ
            const type = TOKEN_TYPES.indexOf(t.type);
            if (type < 0) continue;
            let mods = 0;
            for (const m of t.modifiers) { const i = TOKEN_MODIFIERS.indexOf(m); if (i >= 0) mods |= 1 << i; }
            builder.push(t.line, t.col, t.length, type, mods);
            lastLine = t.line;
            lastEnd = t.col + t.length;
        }
        return builder.build();
    }
}
const provider = new Provider();

function activate(context) {
    const selector = [{ language: 'angelscript' }, { pattern: '**/*.as' }];
    let registration = vscode.languages.registerDocumentSemanticTokensProvider(selector, provider, legend);
    // 後から登録した物が使われるので、ほかの拡張機能が起動し終わった頃にもう一度登録する
    const reRegister = () => {
        registration.dispose();
        registration = vscode.languages.registerDocumentSemanticTokensProvider(selector, provider, legend);
    };
    setTimeout(reRegister, 2500);
    setTimeout(reRegister, 8000);
    context.subscriptions.push({ dispose: () => registration.dispose() });
    context.subscriptions.push(vscode.extensions.onDidChange(() => setTimeout(reRegister, 1000)));

    loadWorkspace().then(() => provider.fire());
    const watcher = vscode.workspace.createFileSystemWatcher('{**/*.as,**/as.predefined}');
    const reload = async (uri) => {
        try {
            const bytes = await vscode.workspace.fs.readFile(uri);
            fileTexts.set(uri.toString(), Buffer.from(bytes).toString('utf8'));
        } catch (e) {
            fileTexts.delete(uri.toString());
        }
        scheduleRebuild();
    };
    watcher.onDidChange(reload);
    watcher.onDidCreate(reload);
    watcher.onDidDelete((uri) => { fileTexts.delete(uri.toString()); scheduleRebuild(); });
    context.subscriptions.push(watcher);
}

function deactivate() {}

module.exports = { activate, deactivate };
