// ============================================================
// analyzer.js : AngelScript を読んで、名前ごとの色の種類 (semantic token) を決める
//   ・型 (class / enum)・名前空間・関数 / メソッド・ローカル変数・引数・メンバ変数 (property)・enum の値
//   ・宣言は「型 名前」の並びで見分ける (AngelScript では、識別子が 2 つ並ぶのは宣言のときだけ)
//   ・ほかのファイル / as.predefined のクラス (メンバ変数・基底クラス) は db に集めて使う
// ============================================================
'use strict';

const KEYWORDS = new Set([
    'and', 'abstract', 'auto', 'bool', 'break', 'case', 'cast', 'catch', 'class', 'const', 'continue', 'default', 'do',
    'double', 'else', 'enum', 'explicit', 'external', 'false', 'final', 'float', 'for', 'funcdef', 'function',
    'if', 'import', 'in', 'inout', 'int', 'interface', 'int8', 'int16', 'int32', 'int64', 'is', 'mixin',
    'namespace', 'not', 'null', 'or', 'out', 'override', 'private', 'property', 'protected', 'return', 'shared',
    'super', 'switch', 'this', 'true', 'try', 'typedef', 'uint', 'uint8', 'uint16', 'uint32', 'uint64', 'void', 'while', 'xor',
]);
// 型として使う予約語 (宣言の判定用)
const PRIMITIVES = new Set(['void', 'bool', 'int', 'int8', 'int16', 'int32', 'int64', 'uint', 'uint8', 'uint16', 'uint32', 'uint64',
    'float', 'double', 'auto']);
// アプリが登録している型 (as.predefined が無くても型の色にする)
const BUILTIN_TYPES = ['string', 'array', 'dictionary', 'ref', 'dictionaryValue', 'any'];
// get / set はプロパティの中でだけ予約語
const CONTEXTUAL = new Set(['get', 'set']);

function createDb() {
    return {
        types: new Map(),       // 名前 → 'class' | 'enum' | 'interface' | 'type'
        namespaces: new Set(),
        classes: new Map(),     // 名前 → { fields: Set, methods: Set, bases: [] }
        enums: new Map(),       // 名前 → Set (値)
    };
}

// ---------------- 字句 ----------------
function tokenize(text) {
    const tokens = [];
    let i = 0, line = 0, col = 0;
    const n = text.length;
    const advance = (count) => {
        for (let k = 0; k < count; ++k) {
            if (text[i] === '\n') { ++line; col = 0; } else { ++col; }
            ++i;
        }
    };
    let lineStart = true;
    while (i < n) {
        const c = text[i];
        if (c === '\n') { advance(1); lineStart = true; continue; }
        if (c === ' ' || c === '\t' || c === '\r') { advance(1); continue; }
        // 前処理 (#include など) は行ごと飛ばす
        if (c === '#' && lineStart) {
            while (i < n && text[i] !== '\n') advance(1);
            continue;
        }
        lineStart = false;
        if (c === '/' && text[i + 1] === '/') { while (i < n && text[i] !== '\n') advance(1); continue; }
        if (c === '/' && text[i + 1] === '*') {
            advance(2);
            while (i < n && !(text[i] === '*' && text[i + 1] === '/')) advance(1);
            advance(2);
            continue;
        }
        if (c === '"' && text.startsWith('"""', i)) {
            const start = { line, col };
            advance(3);
            while (i < n && !text.startsWith('"""', i)) advance(1);
            advance(3);
            tokens.push({ kind: 'string', text: '', line: start.line, col: start.col });
            continue;
        }
        if (c === '"' || c === '\'') {
            const start = { line, col };
            advance(1);
            while (i < n && text[i] !== c && text[i] !== '\n') {
                if (text[i] === '\\') advance(1);
                advance(1);
            }
            advance(1);
            tokens.push({ kind: 'string', text: '', line: start.line, col: start.col });
            continue;
        }
        if (/[A-Za-z_]/.test(c)) {
            let j = i + 1;
            while (j < n && /[A-Za-z0-9_]/.test(text[j])) ++j;
            const word = text.slice(i, j);
            tokens.push({ kind: 'ident', text: word, line, col });
            advance(j - i);
            continue;
        }
        if (/[0-9]/.test(c) || (c === '.' && /[0-9]/.test(text[i + 1] || ''))) {
            const m = /^(0[xXbBoOdD][0-9a-fA-F_]+|[0-9_]*\.?[0-9_]+(?:[eE][+-]?[0-9]+)?[fFdD]?)/.exec(text.slice(i, i + 64));
            const len = m ? m[0].length : 1;
            tokens.push({ kind: 'number', text: text.slice(i, i + len), line, col });
            advance(len);
            continue;
        }
        // 記号 (2 文字の物を先に)
        const two = text.substr(i, 2);
        if (['::', '->', '==', '!=', '<=', '>=', '&&', '||', '++', '--', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '<<'].includes(two)) {
            tokens.push({ kind: 'punct', text: two, line, col });
            advance(2);
            continue;
        }
        tokens.push({ kind: 'punct', text: c, line, col });
        advance(1);
    }
    return tokens;
}

// ---------------- 解析 ----------------
// 1 回目 (collectOnly) : このファイルで宣言されている型・クラスのメンバを db に集める
// 2 回目 : 名前ごとの種類を返す
function analyze(text, db, collectOnly) {
    const tokens = tokenize(text);
    const result = [];
    const isTypeName = (w) => PRIMITIVES.has(w) || BUILTIN_TYPES.includes(w) || db.types.has(w);
    const isIdent = (t) => t && t.kind === 'ident' && !KEYWORDS.has(t.text);
    const at = (k) => tokens[k];
    const emit = (t, type, modifiers) => {
        if (!collectOnly && t) result.push({ line: t.line, col: t.col, length: t.text.length, type, modifiers: modifiers || [] });
    };

    // スコープ : { kind, name, vars: Map }
    const scopes = [{ kind: 'global', name: '', vars: new Map() }];
    let pendingScope = null;        // 次の { で開くスコープ
    const top = () => scopes[scopes.length - 1];
    const currentClass = () => {
        for (let s = scopes.length - 1; s >= 0; --s) if (scopes[s].kind === 'class') return scopes[s].name;
        return null;
    };
    const inFunction = () => scopes.some((s) => s.kind === 'func' || s.kind === 'prop');
    const lookupVar = (name) => {
        for (let s = scopes.length - 1; s >= 0; --s) {
            const v = scopes[s].vars.get(name);
            if (v) return v;
            if (s > 0 && scopes[s].kind === 'class') break;
        }
        return null;
    };
    const classInfo = (name) => {
        if (!db.classes.has(name)) db.classes.set(name, { fields: new Set(), methods: new Set(), bases: [] });
        return db.classes.get(name);
    };
    const findMember = (cls, name, which, depth = 0) => {
        if (!cls || depth > 16) return false;
        const info = db.classes.get(cls);
        if (!info) return false;
        if (info[which].has(name)) return true;
        return info.bases.some((b) => findMember(b, name, which, depth + 1));
    };
    const globals = scopes[0].vars;

    // 型の式を読む : [const] Name [::Name]* [<...>] [@ | [] | &in | &out | &inout | &]* 。終わりの位置 (読めなければ -1)
    const readType = (k) => {
        let j = k;
        if (at(j) && at(j).text === 'const') ++j;
        while (at(j) && at(j + 1) && at(j).kind === 'ident' && at(j + 1).text === '::') j += 2;
        const t = at(j);
        if (!t || t.kind !== 'ident') return -1;
        if (KEYWORDS.has(t.text) && !PRIMITIVES.has(t.text)) return -1;
        ++j;
        if (at(j) && at(j).text === '<') {
            let depth = 0;
            for (; j < tokens.length; ++j) {
                const x = at(j).text;
                if (x === '<') ++depth;
                else if (x === '>') { if (--depth === 0) { ++j; break; } }
                else if (x === '>>') { depth -= 2; if (depth <= 0) { ++j; break; } }
                else if (x === ';' || x === '{' || x === '}' || x === '(' || x === ')' || x === '=') return -1;
            }
        }
        for (;;) {
            const x = at(j);
            if (!x) break;
            if (x.text === '@' || x.text === 'const') { ++j; continue; }
            if (x.text === '[' && at(j + 1) && at(j + 1).text === ']') { j += 2; continue; }
            if (x.text === '&') {
                ++j;
                if (at(j) && (at(j).text === 'in' || at(j).text === 'out' || at(j).text === 'inout')) ++j;
                continue;
            }
            break;
        }
        return j;
    };

    // 型の式の中の名前に色を付ける
    const emitType = (from, to) => {
        for (let k = from; k < to; ++k) {
            const t = at(k);
            if (t.kind !== 'ident' || KEYWORDS.has(t.text)) continue;
            if (at(k + 1) && at(k + 1).text === '::' && !db.types.has(t.text)) { emit(t, 'namespace'); continue; }
            const kind = db.types.get(t.text);
            if (kind === 'enum') emit(t, 'enum');
            else if (kind === 'interface') emit(t, 'interface');
            else emit(t, 'class');
        }
    };

    // ( ... ) の引数の宣言を読む。閉じ ) の次の位置
    const readParams = (open, scopeVars) => {
        let k = open + 1;
        let depth = 1;
        while (k < tokens.length && depth > 0) {
            const t = at(k);
            if (t.text === '(') { ++depth; ++k; continue; }
            if (t.text === ')') { --depth; ++k; continue; }
            if (depth === 1 && (k === open + 1 || at(k - 1).text === ',')) {
                const end = readType(k);
                if (end > k) {
                    emitType(k, end);
                    if (isIdent(at(end))) {
                        emit(at(end), 'parameter', ['declaration']);
                        if (scopeVars) scopeVars.set(at(end).text, 'parameter');
                        k = end + 1;
                        continue;
                    }
                    k = end;
                    continue;
                }
            }
            if (depth === 1 && t.kind === 'ident' && !KEYWORDS.has(t.text)) classifyUse(k);
            else if (t.kind === 'ident' && !KEYWORDS.has(t.text)) classifyUse(k);
            ++k;
        }
        return k;
    };

    // 宣言ではない名前
    const classifyUse = (k) => {
        const t = at(k);
        const prev = at(k - 1), next = at(k + 1);
        const name = t.text;
        if (prev && prev.text === '.') {
            emit(t, next && next.text === '(' ? 'method' : 'property');
            return;
        }
        if (next && next.text === '::') {
            const kind = db.types.get(name);
            emit(t, kind === 'enum' ? 'enum' : kind ? 'class' : 'namespace');
            return;
        }
        if (prev && prev.text === '::') {
            const qualifier = at(k - 2);
            if (qualifier && db.enums.has(qualifier.text)) emit(t, 'enumMember');
            else if (next && next.text === '(') emit(t, isTypeName(name) ? 'class' : 'function');
            else if (isTypeName(name)) emit(t, 'class');
            else emit(t, 'variable', ['static']);
            return;
        }
        if (isTypeName(name) && !lookupVar(name)) {
            const kind = db.types.get(name);
            emit(t, kind === 'enum' ? 'enum' : kind === 'interface' ? 'interface' : 'class');
            return;
        }
        if (next && next.text === '(') {
            const cls = currentClass();
            emit(t, cls && findMember(cls, name, 'methods') ? 'method' : 'function');
            return;
        }
        const v = lookupVar(name);
        if (v) { emit(t, v); return; }
        const cls = currentClass();
        if (cls && findMember(cls, name, 'fields')) { emit(t, 'property'); return; }
        if (globals.has(name)) { emit(t, 'variable'); return; }
        emit(t, 'variable');
    };

    const isStatementStart = (k) => {
        const p = at(k - 1);
        return !p || p.text === ';' || p.text === '{' || p.text === '}' || p.text === ']' || p.text === ')' || p.text === ':' ||
            (p.kind === 'ident' && (p.text === 'else' || p.text === 'do' || p.text === 'private' || p.text === 'protected' ||
                p.text === 'shared' || p.text === 'final' || p.text === 'abstract' || p.text === 'const' || p.text === 'external'));
    };

    let k = 0;
    while (k < tokens.length) {
        const t = at(k);
        const scope = top();

        if (t.kind === 'punct') {
            if (t.text === '{') {
                scopes.push(pendingScope || { kind: 'block', name: '', vars: new Map() });
                pendingScope = null;
            } else if (t.text === '}') {
                if (scopes.length > 1) scopes.pop();
            } else if (t.text === ';') {
                pendingScope = null;
            } else if (t.text === '[' && (scope.kind === 'class' || scope.kind === 'global' || scope.kind === 'namespace') && isStatementStart(k)) {
                // メタデータ [Header("...")] は飛ばす
                let depth = 0;
                for (; k < tokens.length; ++k) {
                    if (at(k).text === '[') ++depth;
                    else if (at(k).text === ']' && --depth === 0) break;
                }
            }
            ++k;
            continue;
        }
        if (t.kind !== 'ident') { ++k; continue; }

        // ---- enum の中 ----
        if (scope.kind === 'enum') {
            if (!KEYWORDS.has(t.text)) {
                if (at(k - 1) && (at(k - 1).text === '{' || at(k - 1).text === ',')) {
                    emit(t, 'enumMember', ['declaration']);
                    const values = db.enums.get(scope.name);
                    if (values) values.add(t.text);
                } else classifyUse(k);
            }
            ++k;
            continue;
        }

        // ---- class / interface / enum / namespace / funcdef ----
        if (t.text === 'class' || t.text === 'interface') {
            const nameTok = at(k + 1);
            if (isIdent(nameTok)) {
                db.types.set(nameTok.text, t.text === 'interface' ? 'interface' : 'class');
                const info = classInfo(nameTok.text);
                emit(nameTok, t.text === 'interface' ? 'interface' : 'class', ['declaration']);
                let j = k + 2;
                if (at(j) && at(j).text === ':') {
                    ++j;
                    while (at(j) && at(j).text !== '{' && at(j).text !== ';') {
                        if (isIdent(at(j))) {
                            if (!info.bases.includes(at(j).text)) info.bases.push(at(j).text);
                            emit(at(j), db.types.get(at(j).text) === 'interface' ? 'interface' : 'class');
                        }
                        ++j;
                    }
                }
                pendingScope = { kind: 'class', name: nameTok.text, vars: new Map() };
                k = j;
                continue;
            }
        }
        if (t.text === 'enum' && isIdent(at(k + 1))) {
            db.types.set(at(k + 1).text, 'enum');
            if (!db.enums.has(at(k + 1).text)) db.enums.set(at(k + 1).text, new Set());
            emit(at(k + 1), 'enum', ['declaration']);
            pendingScope = { kind: 'enum', name: at(k + 1).text, vars: new Map() };
            k += 2;
            continue;
        }
        if (t.text === 'namespace' && isIdent(at(k + 1))) {
            db.namespaces.add(at(k + 1).text);
            emit(at(k + 1), 'namespace', ['declaration']);
            pendingScope = { kind: 'namespace', name: at(k + 1).text, vars: new Map() };
            k += 2;
            continue;
        }
        if (t.text === 'funcdef') {
            const end = readType(k + 1);
            if (end > k + 1 && isIdent(at(end))) {
                emitType(k + 1, end);
                db.types.set(at(end).text, 'type');
                emit(at(end), 'type', ['declaration']);
                k = end + 1;
                continue;
            }
        }
        if (t.text === 'cast' && at(k + 1) && at(k + 1).text === '<') {
            const end = readType(k + 2);
            if (end > k + 2) emitType(k + 2, end);
            k = end > k + 2 ? end : k + 1;
            continue;
        }
        // プロパティの get / set
        if (CONTEXTUAL.has(t.text) && (scope.kind === 'prop' || (at(k + 1) && (at(k + 1).text === '{' || at(k + 1).text === 'const' || at(k + 1).text === ';')))) {
            if (t.text === 'set') pendingScope = { kind: 'func', name: 'set', vars: new Map([['value', 'parameter']]) };
            else pendingScope = { kind: 'func', name: 'get', vars: new Map() };
            ++k;
            continue;
        }
        if (KEYWORDS.has(t.text) && !PRIMITIVES.has(t.text) && t.text !== 'const') { ++k; continue; }

        // ---- 宣言 : 型 名前 ... ----
        const prevText = at(k - 1) ? at(k - 1).text : '';
        if (prevText !== '.' && prevText !== '::') {
            const end = readType(k);
            const nameTok = end > k ? at(end) : null;
            if (nameTok && isIdent(nameTok) && !CONTEXTUAL.has(nameTok.text) && end > k) {
                const after = at(end + 1);
                const afterText = after ? after.text : '';
                const declarable = ['=', ';', ',', '(', ')', '{', ':'].includes(afterText);
                if (declarable) {
                    emitType(k, end);
                    const cls = scope.kind === 'class' ? scope.name : null;
                    if (afterText === '(' && !inFunction()) {
                        // 関数 / メソッドの宣言
                        if (cls) classInfo(cls).methods.add(nameTok.text);
                        emit(nameTok, cls ? 'method' : 'function', ['declaration']);
                        const funcScope = { kind: 'func', name: nameTok.text, vars: new Map() };
                        let j = readParams(end + 1, funcScope.vars);
                        while (at(j) && at(j).kind === 'ident' && ['const', 'override', 'final', 'property', 'explicit'].includes(at(j).text)) ++j;
                        if (at(j) && at(j).text === '{') pendingScope = funcScope;
                        k = j;
                        continue;
                    }
                    // 変数の宣言 (メンバ / ローカル / グローバル)。, で続く物も
                    let j = end;
                    for (;;) {
                        const v = at(j);
                        if (!isIdent(v)) break;
                        if (cls) {
                            classInfo(cls).fields.add(v.text);
                            emit(v, 'property', ['declaration']);
                        } else if (scope.kind === 'global' || scope.kind === 'namespace') {
                            globals.set(v.text, 'variable');
                            emit(v, 'variable', ['declaration']);
                        } else {
                            scope.vars.set(v.text, 'variable');
                            emit(v, 'variable', ['declaration']);
                        }
                        ++j;
                        if (cls && at(j) && at(j).text === '{') {
                            // 仮想プロパティ int x { get { ... } set { ... } }
                            pendingScope = { kind: 'prop', name: v.text, vars: new Map() };
                            break;
                        }
                        // 初期化の式を読み飛ばしながら色を付ける (次の , か ; まで)
                        let depth = 0;
                        while (at(j)) {
                            const x = at(j);
                            if (x.text === '(' || x.text === '[' || x.text === '{') ++depth;
                            else if (x.text === ')' || x.text === ']' || x.text === '}') { if (depth === 0) break; --depth; }
                            else if (depth === 0 && (x.text === ',' || x.text === ';')) break;
                            if (x.kind === 'ident' && !KEYWORDS.has(x.text)) {
                                if (x.text === 'cast' && at(j + 1) && at(j + 1).text === '<') { /* 下の通常処理に任せる */ }
                                classifyUse(j);
                            }
                            ++j;
                        }
                        if (at(j) && at(j).text === ',' && isIdent(at(j + 1)) && !(at(j + 2) && at(j + 2).kind === 'ident')) { ++j; continue; }
                        break;
                    }
                    k = j;
                    continue;
                }
            }
            // 型の名前だけ (Type::member や Type(...) など)
        }
        if (!KEYWORDS.has(t.text)) {
            // class の中の、自分のクラス名の ( → コンストラクタ
            if (scope.kind === 'class' && t.text === scope.name && at(k + 1) && at(k + 1).text === '(') {
                emit(t, 'class', ['declaration']);
                const funcScope = { kind: 'func', name: t.text, vars: new Map() };
                let j = readParams(k + 1, funcScope.vars);
                while (at(j) && at(j).kind === 'ident' && ['const', 'override', 'final', 'explicit'].includes(at(j).text)) ++j;
                if (at(j) && at(j).text === '{') pendingScope = funcScope;
                k = j;
                continue;
            }
            classifyUse(k);
        }
        ++k;
    }
    return result;
}

module.exports = { analyze, createDb, tokenize, KEYWORDS, PRIMITIVES };
