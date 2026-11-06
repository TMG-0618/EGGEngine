// ============================================================
// completion.js : 補完の候補・引数のヒント・説明 (ホバー) のための「名前の表」
//   ・as.predefined (エンジンが作る API の全部) と、ワークスペースの *.as を読んで、
//     名前空間 / クラス / enum ごとに、関数・変数・メンバを (型・引数・説明つきで) 集める
//   ・説明は、宣言の行の後ろの // コメント か すぐ上の // コメント。無ければ docs.json (リファレンスから作った物)
//   ・カーソルの前の式 (Input:: / KeyCode:: / transform. / gameObject.transform. など) の型を調べて、候補を返す
// ============================================================
'use strict';

const KEYWORDS = new Set([
    'and', 'abstract', 'auto', 'bool', 'break', 'case', 'cast', 'catch', 'class', 'const', 'continue', 'default', 'do',
    'double', 'else', 'enum', 'explicit', 'external', 'false', 'final', 'float', 'for', 'funcdef', 'function',
    'if', 'import', 'in', 'inout', 'int', 'interface', 'int8', 'int16', 'int32', 'int64', 'is', 'mixin',
    'namespace', 'not', 'null', 'or', 'out', 'override', 'private', 'property', 'protected', 'return', 'shared',
    'super', 'switch', 'this', 'true', 'try', 'typedef', 'uint', 'uint8', 'uint16', 'uint32', 'uint64', 'void', 'while', 'xor',
]);
const PRIMITIVES = new Set(['void', 'bool', 'int', 'int8', 'int16', 'int32', 'int64', 'uint', 'uint8', 'uint16', 'uint32', 'uint64',
    'float', 'double', 'auto']);
const MODIFIERS = new Set(['shared', 'external', 'abstract', 'final', 'private', 'protected', 'mixin']);

// ---------------- 字句 (位置とコメントつき) ----------------
function tokenize(text) {
    const tokens = [];
    const comments = new Map();     // 行 → コメントの中身 (// の後ろ)
    let i = 0, line = 0;
    const n = text.length;
    let lineStart = true;
    while (i < n) {
        const c = text[i];
        if (c === '\n') { ++line; ++i; lineStart = true; continue; }
        if (c === ' ' || c === '\t' || c === '\r') { ++i; continue; }
        if (c === '#' && lineStart) { while (i < n && text[i] !== '\n') ++i; continue; }
        lineStart = false;
        if (c === '/' && text[i + 1] === '/') {
            const start = i + 2;
            while (i < n && text[i] !== '\n') ++i;
            const body = text.slice(start, i).replace(/\r$/, '');
            comments.set(line, (comments.has(line) ? comments.get(line) + ' ' : '') + body);
            continue;
        }
        if (c === '/' && text[i + 1] === '*') {
            i += 2;
            while (i < n && !(text[i] === '*' && text[i + 1] === '/')) { if (text[i] === '\n') ++line; ++i; }
            i += 2;
            continue;
        }
        if (c === '"' || c === '\'') {
            const start = i;
            if (text.startsWith('"""', i)) {
                i += 3;
                while (i < n && !text.startsWith('"""', i)) { if (text[i] === '\n') ++line; ++i; }
                i += 3;
            } else {
                ++i;
                while (i < n && text[i] !== c && text[i] !== '\n') { if (text[i] === '\\') ++i; ++i; }
                ++i;
            }
            tokens.push({ kind: 'string', text: text.slice(start, i), pos: start, end: i, line });
            continue;
        }
        if (/[A-Za-z_]/.test(c)) {
            let j = i + 1;
            while (j < n && /[A-Za-z0-9_]/.test(text[j])) ++j;
            tokens.push({ kind: 'ident', text: text.slice(i, j), pos: i, end: j, line });
            i = j;
            continue;
        }
        if (/[0-9]/.test(c) || (c === '.' && /[0-9]/.test(text[i + 1] || ''))) {
            const m = /^(0[xXbBoOdD][0-9a-fA-F_]+|[0-9_]*\.?[0-9_]+(?:[eE][+-]?[0-9]+)?[fFdD]?)/.exec(text.slice(i, i + 64));
            const len = m ? m[0].length : 1;
            tokens.push({ kind: 'number', text: text.slice(i, i + len), pos: i, end: i + len, line });
            i += len;
            continue;
        }
        const two = text.substr(i, 2);
        if (['::', '==', '!=', '<=', '>=', '&&', '||', '++', '--', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '<<'].includes(two)) {
            tokens.push({ kind: 'punct', text: two, pos: i, end: i + 2, line });
            i += 2;
            continue;
        }
        tokens.push({ kind: 'punct', text: c, pos: i, end: i + 1, line });
        ++i;
    }
    return { tokens, comments };
}

// コメントの中身をきれいにする (罫線だけの行は空)
function cleanComment(s) {
    if (!s) return '';
    const t = s.replace(/^[\s/]*/, '').trim();
    if (/^[=\-*~#_]{3,}$/.test(t)) return '';
    return t;
}

// ---------------- 名前の表 ----------------
function createDb() {
    return {
        namespaces: new Map(),  // 'Input' → Scope
        classes: new Map(),     // 'GameObject' → Scope (名前空間の中の物は 'Ns::Name')
        enums: new Map(),       // 'KeyCode' → Scope
    };
}
function scopeOf(map, name) {
    if (!map.has(name)) map.set(name, { name, members: new Map(), bases: [], doc: '', template: null });
    return map.get(name);
}
function addMember(scope, sym) {
    if (!scope.members.has(sym.name)) scope.members.set(sym.name, []);
    const list = scope.members.get(sym.name);
    // 同じ宣言は 1 つだけ (ファイルを読み直したときなど)
    if (list.some((s) => s.sig === sym.sig && s.kind === sym.kind)) return;
    list.push(sym);
}
const join = (ns, name) => (ns ? ns + '::' + name : name);

// file : 表示用のファイル名 (説明に出す)
function collect(text, db, file) {
    const { tokens, comments } = tokenize(text);
    const at = (k) => tokens[k];
    const slice = (a, b) => (a < b ? text.slice(tokens[a].pos, tokens[b - 1].end) : '');
    // 行にトークンがあるか (上のコメントが、前の宣言の後ろのコメントでないか)
    const tokenLines = new Set(tokens.map((t) => t.line));
    const docAbove = (line) => {
        const trailing = cleanComment(comments.get(line));
        if (trailing) return trailing;
        const lines = [];
        for (let l = line - 1; l >= 0 && comments.has(l) && !tokenLines.has(l); --l) {
            const c = cleanComment(comments.get(l));
            if (c) lines.unshift(c);
            if (lines.length >= 6) break;
        }
        return lines.join('\n');
    };

    // k の { から、対応する } の次の位置
    const skipBlock = (k) => {
        let depth = 0;
        for (; k < tokens.length; ++k) {
            if (at(k).text === '{') ++depth;
            else if (at(k).text === '}' && --depth === 0) return k + 1;
        }
        return tokens.length;
    };
    const matchParen = (k, open, close) => {
        let depth = 0;
        for (; k < tokens.length; ++k) {
            if (at(k).text === open) ++depth;
            else if (at(k).text === close && --depth === 0) return k;
        }
        return tokens.length - 1;
    };

    const parseBlock = (k, ns, cls) => {
        const container = cls ? scopeOf(db.classes, cls) : scopeOf(db.namespaces, ns);
        const shortCls = cls ? cls.split('::').pop() : null;
        while (k < tokens.length) {
            const t = at(k);
            if (t.text === '}') return k + 1;
            if (t.text === ';') { ++k; continue; }
            if (t.text === '[') { k = matchParen(k, '[', ']') + 1; continue; }     // メタデータ
            let isPrivate = false;
            while (at(k) && at(k).kind === 'ident' && MODIFIERS.has(at(k).text)) {
                if (at(k).text === 'private' || at(k).text === 'protected') isPrivate = true;
                ++k;
            }
            const head = at(k);
            if (!head) break;
            if (head.text === 'namespace' && at(k + 1) && at(k + 1).kind === 'ident') {
                const inner = join(ns, at(k + 1).text);
                scopeOf(db.namespaces, inner);
                let j = k + 2;
                while (at(j) && at(j).text !== '{') ++j;
                k = parseBlock(j + 1, inner, null);
                continue;
            }
            if (head.text === 'enum' && at(k + 1) && at(k + 1).kind === 'ident') {
                const name = join(ns, at(k + 1).text);
                const scope = scopeOf(db.enums, name);
                scope.doc = scope.doc || docAbove(head.line);
                let j = k + 2;
                while (at(j) && at(j).text !== '{' && at(j).text !== ';') ++j;
                if (at(j) && at(j).text === '{') {
                    const end = matchParen(j, '{', '}');
                    let expectName = true;
                    for (let m = j + 1; m < end; ++m) {
                        const x = at(m);
                        if (expectName && x.kind === 'ident') {
                            let value = '';
                            if (at(m + 1) && at(m + 1).text === '=') {
                                let e = m + 2;
                                while (e < end && at(e).text !== ',') ++e;
                                value = slice(m + 2, e);
                            }
                            addMember(scope, { name: x.text, kind: 'enumMember', type: name, sig: x.text + (value ? ' = ' + value : ''),
                                doc: docAbove(x.line), container: name, file });
                            expectName = false;
                        }
                        if (x.text === ',') expectName = true;
                    }
                    j = end + 1;
                }
                k = j;
                continue;
            }
            if ((head.text === 'class' || head.text === 'interface') && at(k + 1) && at(k + 1).kind === 'ident') {
                const name = join(ns, at(k + 1).text);
                const scope = scopeOf(db.classes, name);
                scope.doc = scope.doc || docAbove(head.line);
                scope.file = scope.file || file;
                let j = k + 2;
                if (at(j) && at(j).text === '<') {          // array<T> など
                    const close = matchParen(j, '<', '>');
                    scope.template = slice(j + 1, close);
                    j = close + 1;
                }
                if (at(j) && at(j).text === ':') {
                    for (++j; at(j) && at(j).text !== '{' && at(j).text !== ';'; ++j) {
                        if (at(j).kind === 'ident' && !scope.bases.includes(at(j).text)) scope.bases.push(at(j).text);
                    }
                }
                if (at(j) && at(j).text === '{') k = parseBlock(j + 1, ns, name);
                else k = j + 1;
                continue;
            }
            if (head.text === 'funcdef' || head.text === 'typedef' || head.text === 'import') {
                while (at(k) && at(k).text !== ';') ++k;
                ++k;
                continue;
            }

            // ---- 文 : 関数 / 変数 / プロパティ ----
            const start = k;
            let j = k, depth = 0, paren = -1, sawEquals = false;
            for (; j < tokens.length; ++j) {
                const x = at(j).text;
                if (x === '(' || x === '[') { if (depth === 0 && x === '(' && paren < 0 && !sawEquals) paren = j; ++depth; continue; }
                if (x === ')' || x === ']') { --depth; continue; }
                if (depth > 0) continue;
                if (x === '=') sawEquals = true;
                if (x === ';') break;
                if (x === '{') {
                    if (sawEquals) { j = matchParen(j, '{', '}'); continue; }     // 配列の初期化 {1, 2}
                    break;
                }
                if (x === '}') break;
            }
            const terminator = at(j) ? at(j).text : ';';
            const line = head.line;
            if (paren > start && at(paren - 1) && at(paren - 1).kind === 'ident') {
                // 関数 / メソッド / コンストラクタ
                const nameTok = at(paren - 1);
                const close = matchParen(paren, '(', ')');
                const ret = slice(start, paren - 1).trim();
                const params = slice(paren + 1, close);
                const tail = slice(close + 1, j);
                const isProperty = /\bproperty\b/.test(tail);
                let name = nameTok.text;
                const sig = (ret ? ret + ' ' : '') + name + '(' + params + ')' + (tail.replace(/\bproperty\b/, '').trim() ? ' ' + tail.replace(/\bproperty\b/, '').trim() : '');
                const doc = docAbove(line);
                if (cls && name === shortCls && !ret) {
                    addMember(container, { name, kind: 'constructor', type: cls, params, sig, doc, container: cls, file });
                } else if (cls && name.startsWith('~')) {
                    // デストラクタは要らない
                } else if (/^(get|set)_[A-Za-z_]/.test(name)) {
                    // 仮想プロパティ get_x / set_x → x
                    const getter = name.startsWith('get_');
                    name = name.slice(4);
                    const type = getter ? ret : params.replace(/\s*&\s*(in|out|inout)?\s*$/, '').replace(/^const\s+/, '').split(/\s+(?=[A-Za-z_]\w*$)/)[0].trim();
                    const existing = (container.members.get(name) || []).find((s) => s.kind === 'property');
                    if (existing) { if (getter) existing.readable = true; else existing.writable = true; }
                    else addMember(container, { name, kind: 'property', type, sig: type + ' ' + name, doc, container: cls || ns, file,
                        readable: getter, writable: !getter });
                } else if (!KEYWORDS.has(name) || PRIMITIVES.has(name)) {
                    if (ret && !/^(return|if|while|for|switch)\b/.test(ret)) {
                        addMember(container, { name, kind: cls ? 'method' : 'function', type: ret, params, sig, doc,
                            container: cls || ns, file, isPrivate });
                    }
                }
                k = terminator === '{' ? skipBlock(j) : j + 1;
                continue;
            }
            // 変数 / メンバ変数 / 仮想プロパティ (int x { get { } })
            let end = j;
            for (let m = start; m < j; ++m) if (at(m).text === '=' ) { end = m; break; }
            // , で並んだ宣言 : 型 a, b = 1, c;
            const names = [];
            let typeEnd = -1;
            for (let m = start; m < end; ++m) {
                if (at(m).kind === 'ident' && !KEYWORDS.has(at(m).text) && at(m + 1) && (m + 1 === end || [',', ';', '=', '{'].includes(at(m + 1).text))) {
                    if (typeEnd < 0) typeEnd = m;
                    names.push(at(m));
                }
            }
            if (typeEnd > start) {
                const type = slice(start, typeEnd).trim();
                if (!/^(return|if|while|for|switch|else|case|break|continue)\b/.test(type)) {
                    for (const nameTok of names) {
                        const kind = terminator === '{' && cls ? 'property' : cls ? 'field' : 'variable';
                        addMember(container, { name: nameTok.text, kind, type, sig: type + ' ' + nameTok.text,
                            doc: docAbove(nameTok.line), container: cls || ns, file, isPrivate });
                    }
                }
            }
            k = terminator === '{' ? skipBlock(j) : j + 1;
        }
        return k;
    };
    parseBlock(0, '', null);
}

// ---------------- 型 ----------------
// "const Transform@" → { base: 'Transform', sub: null } / "array<GameObject>@" → { base: 'array', sub: 'GameObject' } / "int[]" → array<int>
function parseType(type) {
    if (!type) return null;
    let t = type.replace(/\bconst\b/g, '').replace(/&\s*(in|out|inout)?/g, '').replace(/@/g, '').trim();
    let arrays = 0;
    while (t.endsWith('[]')) { t = t.slice(0, -2).trim(); ++arrays; }
    let base = t, sub = null;
    const lt = t.indexOf('<');
    if (lt >= 0) { base = t.slice(0, lt).trim(); sub = t.slice(lt + 1, t.lastIndexOf('>')).trim(); }
    let result = { base, sub };
    for (let i = 0; i < arrays; ++i) result = { base: 'array', sub: typeText(result) };
    return result;
}
const typeText = (t) => (t ? (t.sub ? `${t.base}<${t.sub}>` : t.base) : '');

// ---------------- 引き出す ----------------
class Index {
    constructor(db, docs) {
        this.db = db;
        this.docs = docs || {};
    }

    findClass(name, nsHint) {
        if (!name) return null;
        if (nsHint && this.db.classes.has(nsHint + '::' + name)) return this.db.classes.get(nsHint + '::' + name);
        return this.db.classes.get(name) || null;
    }

    // クラスのメンバ (基底クラスの物も)。name → [sym]
    classMembers(name, seen = new Set()) {
        const result = new Map();
        const scope = this.findClass(name);
        if (!scope || seen.has(scope.name)) return result;
        seen.add(scope.name);
        for (const base of scope.bases) {
            for (const [k, v] of this.classMembers(base, seen)) result.set(k, v);
        }
        for (const [k, v] of scope.members) result.set(k, v);
        return result;
    }

    // 名前空間 / enum の中身。'::' の後ろに出す物
    scopeMembers(qualified) {
        const items = [];
        const ns = this.db.namespaces.get(qualified);
        if (ns) for (const [, list] of ns.members) items.push(list);
        const en = this.db.enums.get(qualified);
        if (en) for (const [, list] of en.members) items.push(list);
        // 中の名前空間・クラス・enum
        const prefix = qualified + '::';
        const nested = (map, kind) => {
            for (const [key, scope] of map) {
                if (!key.startsWith(prefix)) continue;
                const rest = key.slice(prefix.length);
                if (rest.includes('::')) continue;
                items.push([{ name: rest, kind, sig: kind + ' ' + key, doc: scope.doc, container: qualified }]);
            }
        };
        nested(this.db.namespaces, 'namespace');
        nested(this.db.classes, 'class');
        nested(this.db.enums, 'enum');
        return items;
    }

    isScope(qualified) {
        return this.db.namespaces.has(qualified) || this.db.enums.has(qualified) || this.db.classes.has(qualified);
    }

    // 説明 (コメント → docs.json)
    docOf(sym) {
        if (sym.doc) return { summary: sym.doc };
        const c = sym.container || '';
        const short = c.split('::').pop();
        const keys = [`${c}::${sym.name}`, `${short}::${sym.name}`, `${short}.${sym.name}`];
        for (const k of keys) if (this.docs[k]) return this.docs[k][0];
        const bare = this.docs[sym.name];
        if (bare) {
            const pages = PAGE_CONTAINERS;
            const hit = bare.find((d) => (pages[d.page] || []).includes(short));
            if (hit) return hit;
        }
        return null;
    }
}

// リファレンスのページ → そのページで説明している名前空間・クラス (説明を探すのに使う)
const PAGE_CONTAINERS = {
    'スクリプトの基本': ['Component'],
    'GameObject と Transform': ['GameObject', 'Transform', 'Component'],
    '入力': ['Input', 'KeyCode', 'GamePadButton', 'InputPattern'],
    '数学・乱数': ['Vector3', 'Vector2', 'Color', 'Mathf', 'Random'],
    '時間・ログ': ['Time', 'Debug', 'string'],
    '当たり判定・物理': ['Physics', 'RaycastHit', 'GameObject'],
    'シーン': ['SceneManager'],
    '音': ['Audio', 'SoundHandle'],
    'UI・HUD': ['UI'],
    '演出': ['Effects'],
    'AI・ビヘイビアツリー': ['AI'],
    'エンジンの機能を使う': ['Native'],
    'カメラ (CameraRig / CameraArea)': ['CameraRig'],
};

// ---------------- カーソルの前の式 ----------------
// "gameObject.transform" / "Input" / "cast<Health>(x)" / "enemies[0]" を後ろから読んで、区切り (. ::) ごとの部分に分ける。
// 返り値 : [{ name, call, index, castType, sep }] (sep は、その部分の前の区切り)。読めなければ null
function parseChainBackward(s) {
    const segs = [];
    let i = s.length - 1;
    const skipWs = () => { while (i >= 0 && /\s/.test(s[i])) --i; };
    for (let guard = 0; guard < 32; ++guard) {
        skipWs();
        let call = false, index = 0, castType = null;
        while (i >= 0 && (s[i] === ')' || s[i] === ']')) {
            const close = s[i], open = close === ')' ? '(' : '[';
            let depth = 0, j = i;
            for (; j >= 0; --j) {
                if (s[j] === close) ++depth;
                else if (s[j] === open && --depth === 0) break;
            }
            if (j < 0) return null;
            if (close === ')') call = true; else ++index;
            i = j - 1;
            skipWs();
        }
        if (call && s[i] === '>') {
            let depth = 0, j = i;
            for (; j >= 0; --j) {
                if (s[j] === '>') ++depth;
                else if (s[j] === '<' && --depth === 0) break;
            }
            if (j < 0) return null;
            const inner = s.slice(j + 1, i);
            i = j - 1;
            skipWs();
            const e = i;
            while (i >= 0 && /\w/.test(s[i])) --i;
            if (s.slice(i + 1, e + 1) !== 'cast') return null;
            castType = inner.trim();
        }
        let name = '';
        if (!castType) {
            const e = i;
            while (i >= 0 && /\w/.test(s[i])) --i;
            name = s.slice(i + 1, e + 1);
            if (!name || /^[0-9]/.test(name)) return null;
        }
        const seg = { name, call: call && !castType, index, castType, sep: '' };
        segs.unshift(seg);
        skipWs();
        if (i >= 0 && s[i] === '.') { seg.sep = '.'; --i; continue; }
        if (i >= 1 && s[i] === ':' && s[i - 1] === ':') { seg.sep = '::'; i -= 2; continue; }
        break;
    }
    return segs;
}

// カーソルの所が、どのクラス / 名前空間の中か
function contextAt(text, offset) {
    const { tokens } = tokenize(text.slice(0, offset));
    const stack = [];
    let pending = null;
    for (let k = 0; k < tokens.length; ++k) {
        const t = tokens[k];
        if (t.kind === 'ident' && (t.text === 'class' || t.text === 'interface' || t.text === 'namespace') && tokens[k + 1] && tokens[k + 1].kind === 'ident') {
            pending = { kind: t.text === 'namespace' ? 'namespace' : 'class', name: tokens[k + 1].text };
        } else if (t.text === ';') {
            pending = null;
        } else if (t.text === '{') {
            stack.push(pending || { kind: 'block' });
            pending = null;
        } else if (t.text === '}') {
            stack.pop();
        }
    }
    let cls = null;
    const ns = [];
    for (const s of stack) {
        if (s.kind === 'namespace') ns.push(s.name);
        if (s.kind === 'class') cls = (ns.length ? ns.join('::') + '::' : '') + s.name;
    }
    return { cls, ns: ns.join('::'), depth: stack.length };
}

// ローカル変数・引数の型 (カーソルより前の、いちばん近い宣言)
function localType(name, text) {
    const re = new RegExp('(?:^|[^\\w.:])((?:[A-Za-z_]\\w*::)*[A-Za-z_]\\w*(?:\\s*<[^;{}()]*?>)?(?:\\s*\\[\\s*\\])*)\\s*(?:@|&\\s*(?:in|out|inout)?)?\\s*@?\\s+' +
        name + '\\s*(?=[=;,)(\\[:]|$)', 'g');
    let found = null;
    for (let m; (m = re.exec(text));) {
        const type = m[1].trim();
        const head = type.split(/[\s<:[]/)[0];
        if (KEYWORDS.has(head) && !PRIMITIVES.has(head)) continue;
        found = type;
    }
    return found;
}

// カーソルの前で宣言されているローカル変数 (名前 → 型)
function localsBefore(text, index) {
    const result = new Map();
    const re = /(?:^|[;{(,]\s*|\n\s*)((?:const\s+)?(?:[A-Za-z_]\w*::)*[A-Za-z_]\w*(?:\s*<[^;{}()]*?>)?(?:\s*\[\s*\])*)\s*(?:@|&\s*(?:in|out|inout)?)?\s*@?\s+([A-Za-z_]\w*)\s*(?=[=;,)(])/g;
    for (let m; (m = re.exec(text));) {
        const type = m[1].replace(/^const\s+/, '').trim();
        const head = type.split(/[\s<:[]/)[0];
        if (KEYWORDS.has(head) && !PRIMITIVES.has(head)) continue;
        if (!PRIMITIVES.has(head) && !index.findClass(head) && !index.db.enums.has(head) && head !== 'string' && head !== 'array') continue;
        result.set(m[2], type);
    }
    return result;
}

function applyIndex(index, type, count) {
    let t = type;
    for (let i = 0; i < count && t; ++i) {
        if (t.base === 'array' || t.base === 'dictionary') t = t.sub ? parseType(t.sub) : null;
        else {
            // opIndex を持つクラス
            const ops = index.classMembers(t.base).get('opIndex');
            t = ops ? parseType(ops[0].type) : null;
        }
    }
    return t;
}

// クラスのメンバの型 (テンプレートの T は、中身の型に置き換える)
function memberType(index, type, seg) {
    if (!type) return null;
    const members = index.classMembers(type.base);
    const list = members.get(seg.name);
    if (!list) return null;
    const sym = seg.call ? list.find((s) => s.kind === 'method' || s.kind === 'function') || list[0]
        : list.find((s) => s.kind === 'field' || s.kind === 'property' || s.kind === 'variable') || list[0];
    let t = sym.type || '';
    const scope = index.findClass(type.base);
    if (scope && scope.template && type.sub) t = t.replace(new RegExp('\\b' + scope.template.replace(/^class\s+/, '').trim() + '\\b', 'g'), type.sub);
    return applyIndex(index, parseType(t), seg.index);
}

// 最初の部分の値の型
function firstType(index, qualified, seg, text, ctx) {
    if (seg.castType) return applyIndex(index, parseType(seg.castType), seg.index);
    if (qualified) {
        const ns = index.db.namespaces.get(qualified);
        const list = ns && ns.members.get(seg.name);
        if (list) {
            const sym = seg.call ? list.find((s) => s.kind === 'function') || list[0] : list[0];
            return applyIndex(index, parseType(sym.type), seg.index);
        }
        const cls = index.findClass(qualified + '::' + seg.name);
        if (cls && seg.call) return applyIndex(index, { base: cls.name, sub: null }, seg.index);
        return null;
    }
    const name = seg.name;
    if (name === 'this' && ctx.cls) return { base: ctx.cls, sub: null };
    if (seg.call) {
        if (index.findClass(name, ctx.ns)) return applyIndex(index, { base: index.findClass(name, ctx.ns).name, sub: null }, seg.index);
        if (ctx.cls) {
            const m = index.classMembers(ctx.cls).get(name);
            if (m) return applyIndex(index, parseType(m[0].type), seg.index);
        }
        for (const nsName of [ctx.ns, '']) {
            const ns = index.db.namespaces.get(nsName);
            const list = ns && ns.members.get(name);
            if (list) return applyIndex(index, parseType(list[0].type), seg.index);
        }
        return null;
    }
    const local = localType(name, text);
    if (local) return applyIndex(index, parseType(local), seg.index);
    if (ctx.cls) {
        const m = index.classMembers(ctx.cls).get(name);
        if (m) return applyIndex(index, parseType(m[0].type), seg.index);
    }
    for (const nsName of [ctx.ns, '']) {
        const ns = index.db.namespaces.get(nsName);
        const list = ns && ns.members.get(name);
        if (list) return applyIndex(index, parseType(list[0].type), seg.index);
    }
    return null;
}

// segs (最後の区切り op の前まで) を読み解く : { scope: 'Input' } か { type: {base, sub} }
function resolve(index, segs, op, text, ctx) {
    let q = '';
    let i = 0;
    for (; i < segs.length; ++i) {
        const s = segs[i];
        const nextSep = i + 1 < segs.length ? segs[i + 1].sep : op;
        if (nextSep === '::' && !s.call && !s.index && !s.castType) { q = q ? q + '::' + s.name : s.name; continue; }
        break;
    }
    if (i === segs.length) {
        // 名前空間の中の名前空間 (今の名前空間からの相対も)
        if (ctx.ns && !index.isScope(q) && index.isScope(ctx.ns + '::' + q)) q = ctx.ns + '::' + q;
        return { scope: q };
    }
    let type = firstType(index, q, segs[i], text, ctx);
    for (++i; i < segs.length && type; ++i) type = memberType(index, type, segs[i]);
    return type ? { type } : null;
}

// ---------------- 補完の材料 ----------------
// 返り値 : { items: [[sym...]], prefix, op } (items は同じ名前の宣言のまとまり)。出さないときは null
function complete(index, text, offset, explicit) {
    const before = text.slice(0, offset);
    const lineStart = before.lastIndexOf('\n') + 1;
    const line = before.slice(lineStart);
    if (insideCommentOrString(line)) return null;
    if (/^\s*#/.test(line)) return null;
    const prefix = (/[A-Za-z_]\w*$/.exec(line) || [''])[0];
    const head = before.slice(0, before.length - prefix.length);
    const ctx = contextAt(text, offset);
    if (head.endsWith('::')) {
        const segs = parseChainBackward(head.slice(0, -2));
        if (!segs) return null;
        const r = resolve(index, segs, '::', before, ctx);
        if (!r || r.scope === undefined) return null;
        return { items: index.scopeMembers(r.scope), prefix, op: '::' };
    }
    if (/(^|[^\w])[0-9][\w]*\.$/.test(head)) return null;      // 1.5 など、数字の途中
    if (/[^.]\.$|^\.$/.test(head)) {
        const segs = parseChainBackward(head.slice(0, -1));
        if (!segs) return null;
        const r = resolve(index, segs, '.', before, ctx);
        if (!r || !r.type) return null;
        const items = [];
        for (const [name, list] of index.classMembers(r.type.base)) {
            if (/^op[A-Z]/.test(name)) continue;
            const visible = list.filter((s) => s.kind !== 'constructor');
            if (visible.length) items.push(visible);
        }
        return { items, prefix, op: '.', type: r.type };
    }
    if (!prefix && !explicit) return null;
    // ふつうの名前 : ローカル変数・このクラスのメンバ・名前空間・型・グローバルの関数
    const items = [];
    const seen = new Set();
    const push = (list) => { if (!seen.has(list[0].name)) { seen.add(list[0].name); items.push(list); } };
    for (const [name, type] of localsBefore(before, index)) push([{ name, kind: 'local', type, sig: type + ' ' + name, container: '' }]);
    if (ctx.cls) for (const [, list] of index.classMembers(ctx.cls)) if (!/^op[A-Z]/.test(list[0].name) && list[0].kind !== 'constructor') push(list);
    for (const [key, scope] of index.db.namespaces) if (key && !key.includes('::')) push([{ name: key, kind: 'namespace', sig: 'namespace ' + key, doc: scope.doc, container: '' }]);
    for (const [key, scope] of index.db.classes) if (!key.includes('::')) push([{ name: key, kind: 'class', sig: 'class ' + key, doc: scope.doc, container: '' }]);
    for (const [key, scope] of index.db.enums) if (!key.includes('::')) push([{ name: key, kind: 'enum', sig: 'enum ' + key, doc: scope.doc, container: '' }]);
    const global = index.db.namespaces.get('');
    if (global) for (const [, list] of global.members) push(list);
    return { items, prefix, op: '' };
}

// 行のカーソルより前が、コメント / 文字列の中か
function insideCommentOrString(line) {
    let quote = null;
    for (let i = 0; i < line.length; ++i) {
        const c = line[i];
        if (quote) {
            if (c === '\\') { ++i; continue; }
            if (c === quote) quote = null;
            continue;
        }
        if (c === '"' || c === '\'') { quote = c; continue; }
        if (c === '/' && line[i + 1] === '/') return true;
    }
    return quote !== null;
}

// ---------------- 引数のヒント ----------------
// 返り値 : { list: [sym], active: 引数の番号 }。関数の中でなければ null
function signatureAt(index, text, offset) {
    const before = text.slice(0, offset);
    let depth = 0, commas = 0, open = -1;
    let quote = null;
    // 後ろから読む (文字列の中の括弧は数えない。1 行ずつのコメントは気にしない)
    for (let i = before.length - 1; i >= 0 && before.length - i < 4000; --i) {
        const c = before[i];
        if (quote) { if (c === quote && before[i - 1] !== '\\') quote = null; continue; }
        if (c === '"' || c === '\'') { quote = c; continue; }
        if (c === ')' || c === ']' || c === '}') ++depth;
        else if (c === '(' || c === '[' || c === '{') {
            if (depth === 0) { if (c === '(') open = i; break; }
            --depth;
        } else if (c === ',' && depth === 0) ++commas;
        else if (c === ';' && depth === 0) break;
    }
    if (open < 0) return null;
    const segs = parseChainBackward(before.slice(0, open));
    if (!segs || !segs.length) return null;
    const last = segs[segs.length - 1];
    if (last.castType || last.call || last.index) return null;
    const ctx = contextAt(text, offset);
    const list = lookupMember(index, segs, before.slice(0, open), ctx, true);
    if (!list || !list.length) return null;
    return { list, active: commas };
}

// segs の最後の部分の宣言 (関数なら forCall)
function lookupMember(index, segs, text, ctx, forCall) {
    const last = segs[segs.length - 1];
    const rest = segs.slice(0, -1);
    const name = last.name;
    if (!rest.length) {
        const result = [];
        if (forCall) {
            const cls = index.findClass(name, ctx.ns);
            if (cls) { const ctors = cls.members.get(name); if (ctors) result.push(...ctors); }
        }
        if (ctx.cls) { const m = index.classMembers(ctx.cls).get(name); if (m) result.push(...m); }
        for (const nsName of new Set([ctx.ns, ''])) {
            const ns = index.db.namespaces.get(nsName);
            const list = ns && ns.members.get(name);
            if (list) result.push(...list);
        }
        if (!forCall && !result.length) {
            const local = localType(name, text);
            if (local) result.push({ name, kind: 'local', type: local, sig: local + ' ' + name, container: '' });
        }
        if (!forCall && !result.length) {
            const pick = (map, kind) => { const s = map.get(name); if (s) result.push({ name, kind, sig: kind + ' ' + name, doc: s.doc, container: '' }); };
            pick(index.db.namespaces, 'namespace');
            pick(index.db.classes, 'class');
            pick(index.db.enums, 'enum');
        }
        return result;
    }
    const r = resolve(index, rest, last.sep, text, ctx);
    if (!r) return null;
    if (r.scope !== undefined) {
        const items = index.scopeMembers(r.scope).find((l) => l[0].name === name);
        const result = items ? [...items] : [];
        if (forCall) {
            const cls = index.findClass(r.scope + '::' + name);
            if (cls && cls.members.get(name)) result.push(...cls.members.get(name));
        }
        return result;
    }
    const list = index.classMembers(r.type.base).get(name);
    return list ? [...list] : null;
}

// 引数の文字列を、トップレベルの , で分ける
function splitParams(params) {
    const out = [];
    let depth = 0, start = 0;
    for (let i = 0; i < params.length; ++i) {
        const c = params[i];
        if (c === '(' || c === '<' || c === '[' || c === '{') ++depth;
        else if (c === ')' || c === '>' || c === ']' || c === '}') --depth;
        else if (c === ',' && depth === 0) { out.push(params.slice(start, i).trim()); start = i + 1; }
    }
    const tail = params.slice(start).trim();
    if (tail) out.push(tail);
    return out.filter((p) => p && p !== 'void');
}

module.exports = { tokenize, collect, createDb, parseType, typeText, Index, KEYWORDS, PRIMITIVES,
    parseChainBackward, contextAt, complete, signatureAt, lookupMember, splitParams, insideCommentOrString };
