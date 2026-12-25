// What browsers offer to scripts, part 1: errors, events, the tree of nodes, style="" and class="" as objects.
// The parts in this folder are put together in the order of their names and read when a page with scripts opens, so changes work
// with the next page. They stand on the object N with the basic functions from ../js.c. The last part hands back a list of
// functions for js.c: how to wrap a node, fire an event, take a turn, take an answer from the network ...
(function (N) {
'use strict';
const G = globalThis, W = G, fn = f => typeof f === 'function', str = v => String(v);
const def = (o, k, v) => Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false });
const get = (o, m) => { for (const k in m) { const f = m[k]; Object.defineProperty(o, k, { get: Array.isArray(f) ? f[0] : f, set: Array.isArray(f) ? f[1] : undefined, configurable: true, enumerable: true }); } };
const tag = (c, n = c.name) => { Object.defineProperty(c.prototype, Symbol.toStringTag, { value: n, configurable: true }); def(G, n, c); return c; };
const P0 = Promise.resolve(), later = f => { P0.then(f).catch(e => oops(e)); };
const show = (v, d = 0) => {
    try {
        if (typeof v === 'string') return d ? JSON.stringify(v) : v; if (v instanceof Error) return v.name + ': ' + v.message + (v.stack ? '\n' + v.stack : ''); if (fn(v)) return 'function ' + (v.name || '');
        if (typeof v === 'object' && v) { if (N.type(v)) return N.type(v) === 1 ? '<' + N.tag(v) + '>' : v.nodeName; if (d > 2) return '...'; if (Array.isArray(v)) return '[' + v.slice(0, 50).map(x => show(x, d + 1)).join(', ') + ']'; return '{' + Object.keys(v).slice(0, 30).map(k => k + ': ' + show(v[k], d + 1)).join(', ') + '}'; } return String(v);
    } catch (e) { return '?'; }
};

// ---- errors ----
const CODES = { NotFoundError: 8, NotSupportedError: 9, InvalidStateError: 11, SyntaxError: 12, SecurityError: 18, NetworkError: 19, AbortError: 20, QuotaExceededError: 22, TimeoutError: 23, HierarchyRequestError: 3, InvalidCharacterError: 5, IndexSizeError: 1, DataCloneError: 25 };
class DOMException extends Error { constructor(m = '', n = 'Error') { super(m); def(this, '_n', n); } get name() { return this._n; } get code() { return CODES[this._n] || 0; } } tag(DOMException);
function oops(e) {                                     // nobody caught it
    let stop = false; try {
        const ev = new ErrorEvent('error', { message: 'Uncaught ' + (e && e.message !== undefined ? (e.name || 'Error') + ': ' + e.message : show(e)), error: e, cancelable: true, filename: location.href });
        if (fn(W.onerror) && W.onerror.call(W, ev.message, location.href, 0, 0, e) === true) stop = true; ev._skipOn = true; if (!send(W, ev)) stop = true;
    } catch (x) { } if (!stop) N.log(2, show(e));
}

// ---- events ----
const LIS = Symbol('listeners'), HAND = Symbol('handlers');
class Event {
    constructor(type, o) { if (!arguments.length) throw new TypeError('Event needs a type'); o = o || {}; const p = { t: str(type), b: !!o.bubbles, c: !!o.cancelable, k: !!o.composed, d: false, s: 0, p: 0, g: null, u: null, path: [], tr: false, ts: N.ms() }; for (const k in p) def(this, '_' + k, p[k]); }
    get type() { return this._t; } get bubbles() { return this._b; } get cancelable() { return this._c; } get composed() { return this._k; } get defaultPrevented() { return this._d; } get target() { return this._g; } get srcElement() { return this._g; }
    get currentTarget() { return this._u; } get eventPhase() { return this._p; } get isTrusted() { return this._tr; } get timeStamp() { return this._ts; } get returnValue() { return !this._d; } set returnValue(v) { if (!v) this.preventDefault(); } get cancelBubble() { return this._s > 0; } set cancelBubble(v) { if (v) this.stopPropagation(); }
    preventDefault() { if (this._c && !this._passive) this._d = true; } stopPropagation() { if (!this._s) this._s = 1; } stopImmediatePropagation() { this._s = 2; } composedPath() { return this._path.slice(); } initEvent(t, b, c) { this._t = str(t); this._b = !!b; this._c = !!c; }
}
for (const [k, v] of [['NONE', 0], ['CAPTURING_PHASE', 1], ['AT_TARGET', 2], ['BUBBLING_PHASE', 3]]) { def(Event, k, v); def(Event.prototype, k, v); } tag(Event);
const evc = (name, base, fields) => { const c = { [name]: class extends base { constructor(t, o) { super(t, o); o = o || {}; for (const k in fields) def(this, '_' + k, o[k] !== undefined ? o[k] : fields[k]); } } }[name]; for (const k in fields) get(c.prototype, { [k]: [function () { return this['_' + k]; }, function (v) { def(this, '_' + k, v); }] }); return tag(c, name); };
const CustomEvent = evc('CustomEvent', Event, { detail: null }); CustomEvent.prototype.initCustomEvent = function (t, b, c, d) { this.initEvent(t, b, c); this._detail = d; };
const mods = { ctrlKey: false, shiftKey: false, altKey: false, metaKey: false }, getModifierState = function (k) { return !!this[{ Control: 'ctrlKey', Shift: 'shiftKey', Alt: 'altKey', Meta: 'metaKey' }[k]]; };
const UIEvent = evc('UIEvent', Event, { view: null, detail: 0, which: 0 }), MouseEvent = evc('MouseEvent', UIEvent, { screenX: 0, screenY: 0, clientX: 0, clientY: 0, button: 0, buttons: 0, relatedTarget: null, movementX: 0, movementY: 0, ...mods });
def(MouseEvent.prototype, 'getModifierState', getModifierState); get(MouseEvent.prototype, { x() { return this.clientX; }, y() { return this.clientY; }, pageX() { return this.clientX + N.view()[0]; }, pageY() { return this.clientY + N.view()[1]; }, offsetX() { const r = this._g && N.rect(this._g); return r ? this.pageX - r[0] : 0; }, offsetY() { const r = this._g && N.rect(this._g); return r ? this.pageY - r[1] : 0; } });
const PointerEvent = evc('PointerEvent', MouseEvent, { pointerId: 1, width: 1, height: 1, pressure: 0, tiltX: 0, tiltY: 0, pointerType: 'mouse', isPrimary: true });
const KeyboardEvent = evc('KeyboardEvent', UIEvent, { key: '', code: '', location: 0, repeat: false, isComposing: false, keyCode: 0, charCode: 0, ...mods }); def(KeyboardEvent.prototype, 'getModifierState', getModifierState);
const FocusEvent = evc('FocusEvent', UIEvent, { relatedTarget: null }), InputEvent = evc('InputEvent', UIEvent, { data: null, inputType: '', isComposing: false }), ErrorEvent = evc('ErrorEvent', Event, { message: '', filename: '', lineno: 0, colno: 0, error: null }), SubmitEvent = evc('SubmitEvent', Event, { submitter: null });
evc('WheelEvent', MouseEvent, { deltaX: 0, deltaY: 0, deltaZ: 0, deltaMode: 0 }); evc('DragEvent', MouseEvent, { dataTransfer: null }); evc('CompositionEvent', UIEvent, { data: '' }); evc('ClipboardEvent', Event, { clipboardData: null }); evc('TouchEvent', UIEvent, { touches: [], targetTouches: [], changedTouches: [] }); evc('AnimationEvent', Event, { animationName: '', elapsedTime: 0 }); evc('TransitionEvent', Event, { propertyName: '', elapsedTime: 0 }); evc('StorageEvent', Event, { key: null, oldValue: null, newValue: null, url: '', storageArea: null }); evc('PromiseRejectionEvent', Event, { promise: null, reason: null });
const PopStateEvent = evc('PopStateEvent', Event, { state: null }), HashChangeEvent = evc('HashChangeEvent', Event, { oldURL: '', newURL: '' }), MessageEvent = evc('MessageEvent', Event, { data: null, origin: '', lastEventId: '', source: null, ports: [] }), ProgressEvent = evc('ProgressEvent', Event, { lengthComputable: false, loaded: 0, total: 0 }), PageTransitionEvent = evc('PageTransitionEvent', Event, { persisted: false }), MediaQueryListEvent = evc('MediaQueryListEvent', Event, { matches: false, media: '' });
const trust = e => { e._tr = true; return e; };
const runOne = (t, ev, phase) => {
    ev._u = t; const m = t[LIS], l = m && m.get(ev._t);
    if (l) for (const x of l.slice()) {
        if (x.gone || (phase === 1 && !x.capture) || (phase === 3 && x.capture)) continue; if (x.once) { x.gone = true; const i = l.indexOf(x); if (i >= 0) l.splice(i, 1); } def(ev, '_passive', x.passive);
        try { if (fn(x.f)) x.f.call(t, ev); else if (x.f && fn(x.f.handleEvent)) x.f.handleEvent(ev); } catch (e) { oops(e); } ev._passive = false; if (ev._s === 2) return;
    }
    if (phase !== 1 && !ev._skipOn) { const h = t['on' + ev._t]; if (fn(h)) try { if (h.call(t, ev) === false) ev.preventDefault(); } catch (e) { oops(e); } }
};
const send = (t, ev) => {                              // false: somebody called preventDefault()
    const path = [t]; if (N.type(t)) { for (let n = N.par(t); n; n = N.par(n)) path.push(n); if (path[path.length - 1] === document && ev._t !== 'load') path.push(W); }
    ev._g = t; ev._path = path; def(ev, '_busy', true);
    for (let i = path.length - 1; i > 0 && !ev._s; i--) { ev._p = 1; runOne(path[i], ev, 1); } if (!ev._s) { ev._p = 2; runOne(t, ev, 2); } if (ev._b) for (let i = 1; i < path.length && !ev._s; i++) { ev._p = 3; runOne(path[i], ev, 3); }
    ev._p = 0; ev._u = null; ev._s = 0; ev._busy = false; return !ev._d;
};
class EventTarget {
    addEventListener(t, f, o) {
        if (!f) return; const me = this || W, c = typeof o === 'object' && o ? !!o.capture : !!o; let m = me[LIS]; if (!m) def(me, LIS, m = new Map()); t = str(t); let l = m.get(t); if (!l) { m.set(t, l = []); N.wants(t); } if (l.some(x => x.f === f && x.capture === c)) return;
        if (o && o.signal) { if (o.signal.aborted) return; o.signal.addEventListener('abort', () => me.removeEventListener(t, f, c)); } l.push({ f, capture: c, once: !!(o && o.once), passive: !!(o && o.passive), gone: false });
    }
    removeEventListener(t, f, o) { const m = (this || W)[LIS], l = m && m.get(str(t)), c = typeof o === 'object' && o ? !!o.capture : !!o; if (!l) return; const i = l.findIndex(x => x.f === f && x.capture === c); if (i >= 0) { l[i].gone = true; l.splice(i, 1); } }
    dispatchEvent(ev) { if (!(ev instanceof Event)) throw new TypeError('dispatchEvent needs an Event'); if (ev._busy) throw new DOMException('the event is being dispatched already', 'InvalidStateError'); ev._d = false; ev._s = 0; return send(this || W, ev); }
} tag(EventTarget);

// ---- lists ----
const kids = n => { const a = []; for (let c = N.first(n); c; c = N.next(c)) a.push(c); return a; }, ekids = n => { const a = []; for (let c = N.first(n); c; c = N.next(c)) if (N.type(c) === 1) a.push(c); return a; };
class NodeList { constructor() { throw new TypeError('Illegal constructor'); } item(i) { return this[i] || null; } } tag(NodeList); for (const k of ['forEach', 'entries', 'keys', 'values', Symbol.iterator]) def(NodeList.prototype, k, Array.prototype[k]);
class HTMLCollection { constructor() { throw new TypeError('Illegal constructor'); } } tag(HTMLCollection); const nlist = a => Object.setPrototypeOf(a, NodeList.prototype), IDX = /^\d+$/;
const live = (make, base = HTMLCollection.prototype) => new Proxy(Object.create(base), {      // a list that follows the page
    get(t, k) {
        if (k === 'length') return make().length; if (k === Symbol.iterator) return () => make()[Symbol.iterator]();
        if (typeof k === 'string') { if (IDX.test(k)) return make()[k]; if (k === 'item') return i => make()[i] || null; if (base === NodeList.prototype) { if (k === 'forEach') return (f, z) => make().forEach(f, z); if (k === 'keys' || k === 'values' || k === 'entries') return () => make()[k](); } const by = n => make().find(e => N.type(e) === 1 && (N.ga(e, 'id') === n || N.ga(e, 'name') === n)); if (k === 'namedItem') return n => by(str(n)) || null; if (!(k in t)) return by(k); }
        return Reflect.get(t, k);
    }, has: (t, k) => typeof k === 'string' && IDX.test(k) ? +k < make().length : k in t, ownKeys: t => [...make().keys()].map(String).concat(Reflect.ownKeys(t)), getOwnPropertyDescriptor(t, k) { const v = typeof k === 'string' && IDX.test(k) ? make()[k] : undefined; return v ? { value: v, enumerable: true, configurable: true, writable: false } : Reflect.getOwnPropertyDescriptor(t, k); }
});

// ---- who watches changes ----
let observers = [];
const note = (type, target, r) => {
    for (const o of observers) for (const w of o._w) {
        if (w.n !== target && !(w.o.subtree && N.has(w.n, target))) continue; if (type === 'attributes' ? !w.o.attributes || (w.o.attributeFilter && !w.o.attributeFilter.includes(r.attributeName)) : !w.o[type]) continue;
        const q = { type, target, addedNodes: nlist([]), removedNodes: nlist([]), previousSibling: null, nextSibling: null, attributeName: null, attributeNamespace: null, oldValue: null, ...r }; if ((type === 'attributes' && !w.o.attributeOldValue) || (type === 'characterData' && !w.o.characterDataOldValue)) q.oldValue = null;
        o._q.push(q); if (!o._due) { o._due = true; later(() => { o._due = false; const l = o._q; o._q = []; if (l.length) o._f.call(o, l, o); }); } break;
    }
};
class MutationObserver {
    constructor(f) { if (!fn(f)) throw new TypeError('MutationObserver needs a function'); def(this, '_f', f); def(this, '_w', []); def(this, '_q', []); def(this, '_due', false); }
    observe(n, o) { o = { ...o }; if ((o.attributeOldValue || o.attributeFilter) && o.attributes === undefined) o.attributes = true; if (o.characterDataOldValue && o.characterData === undefined) o.characterData = true; if (!o.childList && !o.attributes && !o.characterData) throw new TypeError('nothing to observe'); this._w = this._w.filter(w => w.n !== n); this._w.push({ n, o }); if (!observers.includes(this)) observers.push(this); }
    disconnect() { observers = observers.filter(o => o !== this); this._w = []; this._q = []; } takeRecords() { const l = this._q; this._q = []; return l; }
} tag(MutationObserver);

// ---- elements that pages define themselves ----
const CE = new Map(); let nce = 0, making = null; const linked = n => N.has(N.doc(), n), deep = n => { const a = [n]; for (let i = 0; i < a.length; i++) { const k = kids(a[i]); if (k.length) a.splice(i + 1, 0, ...k); } return a; };
const upgrade = e => { if (e._ce) return; const d = CE.get(N.ga(e, 'is') || N.tag(e)); if (!d) return; def(e, '_ce', d); Object.setPrototypeOf(e, d.c.prototype); const was = making; making = e; try { new d.c(); } catch (x) { oops(x); } making = was; if (d.o.length && fn(e.attributeChangedCallback)) for (const a of N.an(e)) if (d.o.includes(a)) try { e.attributeChangedCallback(a, null, N.ga(e, a), null); } catch (x) { oops(x); } };
const came = n => { if (!nce || !linked(n)) return; for (const e of deep(n)) { if (N.type(e) !== 1) continue; upgrade(e); if (e._ce && !e._in) { def(e, '_in', true); if (fn(e.connectedCallback)) try { e.connectedCallback(); } catch (x) { oops(x); } } } };
const left = n => { if (nce) for (const e of deep(n)) if (e._ce && e._in) { e._in = false; if (fn(e.disconnectedCallback)) try { e.disconnectedCallback(); } catch (x) { oops(x); } } };

// ---- changing the tree ----
// a NodeIterator keeps its place when the node it stands on is taken away
let iters = []; const away = c => { for (const w of iters) { const it = w.deref(); if (!it || !N.has(c, it._ref) || N.has(c, it.root)) continue; let p = N.prev(c); if (p) while (N.last(p)) p = N.last(p); it._ref = p || N.par(c); it._before = false; } };
const put = (p, c, b = null) => {
    if (!N.type(c)) throw new TypeError('parameter is not a Node'); if (b && N.par(b) !== p) throw new DOMException('The node before which the new node is to be inserted is not a child of this node.', 'NotFoundError');
    if (N.type(c) === 5) { const l = kids(c); for (const k of l) { N.rm(k); N.ins(p, k, b); } if (l.length && observers.length) note('childList', p, { addedNodes: nlist(l.slice()), nextSibling: b, previousSibling: N.prev(l[0]) }); for (const k of l) came(k); return c; }
    if (N.has(c, p)) throw new DOMException('The new child element contains the parent.', 'HierarchyRequestError');
    const o = N.par(c); if (o) { const nx = N.next(c), pv = N.prev(c); if (b === c) b = nx; if (nce) left(c); if (iters.length) away(c); if (observers.length) { N.rm(c); note('childList', o, { removedNodes: nlist([c]), nextSibling: nx, previousSibling: pv }); } } N.ins(p, c, b); if (observers.length) note('childList', p, { addedNodes: nlist([c]), nextSibling: b, previousSibling: N.prev(c) }); came(c); return c;
};
const cut = c => { const p = N.par(c); if (!p) return; const nx = N.next(c), pv = N.prev(c); if (iters.length) away(c); N.rm(c); left(c); if (observers.length) note('childList', p, { removedNodes: nlist([c]), nextSibling: nx, previousSibling: pv }); };
const toNode = a => { if (a.length === 1) return N.type(a[0]) ? a[0] : N.mk(2, str(a[0])); const f = N.mk(5); for (const x of a) put(f, N.type(x) ? x : N.mk(2, str(x))); return f; };
const empty = n => { const l = kids(n); for (const c of l) { if (iters.length) away(c); N.rm(c); left(c); } if (l.length && observers.length) note('childList', n, { removedNodes: nlist(l) }); };

class Node extends EventTarget {
    constructor() { super(); throw new TypeError('Illegal constructor'); }
    get nodeName() { const t = N.type(this); return t === 1 ? this.tagName : ['', '', '#text', '#document', '#comment', '#document-fragment'][t]; } get nodeType() { return [0, 1, 3, 9, 8, 11][N.type(this)]; } get parentNode() { return N.par(this); } get parentElement() { const p = N.par(this); return p && N.type(p) === 1 ? p : null; } get firstChild() { return N.first(this); } get lastChild() { return N.last(this); } get nextSibling() { return N.next(this); } get previousSibling() { return N.prev(this); }
    get childNodes() { let c = this._cn; if (!c) def(this, '_cn', c = live(() => kids(this), NodeList.prototype)); return c; } get ownerDocument() { return this === document ? null : document; } get isConnected() { return linked(this); } get baseURI() { return N.url(''); } hasChildNodes() { return !!N.first(this); }
    get nodeValue() { const t = N.type(this); return t === 2 || t === 4 ? N.data(this) : null; } set nodeValue(v) { const t = N.type(this); if (t === 2 || t === 4) this.data = v; }
    get textContent() { const t = N.type(this); return t === 3 ? null : t === 2 || t === 4 ? N.data(this) : N.text(this); }
    set textContent(v) { const t = N.type(this); v = v === null || v === undefined ? '' : str(v); if (t === 2 || t === 4) { this.data = v; return; } if (/^(style|script|title|textarea)$/.test(N.tag(this))) { N.raw(this, v); return; } const f = N.first(this); if (f && !N.next(f) && N.type(f) === 2 && v && !observers.length) { N.data(f, v); return; } empty(this); if (v !== '') put(this, N.mk(2, v)); }
    appendChild(c) { return put(this, c); } insertBefore(c, b) { return put(this, c, b || null); } removeChild(c) { if (!N.type(c) || N.par(c) !== this) throw new DOMException('The node to be removed is not a child of this node.', 'NotFoundError'); cut(c); return c; }
    replaceChild(n, o) { if (!N.type(o) || N.par(o) !== this) throw new DOMException('The node to be replaced is not a child of this node.', 'NotFoundError'); if (n === o) return o; let b = N.next(o); if (b === n) b = N.next(n); cut(o); put(this, n, b); return o; }
    cloneNode(d) { const c = N.clone(this, !!d); if (nce) for (const e of deep(c)) if (N.type(e) === 1) upgrade(e); return c; } contains(n) { return !!n && N.has(this, n); } isSameNode(n) { return n === this; } isEqualNode(n) { return N.eq(this, n); } getRootNode() { let n = this; for (let p; (p = N.par(n));) n = p; return n; }
    compareDocumentPosition(o) { if (o === this) return 0; if (N.has(this, o)) return 20; if (N.has(o, this)) return 10; const up = n => { const a = [n]; while ((n = N.par(n))) a.unshift(n); return a; }, a = up(this), b = up(o); if (a[0] !== b[0]) return 37; let i = 0; while (a[i] === b[i]) i++; for (let n = a[i]; n; n = N.next(n)) if (n === b[i]) return 4; return 2; }
    normalize() { for (const n of deep(this)) if (N.type(n) === 2 && N.par(n)) { if (!N.data(n)) { cut(n); continue; } let x; while ((x = N.next(n)) && N.type(x) === 2) { N.data(n, N.data(n) + N.data(x)); cut(x); } } } lookupNamespaceURI() { return null; } isDefaultNamespace() { return true; }
} tag(Node); for (const [k, v] of Object.entries({ ELEMENT_NODE: 1, ATTRIBUTE_NODE: 2, TEXT_NODE: 3, CDATA_SECTION_NODE: 4, PROCESSING_INSTRUCTION_NODE: 7, COMMENT_NODE: 8, DOCUMENT_NODE: 9, DOCUMENT_TYPE_NODE: 10, DOCUMENT_FRAGMENT_NODE: 11, DOCUMENT_POSITION_DISCONNECTED: 1, DOCUMENT_POSITION_PRECEDING: 2, DOCUMENT_POSITION_FOLLOWING: 4, DOCUMENT_POSITION_CONTAINS: 8, DOCUMENT_POSITION_CONTAINED_BY: 16 })) { def(Node, k, v); def(Node.prototype, k, v); }
const mix = (c, m, g) => { for (const k of Reflect.ownKeys(m)) def(c.prototype, k, m[k]); if (g) get(c.prototype, g); };
const childM = { remove() { cut(this); }, before(...a) { const p = N.par(this); if (p) put(p, toNode(a), this); }, after(...a) { const p = N.par(this); if (p) put(p, toNode(a), N.next(this)); }, replaceWith(...a) { const p = N.par(this); if (!p) return; const b = N.next(this); cut(this); if (a.length) put(p, toNode(a), b && N.par(b) === p ? b : null); } };
const sel = s => { s = str(s); if (!N.sel(s)) throw new DOMException("'" + s + "' is not a valid selector.", 'SyntaxError'); return s; };
const parentM = { append(...a) { if (a.length) put(this, toNode(a)); }, prepend(...a) { if (a.length) put(this, toNode(a), N.first(this)); }, replaceChildren(...a) { const n = a.length ? toNode(a) : null; empty(this); if (n) put(this, n); }, querySelector(s) { return N.q(this, sel(s), false); }, querySelectorAll(s) { return nlist(N.q(this, sel(s), true)); } };
const parentG = { children() { let c = this._ch; if (!c) def(this, '_ch', c = live(() => ekids(this))); return c; }, firstElementChild() { let c = N.first(this); while (c && N.type(c) !== 1) c = N.next(c); return c; }, lastElementChild() { let c = N.last(this); while (c && N.type(c) !== 1) c = N.prev(c); return c; }, childElementCount() { return ekids(this).length; } };
const sibG = { nextElementSibling() { let c = N.next(this); while (c && N.type(c) !== 1) c = N.next(c); return c; }, previousElementSibling() { let c = N.prev(this); while (c && N.type(c) !== 1) c = N.prev(c); return c; } };
class CharacterData extends Node { get data() { return N.data(this); } set data(v) { v = v === null ? '' : str(v); const o = observers.length ? N.data(this) : ''; N.data(this, v); if (observers.length) note('characterData', this, { oldValue: o }); } get length() { return this.data.length; } substringData(a, n) { return this.data.substr(a, n); } appendData(s) { this.data += s; } insertData(a, s) { this.replaceData(a, 0, s); } deleteData(a, n) { this.replaceData(a, n, ''); } replaceData(a, n, s) { const d = this.data; this.data = d.slice(0, a) + s + d.slice(a + n); } } tag(CharacterData); mix(CharacterData, childM, sibG);
class Text extends CharacterData { constructor(s = '') { return N.mk(2, str(s)); } get wholeText() { return this.data; } splitText(i) { const d = this.data, t = N.mk(2, d.slice(i)), p = N.par(this); this.data = d.slice(0, i); if (p) put(p, t, N.next(this)); return t; } } tag(Text);
class Comment extends CharacterData { constructor(s = '') { return N.mk(4, str(s)); } } tag(Comment);
class DocumentFragment extends Node { constructor() { return N.mk(5); } getElementById(id) { return N.q(this, '#' + G.CSS.escape(id), false); } } tag(DocumentFragment); mix(DocumentFragment, parentM, parentG); class ShadowRoot extends DocumentFragment { } tag(ShadowRoot);

// ---- attributes ----
let idNamed = () => { }; const setA = (e, n, v) => { if (n === 'id' && v) idNamed(v); const o = observers.length || e._ce ? N.ga(e, n) : null; N.sa(e, n, v); if (n === 'src' && v && N.tag(e) === 'img' && N.img(e)[0] === 2) tasks.push(() => send(e, trust(new Event('load')))); if (observers.length) note('attributes', e, { attributeName: n, oldValue: o }); if (e._ce && e._ce.o.includes(n) && fn(e.attributeChangedCallback)) try { e.attributeChangedCallback(n, o, v, null); } catch (x) { oops(x); } };
const kebab = k => k === 'cssFloat' ? 'float' : k.startsWith('--') ? k : k.replace(/[A-Z]/g, c => '-' + c.toLowerCase()).replace(/^(webkit|moz|ms)-/, '-$1-');
const readDecl = t => {                                // "color: red; width: 5px" -> a Map
    const m = new Map(); let i = 0, a = 0, d = 0, q = ''; const add = s => { const c = s.indexOf(':'); if (c < 1) return; let k = s.slice(0, c).trim(), v = s.slice(c + 1).trim(), p = ''; if (!k.startsWith('--')) k = k.toLowerCase(); const im = /\s*!\s*important$/i.exec(v); if (im) { p = 'important'; v = v.slice(0, im.index); } if (v) { m.delete(k); m.set(k, [v, p]); } };
    for (; i < t.length; i++) { const c = t[i]; if (q) { if (c === '\\') i++; else if (c === q) q = ''; } else if (c === '"' || c === "'") q = c; else if (c === '(') d++; else if (c === ')') d--; else if (c === ';' && d <= 0) { add(t.slice(a, i)); a = i + 1; } } add(t.slice(a)); return m;
}, cssOf = m => { let s = ''; for (const [k, v] of m) s += (s ? ' ' : '') + k + ': ' + v[0] + (v[1] ? ' !important' : '') + ';'; return s; };
const hex = v => /^#([0-9a-f]{3}|[0-9a-f]{6})$/i.test(v) ? 'rgb(' + (v.length === 4 ? [1, 2, 3].map(i => parseInt(v[i] + v[i], 16)) : [1, 3, 5].map(i => parseInt(v.substr(i, 2), 16))).join(', ') + ')' : v; const unitless = /^(opacity|z-index|font-weight|line-height|flex(-grow|-shrink)?|order|zoom|orphans|widows|(fill|stroke)-opacity|column-count|columns|animation-iteration-count|tab-size|scale|aspect-ratio|grid-.*)$/;
class CSSStyleDeclaration {
    constructor(rd, wr) { def(this, '_r', rd); def(this, '_w', wr); } getPropertyValue(k) { k = kebab(str(k)); const v = this._r().get(k); return v ? v[0] : this._part(k); } getPropertyPriority(k) { const v = this._r().get(kebab(str(k))); return v ? v[1] : ''; }
    _part(k) { const x = /^(margin|padding)-(top|right|bottom|left)$/.exec(k), v = x && this._r().get(x[1]); if (!v) return ''; const p = v[0].split(/\s+/); return p[{ top: 0, right: 1, bottom: 2, left: 3 }[x[2]]] || p[x[2] === 'left' ? 1 : 0] || p[0]; }
    setProperty(k, v, p) { k = kebab(str(k)); const m = this._r(); if (v === null || v === undefined || v === '') { if (!m.has(k)) return; m.delete(k); } else { v = str(v).trim(); if (/^-?[\d.]+$/.test(v) && +v !== 0 && !unitless.test(k) && !k.startsWith('--')) return; if (/[;{}]/.test(v) && !/["'(]/.test(v)) return; const o = m.get(k); p = p ? 'important' : ''; if (o && o[0] === v && o[1] === p) return; m.set(k, [/color$/.test(k) ? hex(v) : v, p]); } this._w(m); }
    removeProperty(k) { const o = this.getPropertyValue(k); this.setProperty(k, ''); return /^(margin|padding|border|background|font|flex|grid|transition|animation|outline|overflow|list-style|inset|gap)$/.test(k) ? '' : o; } get cssText() { return cssOf(this._r()); } set cssText(v) { this._w(readDecl(str(v))); } get length() { return this._r().size; } item(i) { return [...this._r().keys()][i] || ''; } get parentRule() { return null; }
} tag(CSSStyleDeclaration);
const styleP = { get(t, k) { if (typeof k !== 'string' || k in t) { const v = Reflect.get(t, k); return fn(v) ? v.bind(t) : v; } return IDX.test(k) ? t.item(+k) : t.getPropertyValue(k); }, set(t, k, v) { if (k === 'cssText') t.cssText = v; else if (typeof k === 'string') t.setProperty(k, v); return true; }, has: (t, k) => k in t || (typeof k === 'string' && N.supp(kebab(k))), ownKeys: t => [...t._r().keys()].concat(Reflect.ownKeys(t)), getOwnPropertyDescriptor: (t, k) => t._r().has(k) ? { configurable: true, enumerable: true, value: t.getPropertyValue(k), writable: true } : Reflect.getOwnPropertyDescriptor(t, k) };
const styleOf = e => { let s = e._style, txt, m; if (!s) def(e, '_style', s = new Proxy(new CSSStyleDeclaration(() => { const t = N.ga(e, 'style') || ''; if (t !== txt || !m) { txt = t; m = readDecl(t); } return m; }, x => { m = x; txt = cssOf(x); setA(e, 'style', txt); }), styleP)); return s; };
class DOMTokenList {
    constructor(e, a) { def(this, '_e', e); def(this, '_a', a); } _l() { return [...new Set((N.ga(this._e, this._a) || '').split(/\s+/).filter(Boolean))]; } _s(l) { setA(this._e, this._a, l.join(' ')); } _ok(a) { return a.map(c => { c = str(c); if (c === '') throw new DOMException('The token provided must not be empty.', 'SyntaxError'); if (/\s/.test(c)) throw new DOMException('The token provided contains white space.', 'InvalidCharacterError'); return c; }); }
    get length() { return this._l().length; } get value() { return N.ga(this._e, this._a) || ''; } set value(v) { setA(this._e, this._a, str(v)); } item(i) { return this._l()[i] || null; } contains(c) { return this._l().includes(str(c)); } supports() { return true; } toString() { return this.value; }
    add(...a) { const l = this._l(), n = l.length; for (const c of this._ok(a)) if (!l.includes(c)) l.push(c); if (l.length !== n) this._s(l); } remove(...a) { a = this._ok(a); const l = this._l(), r = l.filter(c => !a.includes(c)); if (r.length !== l.length) this._s(r); }
    toggle(c, f) { c = this._ok([c])[0]; const h = this.contains(c); if (h && f !== true) { this.remove(c); return false; } if (!h && f !== false) { this.add(c); return true; } return h; } replace(a, b) { const l = this._l(), i = l.indexOf(str(a)); if (i < 0) return false; l[i] = str(b); this._s([...new Set(l)]); return true; }
    forEach(f, z) { this._l().forEach((v, i) => f.call(z, v, i, this)); } keys() { return this._l().keys(); } values() { return this._l().values(); } entries() { return this._l().entries(); } [Symbol.iterator]() { return this._l()[Symbol.iterator](); }
} tag(DOMTokenList);
class DOMRectReadOnly { constructor(x = 0, y = 0, w = 0, h = 0) { this.x = x; this.y = y; this.width = w; this.height = h; } get top() { return Math.min(this.y, this.y + this.height); } get left() { return Math.min(this.x, this.x + this.width); } get right() { return Math.max(this.x, this.x + this.width); } get bottom() { return Math.max(this.y, this.y + this.height); } toJSON() { const o = {}; for (const k of ['x', 'y', 'width', 'height', 'top', 'right', 'bottom', 'left']) o[k] = this[k]; return o; } static fromRect(r = {}) { return new this(r.x, r.y, r.width, r.height); } } tag(DOMRectReadOnly); class DOMRect extends DOMRectReadOnly { } tag(DOMRect);
