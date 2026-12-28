// What JavaScript programs in sildenOS have besides the language itself: console, print, prompt, timers, fetch and help().
// The functions of the system are in "silden": silden.text(...), or import {text} from "silden".
(function (s) {
  const plain = /^[A-Za-z_$][\w$]*$/;

  function look(v, deep, seen) {
    if (typeof v === "string") return deep ? JSON.stringify(v) : v;
    if (typeof v === "bigint") return v + "n";
    if (typeof v === "symbol") return v.toString();
    if (typeof v === "function") return "[" + (/^class\b/.test(Function.prototype.toString.call(v)) ? "class " : "function ") + (v.name || "without a name") + "]";
    if (v === null || typeof v !== "object") return Object.is(v, -0) ? "-0" : String(v);
    if (seen.includes(v)) return "[itself]";
    if (v instanceof Error) return v + (v.stack ? "\n" + v.stack.trimEnd() : "");
    if (v instanceof Date) return isNaN(v) ? "Invalid Date" : v.toISOString();
    if (v instanceof RegExp) return String(v);
    seen = seen.concat([v]);
    const name = v.constructor && v.constructor.name;
    if (deep > 4) return Array.isArray(v) ? "[...]" : "{...}";
    let parts = [], open = "{", close = "}", head = name && name !== "Object" ? name + " " : "";
    if (Array.isArray(v) || ArrayBuffer.isView(v)) {
      open = "[";
      close = "]";
      if (name === "Array") head = "";
      for (let i = 0; i < Math.min(v.length, 100); i++) parts.push(i in v ? look(v[i], deep + 1, seen) : "empty");
      if (v.length > 100) parts.push("... " + (v.length - 100) + " more");
    } else if (v instanceof Map) {
      for (const [k, x] of v) parts.push(look(k, deep + 1, seen) + " => " + look(x, deep + 1, seen));
    } else if (v instanceof Set) {
      for (const x of v) parts.push(look(x, deep + 1, seen));
    } else {
      for (const k of Object.keys(v)) parts.push((plain.test(k) ? k : JSON.stringify(k)) + ": " + look(v[k], deep + 1, seen));
    }
    if (!parts.length) return head + open + close;
    const one = parts.join(", ");
    if (one.length < 72 && !one.includes("\n")) return head + (open === "[" ? "[" + one + "]" : "{ " + one + " }");
    const pad = "  ".repeat(deep + 1);
    return head + open + "\n" + parts.map((p) => pad + p).join(",\n") + "\n" + "  ".repeat(deep) + close;
  }

  function format(a) {
    a = Array.from(a);
    if (typeof a[0] === "string" && a.length > 1 && /%[sdifoOjc%]/.test(a[0])) {
      const f = a.shift();
      a.unshift(f.replace(/%([sdifoOjc%])/g, (m, c) => {
        if (c === "%") return "%";
        if (!a.length) return m;
        const v = a.shift();
        return c === "d" ? Number(v) : c === "i" ? parseInt(v) : c === "f" ? parseFloat(v) : c === "s" ? look(v, 0, []) : c === "j" ? JSON.stringify(v) : c === "c" ? "" : look(v, 1, []);
      }));
    }
    return a.map((v) => look(v, 0, [])).join(" ");
  }

  let indent = "";
  const out = (a) => s.print((indent + format(a)).replaceAll("\n", "\n" + indent) + "\n");
  const counts = {}, times = {};
  globalThis.print = (...a) => out(a);
  globalThis.console = {
    log: (...a) => out(a), info: (...a) => out(a), debug: (...a) => out(a), warn: (...a) => out(a), error: (...a) => out(a), dir: (v) => out([v]),
    show: (v) => s.print(look(v, typeof v === "string" ? 1 : 0, []) + "\n"),
    assert: (ok, ...a) => { if (!ok) out(["Assertion failed" + (a.length ? ":" : ""), ...a]); },
    group: (...a) => { if (a.length) out(a); indent += "  "; }, groupEnd: () => { indent = indent.slice(2); },
    count: (n = "default") => out([n + ": " + (counts[n] = (counts[n] || 0) + 1)]),
    time: (n = "default") => { times[n] = s.ticks(); }, timeEnd: (n = "default") => out([n + ": " + (s.ticks() - times[n]) + " ms"]),
    table: (v) => { for (const k of Object.keys(v)) out([k.padEnd(12) + (typeof v[k] === "object" && v[k] ? Object.values(v[k]).map((x) => String(x).padEnd(12)).join("") : v[k])]); },
    trace: (...a) => out([...a, "\n" + new Error().stack]), clear: () => s.run("clear"),
  };
  globalThis.global = globalThis;
  globalThis.alert = (...a) => out(a);
  globalThis.prompt = (q = "") => s.ask(q ? q + " " : "");
  globalThis.confirm = (q = "") => /^y/i.test(s.ask(q + " (y/n) "));
  globalThis.help = (name) => s.print(s.output("languages " + (name || "functions")));
  globalThis.performance = { now: () => s.ticks() };

  // ---- timers ----
  let timers = [], next = 1;
  const add = (f, ms, every, a) => {
    ms = Math.max(0, Number(ms) || 0);
    timers.push({ id: next, at: s.ticks() + ms, ms, every, f, a });
    return next++;
  };
  globalThis.setTimeout = (f, ms, ...a) => add(f, ms, false, a);
  globalThis.setInterval = (f, ms, ...a) => add(f, Math.max(1, ms || 0), true, a);
  globalThis.setImmediate = (f, ...a) => add(f, 0, false, a);
  globalThis.clearTimeout = globalThis.clearInterval = globalThis.clearImmediate = (id) => { timers = timers.filter((t) => t.id !== id); };

  // ---- the web: fetch(address, {method: "POST", body: "a=1"}) ----
  globalThis.fetch = async (url, o = {}) => {
    const body = o.body === undefined ? undefined : String(o.body);
    const t = body === undefined ? s.get(String(url)) : s.get(String(url), body);
    return { ok: true, status: 200, url: String(url), text: async () => t, json: async () => JSON.parse(t) };
  };

  // called by js.c between the parts of a program: does the next timer; how long to wait, or -1 when there is nothing left
  return () => {
    if (!timers.length) return -1;
    let t = timers[0];
    for (const x of timers) if (x.at < t.at || (x.at === t.at && x.id < t.id)) t = x;
    const now = s.ticks();
    if (t.at > now) return t.at - now;
    if (t.every) t.at = now + t.ms;
    else timers.splice(timers.indexOf(t), 1);
    t.f(...t.a);
    return 0;
  };
})
