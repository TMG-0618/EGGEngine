// ============================================================
// EGGEngine AngelScript : .as の色付け・補完 (VSCode の拡張機能)
//   ・名前の種類 (型・関数・ローカル変数・引数・メンバ変数など) を読んで色を付ける (semantic tokens)
//   ・ワークスペースの *.as と as.predefined からクラス・enum・メンバを集めておき、別のファイルの型も分かるようにする
//   ・補完 : KeyCode:: / Input:: / transform. / gameObject.transform. などの後ろに、使える物の一覧を出す (completion.js)
//   ・引数のヒント : 関数の ( の中で、引数の名前と型・説明を出す / ホバー : 名前の上で、宣言と説明を出す
//   ・説明は、スクリプトのコメント → リファレンスから作った docs.json の順に探す
//   ・ほかの AngelScript の拡張機能 (補完用の angel-lsp など) と一緒に入れても、色はこちらを使う。
//     補完・引数のヒントは、angel-lsp が入っていたら出さない (二重になるので。設定 eggAngelscript.completion で変えられる)
// ============================================================
'use strict';
const vscode = require('vscode');
const { analyze, createDb } = require('./analyzer');
const completion = require('./completion');
let docs = {};
try { docs = require('./docs.json'); } catch (e) { /* 無くても動く */ }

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
    ++workspaceVersion;
}

function scheduleRebuild() {
    if (rebuildTimer) clearTimeout(rebuildTimer);
    rebuildTimer = setTimeout(() => { rebuildTimer = null; workspaceDb = buildDb(null); ++workspaceVersion; provider.fire(); }, 300);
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

// ============================================================
// 補完・引数のヒント・ホバー
// ============================================================
let completionCache = { key: '', index: null };

// このファイルを今の中身で読んだ、名前の表
function indexFor(document) {
    const key = document.uri.toString() + '#' + document.version + '#' + workspaceVersion;
    if (completionCache.key === key) return completionCache.index;
    const db = completion.createDb();
    const self = document.uri.toString();
    for (const [uri, text] of fileTexts) {
        if (uri === self) continue;
        try { completion.collect(text, db, fileLabel(uri)); } catch (e) { /* 読めないファイルは飛ばす */ }
    }
    try { completion.collect(document.getText(), db, fileLabel(self)); } catch (e) { /* 書きかけ */ }
    const index = new completion.Index(db, docs);
    completionCache = { key, index };
    return index;
}
let workspaceVersion = 0;

function fileLabel(uri) {
    const path = vscode.Uri.parse(uri).path;
    const i = path.lastIndexOf('/Assets/Scripts/');
    return i >= 0 ? path.slice(i + 1) : path.slice(path.lastIndexOf('/') + 1);
}

const KIND = {
    function: vscode.CompletionItemKind.Function,
    method: vscode.CompletionItemKind.Method,
    constructor: vscode.CompletionItemKind.Constructor,
    field: vscode.CompletionItemKind.Field,
    property: vscode.CompletionItemKind.Property,
    variable: vscode.CompletionItemKind.Variable,
    local: vscode.CompletionItemKind.Variable,
    enumMember: vscode.CompletionItemKind.EnumMember,
    enum: vscode.CompletionItemKind.Enum,
    class: vscode.CompletionItemKind.Class,
    namespace: vscode.CompletionItemKind.Module,
};
const isCallable = (sym) => sym.kind === 'function' || sym.kind === 'method' || sym.kind === 'constructor';

// 説明の Markdown (宣言 + 説明 + 引数 + 戻り値)
function documentation(index, list) {
    const md = new vscode.MarkdownString();
    const sigs = list.slice(0, 6).map((s) => s.sig);
    md.appendCodeblock(sigs.join('\n') + (list.length > 6 ? `\n// ほか ${list.length - 6} 個` : ''), 'angelscript');
    const doc = index.docOf(list[0]) || list.map((s) => index.docOf(s)).find((d) => d);
    if (doc) {
        if (doc.summary) md.appendMarkdown('\n' + escapeMd(doc.summary) + '\n');
        if (doc.params && doc.params.length) {
            md.appendMarkdown('\n' + doc.params.map(([n, d]) => `- \`${n}\` : ${escapeMd(d)}`).join('\n') + '\n');
        }
        if (doc.returns) md.appendMarkdown(`\n戻り値 : ${escapeMd(doc.returns)}\n`);
    }
    const where = list[0].container ? list[0].container : '';
    if (list[0].file && !/as\.predefined$/.test(list[0].file)) md.appendMarkdown(`\n*${escapeMd(list[0].file)}*`);
    else if (where && list[0].kind !== 'local') md.appendMarkdown(`\n*${escapeMd(where)}*`);
    return md;
}
function escapeMd(s) { return String(s).replace(/([\\`*_{}\[\]<>#|])/g, '\\$1'); }

function completionEnabled() {
    const mode = vscode.workspace.getConfiguration('eggAngelscript').get('completion', 'auto');
    if (mode === 'off') return false;
    if (mode === 'on') return true;
    return !vscode.extensions.getExtension('sashi0034.angel-lsp');
}

const completionProvider = {
    provideCompletionItems(document, position, token, context) {
        if (!completionEnabled()) return undefined;
        const index = indexFor(document);
        const offset = document.offsetAt(position);
        const text = document.getText();
        // ':' 1 つだけで呼ばれたときは出さない (:: になってから)
        if (context.triggerKind === vscode.CompletionTriggerKind.TriggerCharacter && context.triggerCharacter === ':' &&
            text.slice(offset - 2, offset) !== '::') return undefined;
        const result = completion.complete(index, text, offset, context.triggerKind === vscode.CompletionTriggerKind.Invoke);
        if (!result) return undefined;
        const nextChar = text.charAt(offset + 0);
        const items = [];
        for (const list of result.items) {
            const sym = list[0];
            const label = { label: sym.name };
            if (isCallable(sym)) label.detail = `(${sym.params || ''})` + (list.length > 1 ? ` +${list.length - 1}` : '');
            if (sym.type && sym.kind !== 'enumMember') label.description = sym.type;
            else if (sym.kind === 'enumMember') label.description = sym.sig.includes('=') ? sym.sig.split('=')[1].trim() : '';
            const item = new vscode.CompletionItem(label, KIND[sym.kind] || vscode.CompletionItemKind.Text);
            item.documentation = documentation(index, list);
            item.detail = sym.sig;
            // 自分のクラスの物・メンバ変数を先に
            const order = sym.kind === 'local' ? '0' : sym.kind === 'field' || sym.kind === 'property' ? '1' : sym.kind === 'method' ? '2' : '3';
            item.sortText = order + sym.name.toLowerCase();
            if (isCallable(sym) && nextChar !== '(') {
                const hasArgs = list.some((s) => completion.splitParams(s.params || '').length > 0);
                item.insertText = new vscode.SnippetString(sym.name + (hasArgs ? '($0)' : '()$0'));
                if (hasArgs) item.command = { command: 'editor.action.triggerParameterHints', title: '引数のヒント' };
            }
            items.push(item);
        }
        return new vscode.CompletionList(items, false);
    },
};

const signatureProvider = {
    provideSignatureHelp(document, position) {
        if (!completionEnabled()) return undefined;
        const index = indexFor(document);
        const r = completion.signatureAt(index, document.getText(), document.offsetAt(position));
        if (!r) return undefined;
        const help = new vscode.SignatureHelp();
        const callable = r.list.filter(isCallable);
        if (!callable.length) return undefined;
        for (const sym of callable) {
            const info = new vscode.SignatureInformation(sym.sig);
            const doc = index.docOf(sym);
            const params = completion.splitParams(sym.params || '');
            const md = new vscode.MarkdownString();
            if (doc && doc.summary) md.appendMarkdown(escapeMd(doc.summary));
            info.documentation = md;
            let from = sym.sig.indexOf('(') + 1;
            for (const p of params) {
                const start = sym.sig.indexOf(p, from);
                if (start < 0) { info.parameters.push(new vscode.ParameterInformation(p)); continue; }
                const name = (/([A-Za-z_]\w*)\s*(=.*)?$/.exec(p) || [])[1];
                const pdoc = doc && doc.params ? doc.params.find(([n]) => n === name) : null;
                info.parameters.push(new vscode.ParameterInformation([start, start + p.length], pdoc ? pdoc[1] : undefined));
                from = start + p.length;
            }
            help.signatures.push(info);
        }
        // 引数の数が足りる物を選ぶ
        let active = help.signatures.findIndex((s) => s.parameters.length > r.active);
        if (active < 0) active = 0;
        help.activeSignature = active;
        help.activeParameter = r.active;
        return help;
    },
};

const hoverProvider = {
    provideHover(document, position) {
        const range = document.getWordRangeAtPosition(position, /[A-Za-z_]\w*/);
        if (!range) return undefined;
        const text = document.getText();
        const end = document.offsetAt(range.end);
        const line = document.lineAt(position.line).text.slice(0, range.start.character);
        if (completion.insideCommentOrString(line)) return undefined;
        const index = indexFor(document);
        const segs = completion.parseChainBackward(text.slice(0, end));
        if (!segs || !segs.length) return undefined;
        const ctx = completion.contextAt(text, end);
        const after = text.slice(end).match(/^\s*\(/);
        let list = completion.lookupMember(index, segs, text.slice(0, end), ctx, !!after);
        if (!list || !list.length) return undefined;
        // 型の名前なら、クラス / enum の説明
        return new vscode.Hover(documentation(index, list), range);
    },
};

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

    const angel = [{ language: 'angelscript' }, { pattern: '**/*.as' }];
    context.subscriptions.push(vscode.languages.registerCompletionItemProvider(angel, completionProvider, '.', ':'));
    context.subscriptions.push(vscode.languages.registerSignatureHelpProvider(angel, signatureProvider, { triggerCharacters: ['(', ','], retriggerCharacters: [','] }));
    context.subscriptions.push(vscode.languages.registerHoverProvider(angel, hoverProvider));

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
